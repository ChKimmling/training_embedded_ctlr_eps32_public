/** @file sensor.c @brief SHT3x single-shot humidity acquisition and CRC validation. */
#include "sensor.h"
#include <stdint.h>
#include "board.h"
#include "driver/i2c_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#if !SIMULATION
static i2c_master_dev_handle_t dev;
static i2c_master_bus_handle_t bus;
static uint8_t crc(const uint8_t *p)
{
    uint8_t c = 0xff;
    for (int i = 0; i < 2; ++i) {
        c ^= p[i];
        for (int j = 0; j < 8; ++j)
            c = (c & 0x80) ? (uint8_t)((c << 1) ^ 0x31) : (uint8_t)(c << 1);
    }
    return c;
}
#endif
esp_err_t sensor_init(void)
{
#if SIMULATION
    return ESP_OK;
#else
    const i2c_master_bus_config_t b = {
        .i2c_port = I2C_NUM_0, .sda_io_num = SDA_GPIO, .scl_io_num = SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true
    };
    esp_err_t e = i2c_new_master_bus(&b, &bus);
    if (e != ESP_OK) return e;
    const i2c_device_config_t d = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = SENSOR_ADDR,
        .scl_speed_hz = 100000
    };
    return i2c_master_bus_add_device(bus, &d, &dev);
#endif
}
esp_err_t sensor_read(float *humidity)
{
#if SIMULATION
    static unsigned n;
    vTaskDelay(pdMS_TO_TICKS(250));
    ++n;
    if (n % 10 >= 6 && n % 10 <= 8) return ESP_ERR_TIMEOUT;
    *humidity = 48.0f + (float)(n % 6) * 0.2f;
    return ESP_OK;
#else
    const uint8_t command[] = {0x24, 0x00};
    uint8_t data[6];
    esp_err_t e = i2c_master_transmit(dev, command, sizeof(command), 100);
    if (e != ESP_OK) return e;
    vTaskDelay(pdMS_TO_TICKS(20));
    e = i2c_master_receive(dev, data, sizeof(data), 100);
    if (e != ESP_OK) return e;
    if (crc(data) != data[2] || crc(data + 3) != data[5])
        return ESP_ERR_INVALID_CRC;
    *humidity = 100.0f * ((data[3] << 8) | data[4]) / 65535.0f;
    return ESP_OK;
#endif
}
