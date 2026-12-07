/** @file display.c @brief SSD1306 128x64 four-wire SPI display with text output. */
#include "display.h"
#include <stdbool.h>
#include <stdint.h>
#include "board.h"
#include "driver/spi_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include <stdio.h>
#include <string.h>
#if !SIMULATION
static spi_device_handle_t spi;
static uint8_t frame[1024] __attribute__((aligned(4)));
/* Five column, seven row glyphs, least significant bit at the top. */
static const uint8_t digits[10][5] = {
 {62,81,73,69,62},{0,66,127,64,0},{66,97,81,73,70},
 {33,65,69,75,49},{24,20,18,127,16},{39,69,69,69,57},
 {60,74,73,73,48},{1,113,9,5,3},{54,73,73,73,54},{6,73,73,41,30}
};
static const uint8_t letters[26][5] = {
 {126,17,17,17,126},{127,73,73,73,54},{62,65,65,65,34},
 {127,65,65,34,28},{127,73,73,73,65},{127,9,9,9,1},
 {62,65,73,73,122},{127,8,8,8,127},{0,65,127,65,0},
 {32,64,65,63,1},{127,8,20,34,65},{127,64,64,64,64},
 {127,2,12,2,127},{127,4,8,16,127},{62,65,65,65,62},
 {127,9,9,9,6},{62,65,81,33,94},{127,9,25,41,70},
 {38,73,73,73,50},{1,1,127,1,1},{63,64,64,64,63},
 {31,32,64,32,31},{63,64,56,64,63},{99,20,8,20,99},
 {7,8,112,8,7},{97,81,73,69,67}
};
static esp_err_t send(bool data, const uint8_t *p, size_t n)
{
    esp_err_t e = gpio_set_level(SPI_DC, data);
    if (e != ESP_OK) return e;
    spi_transaction_t t = {.length = n * 8, .tx_buffer = p};
    return spi_device_transmit(spi, &t);
}
static void text(unsigned page, const char *s)
{
    const uint8_t dot[5] = {0,96,96,0,0};
    const uint8_t percent[5] = {99,19,8,100,99};
    unsigned x = 0;
    while (*s && x + 5 < 128) {
        char c = *s++;
        const uint8_t *g = NULL;
        if (c >= '0' && c <= '9') g = digits[c-'0'];
        else if (c >= 'A' && c <= 'Z') g = letters[c-'A'];
        else if (c == '.') g = dot;
        else if (c == '%') g = percent;
        if (g) memcpy(frame + page * 128 + x, g, 5);
        x += 6;
    }
}
#endif
esp_err_t display_init(void)
{
#if SIMULATION
    return ESP_OK;
#else
    const gpio_config_t pins = {.pin_bit_mask = (1ULL << SPI_DC) | (1ULL << SPI_RST),
                                .mode = GPIO_MODE_OUTPUT};
    ESP_ERROR_CHECK(gpio_config(&pins));
    gpio_set_level(SPI_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(SPI_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(10));
    const spi_bus_config_t b = {.mosi_io_num = SPI_MOSI, .miso_io_num = -1,
      .sclk_io_num = SPI_SCLK, .quadwp_io_num = -1, .quadhd_io_num = -1,
      .max_transfer_sz = sizeof(frame)};
    esp_err_t e = spi_bus_initialize(SPI2_HOST, &b, SPI_DMA_CH_AUTO);
    if (e != ESP_OK) return e;
    const spi_device_interface_config_t d = {.clock_speed_hz = 4000000,
      .mode = 0, .spics_io_num = SPI_CS, .queue_size = 1};
    e = spi_bus_add_device(SPI2_HOST, &d, &spi);
    if (e != ESP_OK) return e;
    const uint8_t init[] = {0xae,0xd5,0x80,0xa8,0x3f,0xd3,0,0x40,0x8d,0x14,
      0x20,0,0xa1,0xc8,0xda,0x12,0x81,0x7f,0xd9,0xf1,0xdb,0x40,0xa4,0xa6,0xaf};
    return send(false, init, sizeof(init));
#endif
}
esp_err_t display_show(const char *line, unsigned percent)
{
    ESP_LOGI("DISPLAY", "%s | LED %u%%", line, percent);
#if SIMULATION
    return ESP_OK;
#else
    char led[22];
    snprintf(led, sizeof(led), "LED %u%%", percent);
    memset(frame, 0, sizeof(frame));
    text(0, "ESP32 C5");
    text(3, line);
    text(6, led);
    const uint8_t addr[] = {0x21,0,127,0x22,0,7};
    esp_err_t e = send(false, addr, sizeof(addr));
    return e == ESP_OK ? send(true, frame, sizeof(frame)) : e;
#endif
}
