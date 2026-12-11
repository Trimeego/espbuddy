// The board's RGB display: RGB565 frame buffers in PSRAM, refreshed continuously.
#pragma once
#include <cstdint>

#include "board.h"
#include "canvas.h"

namespace panel {

constexpr int kWidth = board::kBoard.width;
constexpr int kHeight = board::kBoard.height;
constexpr int kBuffers = 2;
static_assert(kWidth == face::Canvas::kSize && kHeight == face::Canvas::kSize, "the renderer draws 480 x 480 only");

// Starts the display at the board's pixel clock, dark until the first set_brightness().
void init();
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
