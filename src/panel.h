// The 480x480 ST7701S panel: RGB565 frame buffers in PSRAM, refreshed continuously.
#pragma once
#include <cstdint>

namespace panel {

constexpr int kWidth = 480;
constexpr int kHeight = 480;
constexpr int kBuffers = 2;

void init(uint32_t pclk_hz);
// Turns the backlight off, puts the controller to sleep and stops refreshing, for a doze. The frame buffers go too.
// init() starts it all again, with new buffers. Call both from core 0, where the refresh interrupt belongs.
void stop();
uint16_t *buffer(int index);
// Shows a frame buffer from the next refresh. Returns once the other buffer is free to draw into,
// and at least `refreshes` refreshes after the previous call returned.
void show(int index, int refreshes = 1);
void set_brightness(int percent);
void set_pixel_clock(uint32_t pclk_hz);
// Refreshes since startup.
uint32_t refresh_count();

}  // namespace panel
