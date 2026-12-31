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
  Antenna antenna = Antenna::none;  // what an antenna does, if the character has one
  Orbit orbit = Orbit::none;  // what orbiting stars do (none: circle calmly)
  Runes runes = Runes::none;  // what floating runes do (none: glow softly)
  Sweat sweat = Sweat::none;  // how a hard worker sweats (none: dry)
  float puff = 0;  // how far a sigh has blown a stray curl off the forehead
  uint32_t glitch = 0;  // random seed for the glitch bars; 0 draws none
};

// What a finger at `at`, in pixels on the panel, means to a face: where to look, and whether it is on an eye.
struct Touched {
  Point gaze;
  bool on_eye;
};
Touched touched(const Character &character, Point at, int quarter_turns = 0);

// The weather to draw. The character's weather parts decide how each piece looks; a part that is none is never drawn.
struct Sky {
  bool day = true;
  float sun = .5f;  // 0 at sunrise, 1 at sunset; at night the same for the moon, from sunset to sunrise, unless `phase` is known
  // The real moon, when `phase` is 0 or more: 0 new, .25 first quarter, .5 full, .75 last quarter. `moon` is 0 at moonrise
  // and 1 at moonset, and below 0 while it is down. Without a phase, the moon shows at night on the sun's path, whole.
  float phase = -1, moon = -1;
  bool south = false;  // south of the equator, where the moon is lit from the other side
  float clouds = 0, wind = 0, fog = 0, rain = 0, snow = 0;  // 0 to 1
  bool storm = false;
  float temperature = 0;
  char unit = 'F';
};

// Records the picture on `canvas`, ready to render. `t` is in seconds. Without a sky, no weather is drawn.
void draw(Canvas &canvas, const Character &character, const Pose &pose, double t, int quarter_turns = 0, const Sky *sky = nullptr);

// Adds one line of text at the bottom, after draw(). Long text ends in an ellipsis.
void draw_caption(Canvas &canvas, const Character &character, std::string_view text);

// Draws a smaller face above lines of text from the device itself. Long lines get smaller, so all of it can be read.
void draw_notice(Canvas &canvas, Character character, Pose pose, double t, const std::vector<std::string> &lines, int quarter_turns = 0);
// A smaller face above a card with a title, a QR code of `modules` x `modules` (`dark` holds one byte a module, row by
// row, and must last until the canvas renders) and lines beside it.
void draw_card(Canvas &canvas, Character character, Pose pose, double t, std::string_view title, const std::vector<std::string> &lines,
               int modules, const uint8_t *dark, int quarter_turns = 0);

// Focus time's controls, in upright pixels: the picker of lengths that a long press opens, and the close button that
// shows while focusing. The director tests touches against the same boxes, with some slack for fingers.
struct Box {
  float x, y, w, h;
  bool contains(Point p, float slack = 0) const { return p.x >= x - slack && p.x < x + w + slack && p.y >= y - slack && p.y < y + h + slack; }
};
inline constexpr int kFocusMinutes[4] = {10, 25, 45, 60};
inline constexpr Box kFocusClose = {380, 20, 80, 80};
inline constexpr float kFocusCloseSlack = 20;  // a finger anywhere in the corner counts
Box focus_button(int i);  // for kFocusMinutes[i], 0 to 3
// The muted speaker, in the corner opposite focus time's close button: a tap there unmutes.
inline constexpr Box kMuteButton = {20, 20, 80, 80};
inline constexpr float kMuteButtonSlack = 20;
// A point on the panel, turned upright as the drawing is.
Point upright(Point at, int quarter_turns);
// The picker, in place of the face.
void draw_focus_picker(Canvas &canvas, const Character &character, int quarter_turns = 0);
// The close button, after draw().
void draw_focus_close(Canvas &canvas, const Character &character);
// The muted speaker, after draw().
void draw_muted(Canvas &canvas, const Character &character);

}  // namespace face
