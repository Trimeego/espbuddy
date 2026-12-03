// A picture that shows whether the panel is wired and timed correctly.
#pragma once
#include <cstdint>

namespace test_screen {

void draw(uint16_t *pixels);
void dot(uint16_t *pixels, int x, int y);
void text(uint16_t *pixels, int x, int y, int scale, const char *s, uint16_t color, uint16_t background);

}  // namespace test_screen
