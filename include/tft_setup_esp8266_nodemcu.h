#pragma once

#define USER_SETUP_LOADED
#define USER_SETUP_INFO "ESP8266_NODEMCU_ST7789"

#define ST7789_2_DRIVER
#define TFT_WIDTH 240
#define TFT_HEIGHT 240
#define TFT_RGB_ORDER TFT_RGB
#define TFT_INVERSION_ON

#define TFT_SCLK 14  // D5, hardware SPI
#define TFT_MOSI 13  // D7, hardware SPI
#define TFT_CS 15    // D8
#define TFT_DC 0     // D3
#define TFT_RST 2    // D4
#define TFT_BL 5     // D1, active low

#define SPI_FREQUENCY 40000000
#define DISABLE_ALL_LIBRARY_WARNINGS
