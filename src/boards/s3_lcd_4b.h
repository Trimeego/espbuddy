// The Waveshare ESP32-S3-Touch-LCD-4B: 4", 480 x 480, ST7701 over 16-bit RGB, GT911 touch, and audio, a battery
// charger, a clock chip and a motion sensor (plans/multi-board-plan.md). Pins from Waveshare's board package,
// waveshare/esp32_s3_touch_lcd_4b 2.0.0, and timing from esp_lcd_st7701's 480 x 480 panel; checked on the board in
// phase 3. A feature is true here only once the firmware supports it.
// Waveshare's documentation: https://docs.waveshare.com/ESP32-S3-Touch-LCD-4B
#pragma once

namespace board {

inline constexpr Description kBoard = {
    .id = "s3-lcd-4b",
    .name = "Waveshare ESP32-S3-Touch-LCD-4B",
    .width = 480,
    .height = 480,
    .rgb = {.hsync = 46, .vsync = 3, .de = 17, .pclk = 9,
            .data = {40, 41, 42, 2, 1,         // blue
                     21, 8, 18, 45, 38, 39,    // green
                     10, 11, 12, 13, 14},      // red
            .hsync_front_porch = 20, .hsync_pulse_width = 10, .hsync_back_porch = 10,
            .vsync_front_porch = 10, .vsync_pulse_width = 10, .vsync_back_porch = 10,
            .pclk_hz = 16000000,
            .bounce_rows = 20},
    .backlight = 4,
    .backlight_inverted = true,
    .i2c = {.sda = 47, .scl = 48},  // shared by the touchscreen, expander, codecs, clock, motion sensor and power chip
    .touch = {.turned = true},  // the display is turned 180 degrees by its controller, the touchscreen in software
    .features = {.sound = true, .clock = true, .power_key = true},
};

}  // namespace board
