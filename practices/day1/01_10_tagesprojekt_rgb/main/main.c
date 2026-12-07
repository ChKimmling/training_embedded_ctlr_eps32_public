/**
 * @file main.c
 * @brief 1.10 - Integrated measurement, user input and display.
 *
 * Demonstrates independent sensor acquisition, GPIO button debouncing,
 * RMT RGB LED brightness control and SPI display updates on the ESP32-C5.
 * A GPTimer triggers I2C humidity measurements every second, while a
 * periodic status task owns the application state and updates outputs
 * every 100 ms as needed. Queues transfer snapshots between tasks.
 * Sensor errors are displayed without blocking local operation;
 * a successful measurement automatically restores normal operation.
 */
#include "board.h"
#include <stdbool.h>
#include <stdint.h>
#include "sensor.h"
#include "display.h"
#include "led_strip.h"
#include "driver/gptimer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_timer.h"
#include "esp_log.h"
#include <stdio.h>
typedef enum { WAITING, VALID, SENSOR_ERROR } quality_t;
typedef struct { float humidity_pct; int64_t sample_time_us; quality_t quality; uint8_t led_level; } app_state_t;
typedef struct { float humidity; int64_t time_us; esp_err_t result; } measurement_t;
static QueueHandle_t samples, buttons;
static TaskHandle_t sensor_handle;
static gptimer_handle_t timer;
static const unsigned percent[] = {25,50,75};
static const uint8_t intensity[] = {64, 128, 191};
static led_strip_handle_t rgb;

static void rgb_set(unsigned level)
{
    ESP_ERROR_CHECK(led_strip_set_pixel(rgb, 0, intensity[level], 0, 0));
    ESP_ERROR_CHECK(led_strip_refresh(rgb));
}

static void rgb_init(void)
{
    const led_strip_config_t config = {
        .strip_gpio_num = RGB_GPIO,
        .max_leds = 1,
        .led_model = LED_MODEL_WS2812,
        .color_component_format = LED_STRIP_COLOR_COMPONENT_FMT_GRB,
    };
    const led_strip_rmt_config_t rmt = {
        .resolution_hz = 10000000,
        .flags.with_dma = false,
    };
    ESP_ERROR_CHECK(led_strip_new_rmt_device(&config, &rmt, &rgb));
    rgb_set(0);
}
static bool on_alarm(gptimer_handle_t t, const gptimer_alarm_event_data_t *event, void *ctx)
{
    (void)t; (void)event;
    BaseType_t woken = pdFALSE;
    vTaskNotifyGiveFromISR((TaskHandle_t)ctx, &woken);
    return woken == pdTRUE;
}
static void sensor_task(void *arg)
{
    (void)arg;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY); /* coalesce queued requests */
        measurement_t m = {0};
        m.result = sensor_read(&m.humidity);
        m.time_us = esp_timer_get_time();
        if (m.result == ESP_OK) ESP_LOGI("SENSOR","RH=%.1f%%",m.humidity);
        else ESP_LOGW("SENSOR","Address 0x%02x: %s",SENSOR_ADDR,esp_err_to_name(m.result));
        xQueueOverwrite(samples,&m);
    }
}
static void button_task(void *arg)
{
    (void)arg;
    int stable=1, last=gpio_get_level(BUTTON_GPIO);
    int64_t changed=esp_timer_get_time();
    uint32_t count=0;
    for (;;) {
        int raw=gpio_get_level(BUTTON_GPIO);
        int64_t now=esp_timer_get_time();
        if (raw != last) { last=raw; changed=now; }
        if (raw != stable && now-changed >= 30000) {
            stable=raw;
            if (!stable) { ++count; xQueueOverwrite(buttons,&count); }
        }
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}
static void status_task(void *arg)
{
    (void)arg;
    app_state_t state = {.quality=WAITING};
    uint32_t previous=0, count;
    bool dirty=true;
    TickType_t wake=xTaskGetTickCount();
    for (;;) {
        measurement_t m;
        if (xQueueReceive(samples,&m,0)==pdTRUE) {
            if (m.result==ESP_OK) {
                state.humidity_pct=m.humidity;
                state.sample_time_us=m.time_us;
                state.quality=VALID;
            } else state.quality=SENSOR_ERROR;
            dirty=true;
        }
        if (xQueuePeek(buttons,&count,0)==pdTRUE && count!=previous) {
            state.led_level=(state.led_level+(count-previous)%3)%3;
            previous=count;
            rgb_set(state.led_level);
            ESP_LOGI("RGB","LED %u%%",percent[state.led_level]);
            dirty=true;
        }
        if (dirty) {
            char line[22];
            if (state.quality==VALID) snprintf(line,sizeof(line),"RH %.1f%%",state.humidity_pct);
            else snprintf(line,sizeof(line),"%s",state.quality==WAITING?"WAITING":"SENSOR ERROR");
            esp_err_t e=display_show(line,percent[state.led_level]);
            dirty=e!=ESP_OK;
            if (dirty) ESP_LOGW("DISPLAY","%s",esp_err_to_name(e));
        }
        xTaskDelayUntil(&wake,pdMS_TO_TICKS(100));
    }
}
void app_main(void)
{
    const gpio_config_t button={.pin_bit_mask=1ULL<<BUTTON_GPIO,.mode=GPIO_MODE_INPUT,
      .pull_up_en=GPIO_PULLUP_ENABLE};
    ESP_ERROR_CHECK(gpio_config(&button));
    rgb_init();
    ESP_ERROR_CHECK(sensor_init());
    ESP_ERROR_CHECK(display_init());
    samples=xQueueCreate(1,sizeof(measurement_t));
    buttons=xQueueCreate(1,sizeof(uint32_t));
    ESP_ERROR_CHECK(samples && buttons ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(xTaskCreate(sensor_task,"sensor",4096,NULL,3,&sensor_handle)==pdPASS?ESP_OK:ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(xTaskCreate(button_task,"button",3072,NULL,5,NULL)==pdPASS?ESP_OK:ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(xTaskCreate(status_task,"status",4096,NULL,4,NULL)==pdPASS?ESP_OK:ESP_ERR_NO_MEM);
    const gptimer_config_t t={.clk_src=GPTIMER_CLK_SRC_DEFAULT,.direction=GPTIMER_COUNT_UP,.resolution_hz=1000000};
    ESP_ERROR_CHECK(gptimer_new_timer(&t,&timer));
    const gptimer_alarm_config_t a={.alarm_count=1000000,.reload_count=0,.flags.auto_reload_on_alarm=true};
    ESP_ERROR_CHECK(gptimer_set_alarm_action(timer,&a));
    const gptimer_event_callbacks_t cb={.on_alarm=on_alarm};
    ESP_ERROR_CHECK(gptimer_register_event_callbacks(timer,&cb,sensor_handle));
    ESP_ERROR_CHECK(gptimer_enable(timer));
    ESP_ERROR_CHECK(gptimer_start(timer));
}
