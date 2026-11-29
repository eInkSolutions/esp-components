#include "EpdFramebuffer.hpp"
#include "esp_heap_caps.h"
#include <cstring>

using namespace Epd;

Framebuffer::Framebuffer(uint16_t width, uint16_t height, uint8_t pixelsPerByte)
    : width_(width), height_(height), pixelsPerByte_(pixelsPerByte) {}

esp_err_t Framebuffer::allocate() {
  if (data_ != nullptr) {
    return ESP_OK;
  }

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
