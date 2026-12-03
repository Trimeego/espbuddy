#include "text.h"

#include <algorithm>
#include <iterator>

#include "font_data.h"

namespace face {
namespace {

const Letter &letter(uint32_t code) {
  const auto find = [](uint32_t c) {
    const Letter *at = std::lower_bound(std::begin(kLetters), std::end(kLetters), c,
                                        [](const Letter &l, uint32_t value) { return l.code < value; });
    return at != std::end(kLetters) && at->code == c ? at : nullptr;
  };
  const Letter *found = find(code);
  return found ? *found : *find('?');
}

// Takes the next character off the front. Malformed bytes become "?".
uint32_t next_code(std::string_view &text) {
  const uint8_t first = text[0];
  text.remove_prefix(1);
  const int more = first < 0x80 ? 0 : (first >> 5) == 6 ? 1 : (first >> 4) == 14 ? 2 : (first >> 3) == 30 ? 3 : -1;
  if (more < 0) return '?';
  uint32_t code = more == 0 ? first : first & (0x3F >> more);
  for (int i = 0; i < more; i++) {
    if (text.empty() || (text[0] & 0xC0) != 0x80) return '?';
    code = (code << 6) | (text[0] & 0x3F);
    text.remove_prefix(1);
  }
  return code;
}

}  // namespace

float text_width(std::string_view text, float size) {
  int width = 0;
  while (!text.empty()) width += letter(next_code(text)).width;
  return static_cast<float>(width) * size / 1000;
}

void draw_text(Canvas &c, std::string_view text, float x, float y, float size, Color color) {
  const float k = size / 1000;
  while (!text.empty()) {
    const Letter &l = letter(next_code(text));
    const int16_t *p = kLetterShapes + l.start, *end = p + l.length;
    const auto px = [&](int i) { return x + p[i] * k; };
    const auto py = [&](int i) { return y - p[i] * k; };
    c.begin_path();
    while (p < end) {
      if (p[0] == 2) {
        c.quad_to(px(1), py(2), px(3), py(4));
        p += 5;
      } else {
        if (p[0] == 0) c.move_to(px(1), py(2));
        else c.line_to(px(1), py(2));
        p += 3;
      }
    }
    c.fill(color);
    x += static_cast<float>(l.width) * k;
  }
}

}  // namespace face
