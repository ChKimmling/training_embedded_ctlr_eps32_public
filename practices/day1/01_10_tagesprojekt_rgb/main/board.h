#pragma once
#include "driver/gpio.h"
/* Set to 1 for a board-only test with console display and simulated sensor. */
#define SIMULATION 0
#define BUTTON_GPIO GPIO_NUM_28
#define RGB_GPIO GPIO_NUM_27
#define SDA_GPIO GPIO_NUM_4
#define SCL_GPIO GPIO_NUM_5
#define SENSOR_ADDR 0x45
#define SPI_MOSI GPIO_NUM_6
#define SPI_SCLK GPIO_NUM_8
#define SPI_CS GPIO_NUM_10
#define SPI_DC GPIO_NUM_24
#define SPI_RST GPIO_NUM_23
