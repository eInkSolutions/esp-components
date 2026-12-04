#include "e_paper_7in3_cxx.hpp"
#include "EpdCommands.hpp"
#include "EpdFramebuffer.hpp"
#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_err.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_interface.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_io_interface.h"
#include "esp_lcd_panel_ops.h"
#include "esp_log.h"
#include "esp_log_level.h"
#include "freertos/idf_additions.h"
#include "freertos/projdefs.h"
#include "lwip/priv/nd6_priv.h"
#include "portmacro.h"
#include "soc/gpio_num.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>
#include <sys/cdefs.h>

const static char *TAG = "EPD_DRIVER";

namespace Epd {

bool Panel7in3::onColorTransferDone(esp_lcd_panel_io_handle_t panel_io,
                                    esp_lcd_panel_io_event_data_t *edata,
                                    void *user_ctx) {
  auto *self = static_cast<Panel7in3 *>(user_ctx);

  BaseType_t highPriorityTaskWoken = pdFALSE;

  xSemaphoreGiveFromISR(self->transferDoneSemaphore_, &highPriorityTaskWoken);

  return highPriorityTaskWoken == pdTRUE;
}

esp_err_t Panel7in3::init(esp_lcd_panel_io_handle_t io) {
  io_ = io;
  ESP_RETURN_ON_ERROR(esp_lcd_new_panel_7in3e(panel_dev_config_), TAG,
                      "Failed creating new panel");

#ifdef CONFIG_EPD_BUSY_INTERRUPT_ENABLED

  // make sure busy pin is not GPIO36 or GPIO39
  if (busyGpio_ == GPIO_NUM_36 || busyGpio_ == GPIO_NUM_39) {
    ESP_LOGE(TAG, "BUSY GPIO %d is not supported", busyGpio_);
    return ESP_ERR_INVALID_ARG;
  }

  ESP_RETURN_ON_ERROR(configureBusyInterrupt(), TAG,
                      "Failed to configure BUSY GPIO");

  ESP_RETURN_ON_ERROR(registerBusyInterrupt(), TAG,
                      "Failed to register BUSY ISR");

  // make sure busy pin is not GPIO36 or GPIO39
  if (busyGpio_ == GPIO_NUM_36 || busyGpio_ == GPIO_NUM_39) {
    ESP_LOGE(TAG, "BUSY GPIO %d is not supported", busyGpio_);
    return ESP_ERR_INVALID_ARG;
  }

  // Keep the interrupt disabled until a refresh starts.
  ESP_RETURN_ON_ERROR(gpio_intr_disable(busyGpio_), TAG,
                      "Failed to disable BUSY interrupt");

#endif // CONFIG_EPD_BUSY_INTERRUPT_ENABLED

  return ESP_OK;
}

#ifdef CONFIG_EPD_BUSY_INTERRUPT_ENABLED

void Panel7in3::busyIsrHandler(void *arg) {
  auto *panel = static_cast<Panel7in3 *>(arg);

  panel->handleBusyInterrupt();
}

esp_err_t Panel7in3::configureBusyInterrupt() {
  gpio_config_t config = {};

  config.pin_bit_mask = 1ULL << busyGpio_;
  config.mode = GPIO_MODE_INPUT;
  config.pull_up_en = GPIO_PULLUP_DISABLE;
  config.pull_down_en = GPIO_PULLDOWN_DISABLE;

  // BUSY: LOW = busy, HIGH = idle.
  // Trigger when refresh finishes: LOW -> HIGH.
  config.intr_type = GPIO_INTR_POSEDGE;

  return gpio_config(&config);
}

esp_err_t Panel7in3::registerBusyInterrupt() {
  return gpio_isr_handler_add(busyGpio_, Panel7in3::busyIsrHandler, this);
}

void Panel7in3::handleBusyInterrupt() {
  BaseType_t higherPriorityTaskWoken = pdFALSE;

  xSemaphoreGiveFromISR(refreshDoneSemaphore_, &higherPriorityTaskWoken);

  if (higherPriorityTaskWoken) {
    portYIELD_FROM_ISR();
  }
}
#endif // CONFIG_EPD_BUSY_INTERRUPT_ENABLED

esp_err_t Panel7in3::waitUntilIdle() {
#ifdef CONFIG_EPD_BUSY_INTERRUPT_ENABLED

  // Discard stale notifications from previous waits.
  while (xSemaphoreTake(refreshDoneSemaphore_, 0) == pdTRUE) {
  }

  // Enable the interrupt only while waiting for BUSY.
  ESP_RETURN_ON_ERROR(gpio_intr_enable(busyGpio_), TAG,
                      "Failed to enable BUSY interrupt");

  // The display may already be idle.
  if (gpio_get_level(busyGpio_) != 0) {
    ESP_RETURN_ON_ERROR(gpio_intr_disable(busyGpio_), TAG,
                        "Failed to disable BUSY interrupt");
    return ESP_OK;
  }

  // Wait for the ISR to notify us that BUSY went HIGH.
  if (xSemaphoreTake(refreshDoneSemaphore_, timeout_) != pdTRUE) {
    gpio_intr_disable(busyGpio_);
    return ESP_ERR_TIMEOUT;
  }

  ESP_RETURN_ON_ERROR(gpio_intr_disable(busyGpio_), TAG,
                      "Failed to disable BUSY interrupt");

#else

  const TickType_t start = xTaskGetTickCount();

  while (gpio_get_level(busyGpio_) == 0) {
    // if ((xTaskGetTickCount() - start) >= pdMS_TO_TICKS(40000)) {
    // ESP_LOGE(TAG, "Timeout waiting for EPD BUSY");

    // return ESP_ERR_TIMEOUT;
    // }
    vTaskDelay(pdMS_TO_TICKS(15));
  }

#endif

  // Only call this after successful completion.
  if (busyCompleteCallback_) {
    busyCompleteCallback_(busyCompleteUserCtx_);
  }

  return ESP_OK;
}

esp_err_t Panel7in3::refresh(const esp_lcd_panel_io_handle_t &io) {
  ESP_RETURN_ON_ERROR(sendRefreshCommand(io), TAG, "Failed to start refresh");

  ESP_RETURN_ON_ERROR(waitUntilIdle(), TAG, "Refresh handling error");

  return ESP_OK;
}

esp_err_t Panel7in3::drawImage(const Epd::Framebuffer &framebuffer) {

  esp_lcd_panel_io_handle_t io = io_;

  if (!framebuffer.data()) {
    ESP_LOGE(TAG, "No data object");
    return ESP_ERR_INVALID_ARG;
  }

  ESP_LOGI(TAG, "Sending bitmap now...");
  // TODO: implement more
  // ESP_RETURN_ON_ERROR(
  //     esp_lcd_panel_draw_bitmap(this->panel_handle_, 0, 0,
  //     framebuffer.width(),
  //                               framebuffer.height(), framebuffer.data()),
  //     TAG, "error transferring framebuffer");
  esp_err_t err =
      esp_lcd_panel_draw_bitmap(this->panel_handle_, 0, 0, framebuffer.width(),
                                framebuffer.height(), framebuffer.data());

  if (err != ESP_OK) {
    ESP_LOGE(TAG, "draw_bitmap failed: %s (0x%x)", esp_err_to_name(err), err);
    return err;
  }

  ESP_RETURN_ON_ERROR(esp_lcd_panel_disp_on_off(this->panel_handle_, true), TAG,
                      "Turning on command failed!");

  // Refresh screen here
  ESP_RETURN_ON_ERROR(refresh(io), TAG,
                      "error sending refresh command to e-paper");

  // Turn off display to save consumption and not burn epaper display
  ESP_RETURN_ON_ERROR(esp_lcd_panel_disp_on_off(this->panel_handle_, false),
                      TAG, "Failed to turn off display!");

  ESP_LOGI(TAG, "finished!");
  return ESP_OK;
}

esp_err_t Panel7in3::sendDrawCommand(esp_lcd_panel_io_handle_t io) {
  EpdCommands::Command startCommand = EpdCommands::DataStart;

  ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(io, startCommand.opcode,
                                                startCommand.data,
                                                startCommand.dataSize),
                      TAG, "data start framebuffer transmition err");

  return ESP_OK;
}

esp_err_t Panel7in3::sendImageDataRoutine(esp_lcd_panel_io_handle_t io,
                                          const void *colorData,
                                          size_t colorSize) {
  constexpr size_t CHUNK_SIZE = 4096;

  // TODO: move transfer buffer creation to class (as member variable) to ensure
  // it is always available
  uint8_t *dmaBuffer =
      (uint8_t *)heap_caps_malloc(CHUNK_SIZE, MALLOC_CAP_DMA | MALLOC_CAP_8BIT);

  if (!dmaBuffer) {
    return ESP_ERR_NO_MEM;
  }

  const uint8_t *imageSrc = static_cast<const uint8_t *>(colorData);

  esp_err_t ret = ESP_OK;

  for (size_t offset = 0; offset < colorSize; offset += CHUNK_SIZE) {
    size_t bytesToSend = std::min(CHUNK_SIZE, colorSize - offset);

    memcpy(dmaBuffer, imageSrc + offset, bytesToSend);

    ret = esp_lcd_panel_io_tx_color(io, -1, dmaBuffer, bytesToSend);

    if (ret != ESP_OK) {
      break;
    }

    if (xSemaphoreTake(transferDoneSemaphore_, portMAX_DELAY) != pdTRUE) {
      ret = ESP_FAIL;
      break;
    }
  }

  heap_caps_free(dmaBuffer);
  return ret;
}

esp_err_t Panel7in3::sendRefreshCommand(esp_lcd_panel_io_handle_t io) {
  EpdCommands::Command refreshCommand = EpdCommands::DataRefresh;

  ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(io, (int)refreshCommand.opcode,
                                                refreshCommand.data,
                                                refreshCommand.dataSize),
                      TAG, "refresh command error");
  return ESP_OK;
}

esp_err_t Panel7in3::sendSecondSettingsCommand(esp_lcd_panel_io_handle_t io) {
  EpdCommands::Command secondSettingsCommand = EpdCommands::SecondSettings;

  ESP_RETURN_ON_ERROR(
      esp_lcd_panel_io_tx_param(io, (int)secondSettingsCommand.opcode,
                                secondSettingsCommand.data,
                                secondSettingsCommand.dataSize),
      TAG, "second settings command error");
  return ESP_OK;
}

esp_err_t Panel7in3::sendPowerOffCommand(esp_lcd_panel_io_handle_t io) {
  EpdCommands::Command powerOffCommand = EpdCommands::PowerOff;

  ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(io, (int)powerOffCommand.opcode,
                                                powerOffCommand.data,
                                                powerOffCommand.dataSize),
                      TAG, "power off command error");
  return ESP_OK;
}

esp_err_t Panel7in3::sendPowerOnCommand(esp_lcd_panel_io_handle_t io) {
  EpdCommands::Command powerOnCommand = EpdCommands::PowerOn;

  ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(io, (int)powerOnCommand.opcode,
                                                powerOnCommand.data,
                                                powerOnCommand.dataSize),
                      TAG, "power on command error");
  return ESP_OK;
}

esp_err_t Panel7in3::sendSleepModeCommand(esp_lcd_panel_io_handle_t io) {
  EpdCommands::Command deepSleepCommand = EpdCommands::DeepSleep;

  ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(io, deepSleepCommand.opcode,
                                                deepSleepCommand.data,
                                                deepSleepCommand.dataSize),
                      TAG, "deep sleep command error");
  return ESP_OK;
}

void Panel7in3::sendCommand(const EpdCommands::Command &command,
                            esp_lcd_panel_io_handle_t io) {
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(io, command.opcode, command.data,
                                            command.dataSize));
}

esp_err_t Panel7in3::registerBusyCompleteCallback(BusyCompleteCallback callback,
                                                  void *user_ctx) {
  if (callback == nullptr) {
    ESP_LOGE(TAG, "Refresh-done callback must not be null");
    return ESP_ERR_INVALID_ARG;
  }

  busyCompleteCallback_ = callback;
  busyCompleteUserCtx_ = user_ctx;

  return ESP_OK;
}

esp_err_t Panel7in3::panelReset(esp_lcd_panel_t *panel) {
  auto *self = __containerof(panel, Panel7in3, panel_);
  return self->reset();
}

esp_err_t Panel7in3::reset() {
  if (resetGpio_ == GPIO_NUM_NC) {
    return ESP_ERR_INVALID_STATE;
  }

  ESP_RETURN_ON_ERROR(gpio_set_level(resetGpio_, resetLevel_), TAG,
                      "Failed to set reset GPIO");
  vTaskDelay(pdMS_TO_TICKS(20));

  ESP_RETURN_ON_ERROR(gpio_set_level(resetGpio_, !resetLevel_), TAG,
                      "Failed to set reset GPIO");
  vTaskDelay(pdMS_TO_TICKS(2));

  ESP_RETURN_ON_ERROR(gpio_set_level(resetGpio_, resetLevel_), TAG,
                      "Failed to set reset GPIO");
  vTaskDelay(pdMS_TO_TICKS(20));

  return waitUntilIdle();
}

esp_err_t Panel7in3::panelInit(esp_lcd_panel_t *panel) {
  auto *self = __containerof(panel, Panel7in3, panel_);
  esp_lcd_panel_io_handle_t io = self->io_;

  // Software Reset (SWRST)
  ESP_RETURN_ON_ERROR(self->reset(), TAG, "Panel reset failed");

  // epaper register init INFO: hard to read
  uint8_t customDataCmdOne[] = {0x49, 0x55, 0x20, 0x08, 0x09, 0x18};
  self->sendCommand(
      EpdCommands::create(0xAA, customDataCmdOne, sizeof(customDataCmdOne)),
      io);

  uint8_t customDataCmdTwo[] = {0x3F};
  self->sendCommand(
      EpdCommands::create(0x01, customDataCmdTwo, sizeof(customDataCmdTwo)),
      io);

  uint8_t customDataCmdThree[] = {0x5F, 0x69};
  self->sendCommand(
      EpdCommands::create(0x00, customDataCmdThree, sizeof(customDataCmdThree)),
      io);

  uint8_t customDataCmdFour[] = {0x00, 0x54, 0x00, 0x44};
  self->sendCommand(
      EpdCommands::create(0x03, customDataCmdFour, sizeof(customDataCmdFour)),
      io);

  uint8_t customDataCmdFive[] = {0x40, 0x1F, 0x1F, 0x2C};
  self->sendCommand(
      EpdCommands::create(0x05, customDataCmdFive, sizeof(customDataCmdFive)),
      io);

  uint8_t customDataCmdSix[] = {0x6F, 0x1F, 0x17, 0x49};
  self->sendCommand(
      EpdCommands::create(0x06, customDataCmdSix, sizeof(customDataCmdSix)),
      io);

  uint8_t customDataCmdSeven[] = {0x6F, 0x1F, 0x1F, 0x22};
  self->sendCommand(
      EpdCommands::create(0x08, customDataCmdSeven, sizeof(customDataCmdSeven)),
      io);

  uint8_t customDataCmdEight[] = {0x03};
  self->sendCommand(
      EpdCommands::create(0x30, customDataCmdEight, sizeof(customDataCmdEight)),
      io);

  uint8_t customDataCmdNine[] = {0x3F};
  self->sendCommand(
      EpdCommands::create(0x50, customDataCmdNine, sizeof(customDataCmdNine)),
      io);

  uint8_t customDataCmdTen[] = {0x02, 0x00};
  self->sendCommand(
      EpdCommands::create(0x60, customDataCmdTen, sizeof(customDataCmdTen)),
      io);

  uint8_t customDataCmdEleven[] = {0x03, 0x20, 0x01, 0xE0};
  self->sendCommand(EpdCommands::create(0x61, customDataCmdEleven,
                                        sizeof(customDataCmdEleven)),
                    io);

  uint8_t customDataCmdTwelve[] = {0x01};
  self->sendCommand(EpdCommands::create(0x84, customDataCmdTwelve,
                                        sizeof(customDataCmdTwelve)),
                    io);
  uint8_t customDataCmdThirteen[] = {0x2F};
  self->sendCommand(EpdCommands::create(0xE3, customDataCmdThirteen,
                                        sizeof(customDataCmdThirteen)),
                    io);
  // epaper register init end

  self->sendPowerOnCommand(io);

  ESP_RETURN_ON_ERROR(self->waitUntilIdle(), TAG, "Refresh handling error");
  return ESP_OK;
}

esp_err_t Panel7in3::panelDel(esp_lcd_panel_t *panel) {
  auto *self = __containerof(panel, Panel7in3, panel_);

  if (self->resetGpio_ != GPIO_NUM_NC) {
    gpio_reset_pin(self->resetGpio_);
  }
  gpio_reset_pin(self->busyGpio_);
  //
  // if (self->framebuffer_) {
  // INFO: Framebuffer not externally owned
  // }
  return ESP_OK;
}

esp_err_t Panel7in3::panelDispOnOff(esp_lcd_panel_t *panel, bool on_off) {
  auto *self = __containerof(panel, Panel7in3, panel_);

  if (on_off) {
    ESP_RETURN_ON_ERROR(self->sendPowerOnCommand(self->io_), TAG,
                        "Power ON failed!");
  } else {
    ESP_RETURN_ON_ERROR(self->sendPowerOffCommand(self->io_), TAG,
                        "Power OFF failed!");
  }

  ESP_RETURN_ON_ERROR(self->waitUntilIdle(), TAG, "Idle timeout");

  return ESP_OK;
}

esp_err_t Panel7in3::panelDrawBitmap(esp_lcd_panel_t *panel, int x_start,
                                     int y_start, int x_end, int y_end,
                                     const void *color_data) {
  auto *self = __containerof(panel, Panel7in3, panel_);

  // TODO: have to use chunking SPI transmition here!

  ESP_RETURN_ON_FALSE(color_data, ESP_ERR_INVALID_ARG, TAG, "bitmap is null");
  ESP_RETURN_ON_FALSE((x_start < x_end) && (y_start < y_end),
                      ESP_ERR_INVALID_ARG, TAG,
                      "start position must be smaller than end position");

  const size_t width = x_end - x_start;
  const size_t height = y_end - y_start;
  const size_t len = width * height / 2;

  ESP_RETURN_ON_ERROR(self->sendDrawCommand(self->io_), TAG,
                      "Error sending draw Command!");

  ESP_RETURN_ON_ERROR(self->sendImageDataRoutine(self->io_, color_data, len),
                      TAG, "Error sending data to panel!");

  // Turn on display and off
  esp_lcd_panel_disp_on_off(self->panel_handle_, true);
  // Second setings
  self->sendSecondSettingsCommand(self->io_);
  self->sendRefreshCommand(self->io_);
  esp_lcd_panel_disp_on_off(self->panel_handle_, false);
  self->waitUntilIdle();

  return ESP_OK;
}

esp_err_t Panel7in3::esp_lcd_new_panel_7in3e(
    const esp_lcd_panel_dev_config_t *const panel_dev_config) {

  ESP_RETURN_ON_FALSE(panel_dev_config, ESP_ERR_INVALID_ARG, TAG,
                      "panel_dev_config is NULL");

  auto *panel = new (std::nothrow) esp_lcd_panel_t{};

  ESP_RETURN_ON_FALSE(panel, ESP_ERR_NO_MEM, TAG,
                      "Failed to allocate panel context");

  const auto *epaper_config = static_cast<const esp_lcd_panel7in3_config_t *>(
      panel_dev_config->vendor_config);

  ESP_RETURN_ON_FALSE(epaper_config, ESP_ERR_INVALID_ARG, TAG,
                      "Missing e-paper configuration");

  // panel int function and other fields

  busyGpio_ = static_cast<gpio_num_t>(epaper_config->busy_gpio_num);
  resetGpio_ = static_cast<gpio_num_t>(panel_dev_config->reset_gpio_num);
  resetLevel_ = panel_dev_config->flags.reset_active_high;
  busyLevel_ = false;

  // Register the ESP-IDF interface callbacks.
  panel_.del = panelDel;
  panel_.reset = panelReset;
  panel_.init = panelInit;
  panel_.draw_bitmap = panelDrawBitmap;
  // panel_.invert_color = panelInvertColor;
  // panel_.set_gap = panelSetGap;
  // panel_.mirror = panelMirror;
  // panel_.swap_xy = panelSwapXY;
  panel_.disp_on_off = panelDispOnOff;

  panel_handle_ = &panel_;
  ESP_LOGD(TAG, "new 7in3e panel @%p", panel_);

  return ESP_OK;
}
} // namespace Epd
