#pragma once

#include "EpdCommands.hpp"
#include "EpdFramebuffer.hpp"
#include "esp_err.h"
#include "esp_lcd_panel_dev.h"
#include "esp_lcd_panel_interface.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_types.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <cstddef>
#include <cstdint>

namespace Epd {

typedef struct {
  int busy_gpio_num; /*!< GPIO num of the BUSY pin */
  bool
      non_copy_mode; /*!< If the bitmap would be copied or not.
                      *   Image rotation and mirror is limited when enabling. */
} esp_lcd_panel7in3_config_t;

class Panel7in3 {
public:
  Panel7in3(const esp_lcd_panel_dev_config_t *const panel_dev_config,
            uint16_t width, uint16_t height, uint8_t pixelsPerByte)
      : io_(nullptr), panel_dev_config_(panel_dev_config),
        framebuffer_(width, height, pixelsPerByte) {}

  ~Panel7in3();

  Panel7in3(const Panel7in3 &) = delete;
  Panel7in3 &operator=(const Panel7in3 &) = delete;

  esp_err_t init(esp_lcd_panel_io_handle_t io);

  esp_err_t drawImage(const Epd::Framebuffer &framebuffer);

  esp_err_t refresh(const esp_lcd_panel_io_handle_t &io);
  esp_err_t waitIdle();

  esp_err_t waitUntilIdle();

  using BusyCompleteCallback = void (*)(void *user_ctx);

  esp_err_t registerBusyCompleteCallback(BusyCompleteCallback callback,
                                         void *user_ctx);

  Framebuffer &framebuffer() { return framebuffer_; }

  const Framebuffer &framebuffer() const { return framebuffer_; }

  esp_lcd_panel_handle_t getEspLcdPanelHandleType() { return panel_handle_; }

  static bool onColorTransferDone(esp_lcd_panel_io_handle_t panel_io,
                                  esp_lcd_panel_io_event_data_t *edata,
                                  void *user_ctx);

  SemaphoreHandle_t transferDoneSemaphore_;

private:
  TickType_t timeout_ = pdMS_TO_TICKS(30000);

  esp_lcd_panel_t panel_{};
  esp_lcd_panel_handle_t panel_handle_ = nullptr;
  esp_lcd_panel_io_handle_t io_ = nullptr;
  const esp_lcd_panel_dev_config_t *panel_dev_config_;

  gpio_num_t resetGpio_ = GPIO_NUM_NC;
  gpio_num_t busyGpio_;

  bool resetLevel_;
  bool busyLevel_;

  bool mirrorX_;
  bool mirrorY_;
  bool swapXY_;
  bool invertColor_;

  Framebuffer framebuffer_;

  BusyCompleteCallback busyCompleteCallback_ = nullptr;
  void *busyCompleteUserCtx_ = nullptr;

  void sendCommand(const EpdCommands::Command &command,
                   esp_lcd_panel_io_handle_t io);
  void sendData(const uint8_t *data, size_t size);

  esp_err_t esp_lcd_new_panel_7in3e(
      const esp_lcd_panel_dev_config_t *const panel_dev_config);

  esp_err_t sendDrawCommand(esp_lcd_panel_io_handle_t io);
  esp_err_t sendRefreshCommand(esp_lcd_panel_io_handle_t io);
  esp_err_t sendPowerOnCommand(esp_lcd_panel_io_handle_t io);
  esp_err_t sendPowerOffCommand(esp_lcd_panel_io_handle_t io);
  esp_err_t sendSleepModeCommand(esp_lcd_panel_io_handle_t io);
  esp_err_t sendSecondSettingsCommand(esp_lcd_panel_io_handle_t io);

  esp_err_t sendImageDataRoutine(esp_lcd_panel_io_handle_t io,
                                 const void *colorData, size_t colorSize);

#ifdef CONFIG_EPD_BUSY_INTERRUPT_ENABLED
  static void busyIsrHandler(void *arg);

  void handleBusyInterrupt();
  // esp_err_t waitForRefreshPolling();
  // esp_err_t waitForRefreshInterrupt();

  esp_err_t configureBusyInterrupt();
  esp_err_t registerBusyInterrupt();
  SemaphoreHandle_t refreshDoneSemaphore_;
#endif // CONFIG_EPD_BUSY_INTERRUPT_ENABLED

  static esp_err_t panelReset(esp_lcd_panel_t *panel);
  static esp_err_t panelInit(esp_lcd_panel_t *panel);
  static esp_err_t panelDel(esp_lcd_panel_t *panel);
  static esp_err_t panelDispOnOff(esp_lcd_panel_t *panel, bool on_off);
  static esp_err_t panelDrawBitmap(esp_lcd_panel_t *panel, int x_start,
                                   int y_start, int x_end, int y_end,
                                   const void *color_data);
  esp_err_t reset();
};

} // namespace Epd
