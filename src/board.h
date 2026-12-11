// What Buddy runs on: the one place in the firmware that knows the board. Each board describes itself in
// boards/<id>.h and keeps what only it does in boards/<id>.cpp. The build picks one: BUDDY_BOARD in platformio.ini.
#pragma once
#include <cstdint>

namespace board {

// The display's 16-bit RGB connection, and its timing.
struct Rgb {
  int hsync, vsync, de, pclk;
  int data[16];  // blue, green, then red, lowest bit first
  int hsync_front_porch, hsync_pulse_width, hsync_back_porch;
  int vsync_front_porch, vsync_pulse_width, vsync_back_porch;
  uint32_t pclk_hz;
  int bounce_rows;  // rows of the frame copied through internal memory at a time
};

struct Touch {
  int sda, scl;  // its I2C bus
  bool turned;   // turned 180 degrees from the display
};

// Hardware beyond the display and touchscreen. Absent on a board, the feature is absent, never broken.
struct Features {
  bool sound, microphone, motion, clock, battery, power_key;
};

struct Description {
  const char *id, *name;
  int width, height;
  Rgb rgb;
  int backlight;
  bool backlight_inverted;  // full duty is dark
  Touch touch;
  Features features;
};

// The display controller's own commands, which differ from board to board: its set-up before the RGB panel starts,
// and its sleep for a doze.
void start_panel_controller();
void sleep_panel_controller();

}  // namespace board

#if defined(BUDDY_BOARD_S3_4848S040)
#include "boards/s3_4848s040.h"
#elif defined(BUDDY_BOARD_S3_LCD_4B)
#include "boards/s3_lcd_4b.h"
#else
#error "No board chosen: CMakeLists.txt passes BUDDY_BOARD_<ID> from the BUDDY_BOARD that platformio.ini names"
#endif
