#ifdef AQUARIUM_ESP32C3

#include "esp32c3_display.h"
#include "aquarium_scene.h"

#include <Arduino.h>
#include <driver/spi_master.h>
#include <esp_lcd_panel_commands.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_vendor.h>
#include <freertos/semphr.h>

namespace {

constexpr int kClockPin = 3;
constexpr int kDataPin = 9;
constexpr int kResetPin = 2;
constexpr int kCommandPin = 1;
constexpr int kBacklightPin = 0;
constexpr int kSpiFrequency = 40000000;
constexpr auto kSpiHost = SPI2_HOST;
constexpr size_t kPixelCount = aquarium::kWidth * aquarium::kHeight;
// SPI2's transaction limit is 32 KiB. Queue one screen in four strips.
constexpr int kStripCount = 4;
constexpr size_t kStripBytes = kPixelCount * sizeof(uint16_t) / kStripCount;
static_assert(aquarium::kWidth == 240 && aquarium::kHeight == 240, "Panel dimensions must match the renderer");

// The C3 framebuffer lives in internal DRAM. Align it for direct DMA reads.
alignas(4) uint16_t transferPixels[kPixelCount];
esp_lcd_panel_io_handle_t panelIo;
SemaphoreHandle_t transferDone;
StaticSemaphore_t transferDoneStorage;

bool colorTransferred(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t*, void* context) {
  BaseType_t taskWoken = pdFALSE;
  xSemaphoreGiveFromISR(static_cast<SemaphoreHandle_t>(context), &taskWoken);
  return taskWoken == pdTRUE;
}

}  // namespace

void initEsp32C3Display() {
  transferDone = xSemaphoreCreateBinaryStatic(&transferDoneStorage);
  xSemaphoreGive(transferDone);

  spi_bus_config_t bus{};
  bus.sclk_io_num = kClockPin;
  bus.mosi_io_num = kDataPin;
  bus.miso_io_num = -1;
  bus.quadwp_io_num = -1;
  bus.quadhd_io_num = -1;
  bus.max_transfer_sz = kStripBytes;
  ESP_ERROR_CHECK(spi_bus_initialize(kSpiHost, &bus, SPI_DMA_CH_AUTO));

  esp_lcd_panel_io_spi_config_t io{};
  io.cs_gpio_num = -1;
  io.dc_gpio_num = kCommandPin;
  io.spi_mode = 3;  // Match the SPI timing used by this ST7789 module without CS.
  io.pclk_hz = kSpiFrequency;
  io.trans_queue_depth = kStripCount;
  io.on_color_trans_done = colorTransferred;
  io.user_ctx = transferDone;
  io.lcd_cmd_bits = 8;
  io.lcd_param_bits = 8;
  ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(reinterpret_cast<esp_lcd_spi_bus_handle_t>(kSpiHost), &io, &panelIo));

  esp_lcd_panel_dev_config_t config{};
  config.reset_gpio_num = kResetPin;
  config.color_space = ESP_LCD_COLOR_SPACE_RGB;
  config.bits_per_pixel = 16;
  esp_lcd_panel_handle_t panel;
  ESP_ERROR_CHECK(esp_lcd_new_panel_st7789(panelIo, &config, &panel));
  ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
  delay(150);
  ESP_ERROR_CHECK(esp_lcd_panel_init(panel));
  ESP_ERROR_CHECK(esp_lcd_panel_invert_color(panel, true));

  constexpr uint8_t window[] = {0, 0, 0, 239};
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(panelIo, LCD_CMD_CASET, window, sizeof(window)));
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(panelIo, LCD_CMD_RASET, window, sizeof(window)));
  pinMode(kBacklightPin, OUTPUT);
  digitalWrite(kBacklightPin, HIGH);
}

void queueEsp32C3Frame(const uint16_t* pixels) {
  if (xSemaphoreTake(transferDone, pdMS_TO_TICKS(100)) != pdTRUE) {
    ESP_ERROR_CHECK(ESP_ERR_TIMEOUT);
  }
  // Stage big-endian RGB565 so rendering can reuse its framebuffer during DMA.
  for (size_t i = 0; i < kPixelCount; ++i) {
    transferPixels[i] = __builtin_bswap16(pixels[i]);
  }
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_color(panelIo, LCD_CMD_RAMWR, transferPixels, sizeof(transferPixels)));
}

#endif
