// The ESP32-S3-4848S040 ("GUITION"): 4", 480 x 480, ST7701S over 16-bit RGB, GT911 touch. No sound or other extras.
#pragma once

namespace board {

inline constexpr Description kBoard = {
    .id = "s3-4848s040",
    .name = "ESP32-S3-4848S040",
    .width = 480,
    .height = 480,
    .rgb = {.hsync = 16, .vsync = 17, .de = 18, .pclk = 21,
            .data = {4, 5, 6, 7, 15,          // blue
                     8, 20, 3, 46, 9, 10,     // green
                     11, 12, 13, 14, 0},      // red
            .hsync_front_porch = 10, .hsync_pulse_width = 8, .hsync_back_porch = 20,
            .vsync_front_porch = 10, .vsync_pulse_width = 8, .vsync_back_porch = 10,
            .pclk_hz = 16000000,
            .bounce_rows = 20},
    .backlight = 38,
    .backlight_inverted = false,
    .i2c = {.sda = 19, .scl = 45},
    .touch = {.turned = true},
    .features = {},
};

}  // namespace board
