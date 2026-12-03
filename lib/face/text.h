// Text in the Lab's display font, drawn as shapes so it scales and turns like everything else.
#pragma once
#include <string_view>

#include "canvas.h"

namespace face {

// Text is UTF-8. Characters outside Latin-1, other than dashes and curly quotes, show as "?".
float text_width(std::string_view text, float size);

// `x` is the left end and `y` the baseline.
void draw_text(Canvas &canvas, std::string_view text, float x, float y, float size, Color color);

}  // namespace face
