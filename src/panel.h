// The 480x480 ST7701S panel: RGB565 frame buffers in PSRAM, refreshed continuously.
#pragma once
#include <cstdint>

namespace panel {

constexpr int kWidth = 480;
constexpr int kHeight = 480;
constexpr int kBuffers = 2;

void init(uint32_t pclk_hz);
uint16_t *buffer(int index);
// Shows a frame buffer from the next refresh.
void show(int index);
void set_pixel_clock(uint32_t pclk_hz);
// Refreshes since startup.
uint32_t refresh_count();

}  // namespace panel
