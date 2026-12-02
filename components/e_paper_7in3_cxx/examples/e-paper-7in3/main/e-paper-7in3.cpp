#include "EpdFramebuffer.hpp"
#include "e_paper_7in3_cxx.hpp"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_err.h"
#include "esp_log.h"

#include "driver/gpio.h"
#include "driver/spi_master.h"

#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include <cstdint>
#include <cstring>
#include <stddef.h>
#include <stdint.h>

// #################### Load Image from .bin file #######################
extern const uint8_t
    splash_logo_bin_start[] asm("_binary_splash_logo_bin_start");

extern const uint8_t splash_logo_bin_end[] asm("_binary_splash_logo_bin_end");
// ########################################################################

static const char *TAG = "MAIN";

esp_err_t loadSplash(Epd::Framebuffer &framebuffer) {
  const size_t size = splash_logo_bin_end - splash_logo_bin_start;

  if (size != framebuffer.bufferSize()) {
    ESP_LOGE(TAG, "Invalid site for image data: %u", (unsigned)size);
    return ESP_ERR_INVALID_STATE;
  }

  memcpy(framebuffer.data(), splash_logo_bin_start, size);
  return ESP_OK;
}

// --------------------------------------------------
// GPIO CONFIGURATION
// Change these pins to match your hardware.
// Should mirror the configuration for the 7.3 Inch
// e-paper display from the hardware repository under
// section "GPIO Assignment"
// --------------------------------------------------

// #define EPD_MOSI GPIO_NUM_11
// #define EPD_SCLK GPIO_NUM_12
// #define EPD_CS GPIO_NUM_10
// #define EPD_DC GPIO_NUM_9
// #define EPD_RST GPIO_NUM_14
// #define EPD_BUSY GPIO_NUM_13

#define EPD_MOSI GPIO_NUM_23 // HSPI_MOSI
#define EPD_SCLK GPIO_NUM_18 // HSPI_CLK
#define EPD_CS GPIO_NUM_5    // Can be routed separately
#define EPD_DC GPIO_NUM_26
#define EPD_RST GPIO_NUM_25  // Reassigned GPIO
#define EPD_BUSY GPIO_NUM_34 // Reassigned GPIO

// --------------------------------------------------
// SPI CONFIGURATION
// --------------------------------------------------

#define EPD_SPI_HOST SPI2_HOST
#define EPD_SPI_CLOCK_HZ (10 * 1000 * 1000)

// --------------------------------------------------
// Panel Diimensions CONFIGURATION
// --------------------------------------------------
constexpr uint16_t width = 800;
constexpr uint16_t height = 480;
constexpr uint8_t pixels_per_byte = 2;

// --------------------------------------------------
// MAIN
// --------------------------------------------------

extern "C" void app_main(void) {
  ESP_LOGI(TAG, "Starting e-paper application");

  // ----------------------------------------------
  // 4. Configure e-paper panel
  // ----------------------------------------------

  esp_lcd_panel_dev_config_t panel_config = {};

  panel_config.reset_gpio_num = EPD_RST;
  panel_config.bits_per_pixel = 4;

  // Your custom vendor configuration
  Epd::esp_lcd_panel7in3_config_t epd_config = {};

  epd_config.busy_gpio_num = EPD_BUSY;

  panel_config.vendor_config = &epd_config;
  Epd::Panel7in3 epd(&panel_config, width, height, pixels_per_byte);

  // ----------------------------------------------
  // 1. Initialize SPI bus
  // ----------------------------------------------

  spi_bus_config_t bus_config = {};

  bus_config.mosi_io_num = EPD_MOSI;
  bus_config.miso_io_num = GPIO_NUM_NC;
  bus_config.sclk_io_num = EPD_SCLK;
  bus_config.quadwp_io_num = GPIO_NUM_NC;
  bus_config.quadhd_io_num = GPIO_NUM_NC;
  bus_config.max_transfer_sz = 80000;

  ESP_ERROR_CHECK(
      spi_bus_initialize(EPD_SPI_HOST, &bus_config, SPI_DMA_CH_AUTO));

  ESP_LOGI(TAG, "SPI bus initialized");

  // ----------------------------------------------
  // 2. Configure e-paper panel IO
  // ----------------------------------------------

  esp_lcd_panel_io_spi_config_t io_config = {};

  io_config.cs_gpio_num = EPD_CS;
  io_config.dc_gpio_num = EPD_DC;
  io_config.spi_mode = 0;
  io_config.pclk_hz = EPD_SPI_CLOCK_HZ;
  io_config.trans_queue_depth = 10;
  io_config.lcd_cmd_bits = 8;
  io_config.lcd_param_bits = 8;
  io_config.flags.dc_low_on_data = 0;
  io_config.flags.octal_mode = 0;
  io_config.on_color_trans_done = Epd::Panel7in3::onColorTransferDone;
  io_config.user_ctx = &epd;

  esp_lcd_panel_io_handle_t io_handle = nullptr;

  ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(
      (esp_lcd_spi_bus_handle_t)EPD_SPI_HOST, &io_config, &io_handle));

  ESP_LOGI(TAG, "Panel IO initialized");

  // ----------------------------------------------
  // 3. Configure panel GPIOs
  // ----------------------------------------------

  // Reset GPIO
  gpio_config_t rst_conf = {};

  rst_conf.pin_bit_mask = (1ULL << EPD_RST);
  rst_conf.mode = GPIO_MODE_OUTPUT;
  rst_conf.pull_up_en = GPIO_PULLUP_DISABLE;
  rst_conf.pull_down_en = GPIO_PULLDOWN_DISABLE;
  rst_conf.intr_type = GPIO_INTR_DISABLE;

  ESP_ERROR_CHECK(gpio_config(&rst_conf));

  // Busy GPIO
  gpio_config_t busy_conf = {};

  busy_conf.pin_bit_mask = (1ULL << EPD_BUSY);
  busy_conf.mode = GPIO_MODE_INPUT;
  busy_conf.pull_up_en = GPIO_PULLUP_DISABLE;
  busy_conf.pull_down_en = GPIO_PULLDOWN_DISABLE;
  busy_conf.intr_type = GPIO_INTR_DISABLE;

  ESP_ERROR_CHECK(gpio_config(&busy_conf));

  // Your driver should configure BUSY separately
  // when busy interrupts are enabled.

  // ----------------------------------------------
  // 5. Create your Panel7in3 instance
  // ----------------------------------------------
  // Epd::Panel7in3 epd(io_handle, &panel_config, width, height,
  // pixels_per_byte);
  ESP_LOGI(TAG, "Calling epd.init()");
  esp_err_t ret = epd.init(io_handle);

  ESP_LOGI(TAG, "epd.init() returned: %s", esp_err_to_name(ret));

  ESP_ERROR_CHECK(ret);

  // You need to call your panel constructor/factory
  // and connect the SPI IO handle here.
  //
  // For example, adapt this to your actual class API:
  //
  // ESP_ERROR_CHECK(epd.esp_lcd_new_panel_7in3e(&panel_config));
  //
  // epd.setPanelIO(io_handle);
  //
  // Or use the constructor that accepts io_handle.

  // ----------------------------------------------
  // 6. Initialize the display
  // ----------------------------------------------

  // Example if your class exposes an ESP-IDF
  // panel handle:
  //
  // ESP_ERROR_CHECK(esp_lcd_panel_reset(epd.panel_handle_));
  // ESP_ERROR_CHECK(esp_lcd_panel_init(epd.panel_handle_));

  ESP_LOGI(TAG, "Calling esp_lcd_panel_init()");

  ret = esp_lcd_panel_init(epd.getEspLcdPanelHandleType());

  ESP_LOGI(TAG, "esp_lcd_panel_init() returned: %s", esp_err_to_name(ret));

  ESP_ERROR_CHECK(ret);

  ESP_LOGI(TAG, "E-paper initialization complete");

  // ----------------------------------------------
  // 7. Create framebuffer
  // ----------------------------------------------
  auto &frameBuffer = epd.framebuffer();

  ESP_ERROR_CHECK(frameBuffer.allocate());

  // frameBuffer.setPixel(100, 100, 0x0);
  // frameBuffer.setPixel(101, 100, 0xF);
  ESP_ERROR_CHECK(loadSplash(frameBuffer));

  // Adapt this to your Framebuffer constructor.
  //
  // Epd::Framebuffer framebuffer(800, 480);
  //
  // Fill the framebuffer with white.
  //
  // memset(framebuffer.data(), 0xFF,
  //        framebuffer.width() * framebuffer.height() / 2);

  // ----------------------------------------------
  // 8. Draw framebuffer
  // ----------------------------------------------

  // ESP_ERROR_CHECK(epd.drawImage(framebuffer));
  epd.drawImage(epd.framebuffer());

  ESP_LOGI(TAG, "Application initialized");

  while (true) {
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}
