/**
 * @file main.c
 * @brief 1.06 - GPIO and RGB LED control
 *
 * This application demonstrates GPIO input handling and
 * brightness control on the ESP32-C5-DevKitC-1.
 *
 * - The onboard BOOT button (GPIO 28) is used as an active-low input.
 * - A FreeRTOS task implements software debouncing.
 * - The onboard RGB LED (GPIO 27) is controlled using RMT.
 * - Each button press cycles through 25%, 50% and 75% intensity.
 * - Button events and brightness levels are logged to the console.
 *
 * The objective is to demonstrate digital input processing,
 * button debouncing and brightness control of an addressable RGB LED.
 */

#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "led_strip.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"

#define BUTTON_GPIO GPIO_NUM_28
#define RGB_GPIO GPIO_NUM_27
#define BUTTON_POLL_MS 10
#define BUTTON_DEBOUNCE_MS 30
#define ARRAY_SIZE(x) (sizeof(x) / sizeof((x)[0]))

static const char *TAG = "GPIO_RGB";
static const uint8_t duty[] = {64, 128, 191};
static led_strip_handle_t rgb;
static const unsigned duty_percent[] = {25, 50, 75};
static unsigned level = 0;

static void button_init(void)
{
    const gpio_config_t config = {
        .pin_bit_mask = (1ULL << BUTTON_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    ESP_ERROR_CHECK(gpio_config(&config));
    ESP_LOGI(TAG, "Button initialized");
}

static void rgb_update(void)
{
    /* Red channel, 8-bit intensity. */
    ESP_ERROR_CHECK(led_strip_set_pixel(rgb, 0, duty[level], 0, 0));
    ESP_ERROR_CHECK(led_strip_refresh(rgb));
    ESP_LOGI(TAG, "Brightness: %u %% (RGB red: %u)",
             duty_percent[level], (unsigned)duty[level]);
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
    rgb_update();
}

static void on_button_pressed(void)
{
    level = (level + 1U) % ARRAY_SIZE(duty);
    rgb_update();
}

static void button_task(void *arg)
{
    (void)arg;
    int stable_state = 1;
    int last_raw_state = gpio_get_level(BUTTON_GPIO);
    int64_t last_change_us = esp_timer_get_time();

    while (1) {
        int raw_state = gpio_get_level(BUTTON_GPIO);
        int64_t now_us = esp_timer_get_time();

        /* Restart debounce interval on each observed transition. */
        if (raw_state != last_raw_state) {
            last_raw_state = raw_state;
            last_change_us = now_us;
            ESP_LOGD(TAG, "Raw GPIO: %d", raw_state);
        }

        if (raw_state != stable_state &&
            now_us - last_change_us >= BUTTON_DEBOUNCE_MS * 1000LL) {
            stable_state = raw_state;
            if (stable_state == 0) {
                ESP_LOGI(TAG, "Button pressed (LOW)");
                on_button_pressed();
            } else {
                ESP_LOGI(TAG, "Button released (HIGH)");
            }
        }
        vTaskDelay(pdMS_TO_TICKS(BUTTON_POLL_MS));
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "GPIO and addressable RGB example");
    button_init();
    rgb_init();

    BaseType_t result = xTaskCreate(button_task, "button_task", 4096, NULL, 5, NULL);
    if (result != pdPASS) {
        ESP_LOGE(TAG, "Failed to create button task");
        ESP_ERROR_CHECK(ESP_FAIL);
    }
}
