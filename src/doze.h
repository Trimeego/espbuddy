// A low-power doze: the screen and Wi-Fi off, and the chip asleep between looks at the touchscreen, until a touch.
// The touchscreen's interrupt pin is not connected, so nothing but the running firmware can notice a finger
// (docs/decisions/0005-first-run.md).
#pragma once
#include <cstdint>

namespace doze {

// Call once, from core 0, after the display, the stage and Wi-Fi have started.
void start();
// Dozes as soon as it can. Any task may call it.
void request();
// Wakes, from the touch task.
void wake();
bool dozing();
// When the latest doze started, in microseconds since startup, or 0 while awake.
int64_t since();
// The latest doze, once it is over: how long it lasted, how often the chip slept lightly, for how long in all, and
// how often it woke to keep a battery on.
struct Report {
  double seconds = 0, asleep_seconds = 0;
  uint32_t sleeps = 0;
  uint32_t nudges = 0;  // the moments it worked hard to keep a USB battery on
};
Report last();
// For testing without a finger: the next doze wakes by itself after this many seconds, 0 for never.
void set_alarm(int seconds);

}  // namespace doze
