/**
 * @file main.c
 * @brief 1.07 - Timers and periodic task execution
 *
 * This application demonstrates time-controlled and event-driven
 * execution on the ESP32-C5 using FreeRTOS and GPTimer.
 *
 * - A periodic status task runs at a fixed interval of 100 ms.
 * - A hardware timer triggers a simulated sensor measurement every 1 s.
 * - Task notifications signal timer events from ISR to task context.
 * - Button events are processed independently of sensor measurements.
 * - FreeRTOS queues provide data exchange between tasks.
 * - Timestamps are used to measure execution intervals and jitter.
 * - Optional CPU load allows investigation of scheduling behavior.
 *
 * The objective is to demonstrate independent task execution,
 * hardware timer integration and timing analysis under varying
 * system loads.
 */

#include <stdbool.h>
#include <stdint.h>
#include <inttypes.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/gpio.h"
#include "driver/gptimer.h"
#include "esp_timer.h"
#include "esp_err.h"
#include <esp_log.h>

#define BUTTON_GPIO GPIO_NUM_28
#define STATUS_PERIOD_MS 100
#define SENSOR_PERIOD_US 1000000ULL
#define SENSOR_WORK_MS 250
#define DEBOUNCE_MS 30
#define BUTTON_POLL_MS 5
#define LOAD_ENABLED 0
#define REPORT_SAMPLES 20

static const char *TAG = "TIMER";
static QueueHandle_t samples;
static QueueHandle_t button_events;
static QueueHandle_t reports;
static TaskHandle_t sensor_handle;
static gptimer_handle_t timer;

typedef struct {
    float value;
    int64_t start_us;
    int64_t published_us;
    uint32_t sequence;
    uint32_t pending;
} sample_t;

typedef struct {
    int64_t start_us;
    int64_t interval_us;
    int64_t jitter_us;
    int64_t max_abs_jitter_us;
    unsigned outside;
    unsigned missed_releases;
    unsigned presses;
    sample_t sample;
} report_t;

/* Hardware alarm callback: ISR context, no logging or measurement. */
static bool on_alarm(gptimer_handle_t handle,
                     const gptimer_alarm_event_data_t *event,
                     void *user_ctx)
{
    (void)handle;
    (void)event;
    BaseType_t woken = pdFALSE;
    vTaskNotifyGiveFromISR((TaskHandle_t)user_ctx, &woken);
    return woken == pdTRUE;
}

static void sensor_task(void *arg)
{
    (void)arg;
    uint32_t sequence = 0;
    for (;;) {
        /* Consume exactly one request; remaining notifications stay pending. */
        uint32_t pending = ulTaskNotifyTake(pdFALSE, portMAX_DELAY);
        if (pending == 0) {
            continue;
        }
        sample_t sample = {
            .start_us = esp_timer_get_time(),
            .sequence = ++sequence,
            .pending = pending,
            .value = 24.0f
        };
        /* Simulate a slow sensor transaction without blocking other tasks. */
        vTaskDelay(pdMS_TO_TICKS(SENSOR_WORK_MS));
        sample.published_us = esp_timer_get_time();
        /* Single-slot mailbox: retain only the latest completed measurement. */
        xQueueOverwrite(samples, &sample);
    }
}

static void button_task(void *arg)
{
    (void)arg;
    int stable = 1;
    int raw_previous = gpio_get_level(BUTTON_GPIO);
    int64_t changed = esp_timer_get_time();
    unsigned presses = 0;
    for (;;) {
        int raw = gpio_get_level(BUTTON_GPIO);
        int64_t now = esp_timer_get_time();
        if (raw != raw_previous) {
            raw_previous = raw;
            changed = now;
        }
        if (raw != stable && now - changed >= DEBOUNCE_MS * 1000LL) {
            stable = raw;
            if (stable == 0) {
                ++presses;
                xQueueOverwrite(button_events, &presses);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(BUTTON_POLL_MS));
    }
}

static void status_task(void *arg)
{
    (void)arg;
    TickType_t wake = xTaskGetTickCount();
    const TickType_t period = pdMS_TO_TICKS(STATUS_PERIOD_MS);
    int64_t previous = 0;
    unsigned count = 0;
    report_t report = {0};

    for (;;) {
        report.start_us = esp_timer_get_time();
        /* Non-blocking snapshot of the most recent completed sensor sample. */
        xQueuePeek(samples, &report.sample, 0);
        xQueuePeek(button_events, &report.presses, 0);

        if (previous != 0) {
            report.interval_us = report.start_us - previous;
            report.jitter_us = report.interval_us - STATUS_PERIOD_MS * 1000LL;
            int64_t absolute = report.jitter_us < 0 ?
                               -report.jitter_us : report.jitter_us;
            if (absolute > report.max_abs_jitter_us) {
                report.max_abs_jitter_us = absolute;
            }
            if (absolute > 5000) {
                ++report.outside;
            }
            if (++count == REPORT_SAMPLES) {
                /* Move serial output into a separate low-priority task. */
                xQueueOverwrite(reports, &report);
                count = 0;
                report.max_abs_jitter_us = 0;
                report.outside = 0;
                report.missed_releases = 0;
            }
        }
        previous = report.start_us;
        if (xTaskDelayUntil(&wake, period) == pdFALSE) {
            ++report.missed_releases;
        }
    }
}

static void logger_task(void *arg)
{
    (void)arg;
    report_t report;
    for (;;) {
        if (xQueueReceive(reports, &report, portMAX_DELAY) == pdTRUE) {
            ESP_LOGI(TAG, "status: start=%" PRId64 " us interval=%" PRId64
                     " us jitter=%" PRId64 " us max_abs=%" PRId64
                     " us outside_5ms=%u/%d missed=%u presses=%u",
                     report.start_us, report.interval_us, report.jitter_us,
                     report.max_abs_jitter_us, report.outside, REPORT_SAMPLES,
                     report.missed_releases, report.presses);
            if (report.sample.sequence != 0) {
                ESP_LOGI(TAG, "sensor: seq=%" PRIu32 " value=%.1f C start=%"
                         PRId64 " us published=%" PRId64 " us duration=%"
                         PRId64 " us pending_on_take=%" PRIu32,
                         report.sample.sequence, report.sample.value,
                         report.sample.start_us, report.sample.published_us,
                         report.sample.published_us - report.sample.start_us,
                         report.sample.pending);
            } else {
                ESP_LOGI(TAG, "sensor: waiting for first sample");
            }
        }
    }
}

#if LOAD_ENABLED
static void load_task(void *arg)
{
    (void)arg;
    for (;;) {
        /* Deliberate CPU load at equal priority to status task. */
        int64_t until = esp_timer_get_time() + 20000;
        while (esp_timer_get_time() < until) {
            /* Busy wait for measurement experiment only. */
        }
        vTaskDelay(pdMS_TO_TICKS(30));
    }
}
#endif

static void timer_init(void)
{
    const gptimer_config_t config = {
        .clk_src = GPTIMER_CLK_SRC_DEFAULT,
        .direction = GPTIMER_COUNT_UP,
        .resolution_hz = 1000000
    };
    ESP_ERROR_CHECK(gptimer_new_timer(&config, &timer));

    const gptimer_alarm_config_t alarm = {
        .alarm_count = SENSOR_PERIOD_US,
        .reload_count = 0,
        .flags.auto_reload_on_alarm = true
    };
    ESP_ERROR_CHECK(gptimer_set_alarm_action(timer, &alarm));

    const gptimer_event_callbacks_t callbacks = {.on_alarm = on_alarm};
    ESP_ERROR_CHECK(gptimer_register_event_callbacks(timer, &callbacks, sensor_handle));
    ESP_ERROR_CHECK(gptimer_enable(timer));
    ESP_ERROR_CHECK(gptimer_start(timer));
}

void app_main(void)
{
    const gpio_config_t button = {
        .pin_bit_mask = 1ULL << BUTTON_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    ESP_ERROR_CHECK(gpio_config(&button));

    samples = xQueueCreate(1, sizeof(sample_t));
    button_events = xQueueCreate(1, sizeof(unsigned));
    reports = xQueueCreate(1, sizeof(report_t));
    ESP_ERROR_CHECK(samples && button_events && reports ? ESP_OK : ESP_ERR_NO_MEM);

    ESP_ERROR_CHECK(xTaskCreate(sensor_task, "sensor", 4096, NULL, 3,
                                &sensor_handle) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(xTaskCreate(button_task, "button", 3072, NULL, 5,
                                NULL) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(xTaskCreate(status_task, "status", 4096, NULL, 4,
                                NULL) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(xTaskCreate(logger_task, "logger", 4096, NULL, 2,
                                NULL) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
#if LOAD_ENABLED
    ESP_ERROR_CHECK(xTaskCreate(load_task, "load", 3072, NULL, 4,
                                NULL) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
#endif
    timer_init();
    ESP_LOGI(TAG, "Status: 100 ms; GPTimer: 1 s; button: independent");
}
