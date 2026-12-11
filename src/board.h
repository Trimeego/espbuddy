// What Buddy runs on: the one place in the firmware that knows the board. Each board describes itself in
// boards/<id>.h and keeps what only it does in boards/<id>.cpp. The build picks one: BUDDY_BOARD in platformio.ini.
#pragma once
#include <cstdint>
#include <ctime>
#include <optional>

#include "driver/i2c_master.h"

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

// The board's I2C bus: the touchscreen's, and on some boards the expander's, codecs', clock's and power chip's too.
struct I2c {
  int sda, scl;
};

struct Touch {
  bool turned;  // turned 180 degrees from the display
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
  I2c i2c;
  Touch touch;
  Features features;
};

// The board's I2C bus, started on first use. The driver keeps transactions from different tasks apart.
i2c_master_bus_handle_t i2c_bus();

// What the board needs once at startup, before the display: on the 4B, its expander and the reset of the display and
// touchscreen.
void start();

// The display controller's own commands, which differ from board to board: its set-up before the RGB panel starts,
// and its sleep for a doze.
void start_panel_controller();
void sleep_panel_controller();

// The clock chip's time (UTC), on boards with one, once it has been set and has kept time since. set_clock() sets it,
// from the internet.
std::optional<std::time_t> read_clock();
void set_clock(std::time_t now);

// The power key, on boards with one: a press since the last call.
enum class Press { none, short_press, long_press };
Press read_power_key();
// Turns the board off, on boards that can: the power key turns it on again.
void power_off();

// The speaker, on boards with one: 16-bit mono samples at `rate`. start_speaker() readies it, once; play() sends
// samples, waiting for room, with the amplifier on; quiet() turns the amplifier off between sounds. Volume 0 to 100.
bool start_speaker(int rate);
void play(const int16_t *samples, size_t count);
void quiet();
void set_volume(int percent);
// What the speaker has done since startup, for /api/info: times opened, opens and writes that failed, and the last
// failure's code.
struct SpeakerReport {
  uint32_t opened, open_failures, writes, write_failures;
  int last_error;
};
SpeakerReport speaker_report();

}  // namespace board

#if defined(BUDDY_BOARD_S3_4848S040)
#include "boards/s3_4848s040.h"
#elif defined(BUDDY_BOARD_S3_LCD_4B)
#include "boards/s3_lcd_4b.h"
#else
#error "No board chosen: CMakeLists.txt passes BUDDY_BOARD_<ID> from the BUDDY_BOARD that platformio.ini names"
#endif
