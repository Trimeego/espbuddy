// The GT911 touchscreen. Its reset and interrupt pins are not connected, so it is polled.
#pragma once
#include <cstdint>

namespace touch {

// False if no touchscreen answers.
bool init();
bool found();
// True while a finger is down.
bool read(uint16_t &x, uint16_t &y);

}  // namespace touch
