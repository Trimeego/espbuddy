// Draws a character in a pose. Ported from web/face.js; names match it.
#pragma once
#include <string>
#include <string_view>
#include <vector>

#include "canvas.h"
#include "vocabulary.gen.h"

namespace face {

struct Pose : Params {
  float blink = 0, wink_l = 0;
  float effort = 0;  // the intensity after the character's expressiveness
  Glyph glyph = Glyph::none;
  Fx fx = Fx::none;
  uint32_t glitch = 0;  // random seed for the glitch bars; 0 draws none
};

// What a finger at `at`, in pixels on the panel, means to a face: where to look, and whether it is on an eye.
struct Touched {
  Point gaze;
  bool on_eye;
};
Touched touched(const Character &character, Point at, int quarter_turns = 0);

// Records the picture on `canvas`, ready to render. `t` is in seconds.
void draw(Canvas &canvas, const Character &character, const Pose &pose, double t, int quarter_turns = 0);

// Adds one line of text at the bottom, after draw(). Long text ends in an ellipsis.
void draw_caption(Canvas &canvas, const Character &character, std::string_view text);

// Draws a smaller face above lines of text from the device itself. Long lines get smaller, so all of it can be read.
void draw_notice(Canvas &canvas, Character character, Pose pose, double t, const std::vector<std::string> &lines, int quarter_turns = 0);

}  // namespace face
