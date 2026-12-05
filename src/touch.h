// The GT911 touchscreen. Its reset and interrupt pins are not connected, so it is polled.
#pragma once
#include "canvas.h"

namespace touch {

// False if no touchscreen answers.
bool init();
bool found();
// How many fingers are down, up to 2, and where.
int read(face::Point (&fingers)[2]);

}  // namespace touch
