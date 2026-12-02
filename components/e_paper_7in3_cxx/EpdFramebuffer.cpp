#include "EpdFramebuffer.hpp"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include <cstring>

using namespace Epd;

const static char *TAG = "EPD_DRIVER";

Framebuffer::Framebuffer(uint16_t width, uint16_t height, uint8_t pixelsPerByte)
    : width_(width), height_(height), pixelsPerByte_(pixelsPerByte) {}

esp_err_t Framebuffer::allocate() {
  if (data_ != nullptr) {
    return ESP_OK;
  }

  ESP_LOGI(TAG, "Free heap: %zu", esp_get_free_heap_size());

  ESP_LOGI(TAG, "Largest internal block: %zu",
           heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));

  ESP_LOGI(TAG, "Largest DMA block: %zu",
           heap_caps_get_largest_free_block(MALLOC_CAP_DMA));

  ESP_LOGI(TAG, "Free PSRAM: %zu", heap_caps_get_free_size(MALLOC_CAP_SPIRAM));

  ESP_LOGI(TAG, "Largest PSRAM block: %zu",
           heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));

  data_ = static_cast<uint8_t *>(
      heap_caps_malloc(bufferSize(), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!data_) {
    return ESP_ERR_NO_MEM;
  }

  memset(data_, 0xFF, bufferSize());

  return ESP_OK;
}

void Framebuffer::release() {
  if (data_ != nullptr) {
    free(data_);
    data_ = nullptr;
  }
}
