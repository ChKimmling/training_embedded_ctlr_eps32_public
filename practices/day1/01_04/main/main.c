#include <stdio.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_log.h>

static void status(uint32_t n) {
    printf("Status %lu\n", (unsigned long)n);
}

void app_main(void) {
    for (uint32_t n = 1; ; ++n) {
        status(n);
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
