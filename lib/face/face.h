// A character, the pose it is in, and how to draw it. Ported from web/face.js; names match it.
#pragma once
#include <cstdint>

#include "canvas.h"
#include "parts.h"

namespace face {

// What every part reads each frame. The defaults are the neutral pose.
struct Pose {
  float lid_top = 0, lid_bot = 0, low_arc = 0, lid_tilt = 0, lid_asym = 0;
  float pupil_scale = 1, eye_sx = 1, eye_sy = 1, gaze_x = 0, gaze_y = 0;
  float brow_y = 0, brow_tilt = 0, brow_curve = 0, brow_asym = 0;
  float mouth_open = 0, mouth_curve = 0.15f, mouth_width = 1, mouth_skew = 0;
  float blush = 0, head_x = 0, head_y = 0, head_rot = 0;
  float blink = 0, wink_l = 0;
  Glyph glyph = Glyph::none;
  Fx fx = Fx::none;
  uint32_t glitch = 0;  // random seed for the glitch bars; 0 draws none
};

struct Character {
  struct {
    Eye eye;
    Pupil pupil;
    Brow brow;
    Mouth mouth;
    Cheeks cheeks;
    Plate plate;
    bool highlight;
  } parts;
  struct {
    float face_x, face_y, face_scale, rotation;
    float spacing, eye_x, eye_y, eye_scale;
    bool mono;
    float brow_gap, brow_x, brow_scale;
    float mouth_x, mouth_y, mouth_scale;
    float cheek_x, cheek_y, cheek_scale, blush_base;
  } layout;
  struct {
    Color bg, plate, eye, pupil, iris, hl, feature, blush, fx;
  } palette;
};

// Records the whole picture on `canvas`, ready to render. `t` is in seconds.
void draw(Canvas &canvas, const Character &character, const Pose &pose, float t);

}  // namespace face
