#include "face.h"

#include <algorithm>
#include <cmath>

namespace face {
namespace {

constexpr float kPi = 3.14159265f, kTau = 2 * kPi;

float radians(float degrees) { return degrees * (kPi / 180); }

struct EyeSize {
  float w, h, r;
  bool ellipse;
};

EyeSize base_size(Eye eye) {
  switch (eye) {
    case Eye::wide_visor: return {150, 70, 35, false};
    case Eye::soft_circle: return {120, 120, 0, true};
    case Eye::ring: return {124, 124, 0, true};
    case Eye::anime: return {112, 132, 0, true};
    default: return {96, 128, 26, false};
  }
}

struct EyeDims {
  EyeSize base;
  float es, w, h;
};

EyeDims eye_dims(const Character &c, const Pose &p) {
  const EyeSize d = base_size(c.parts.eye);
  const float es = c.layout.eye_scale * (c.layout.mono ? 1.35f : 1);
  return {d, es, d.w * es * p.eye_sx, d.h * es * p.eye_sy};
}

void eye_path(Canvas &c, const EyeSize &d, float w, float h) {
  if (d.ellipse) {
    c.begin_path();
    c.ellipse(0, 0, w / 2, h / 2, 0, kTau);
    return;
  }
  c.round_rect(-w / 2, -h / 2, w, h, d.r * std::min(w / d.w, h / d.h));
}

void heart(Canvas &c, float x, float y, float m, Color color) {
  c.begin_path();
  c.move_to(x, y + m * .32f);
  c.cubic_to(x - m * .62f, y - m * .05f, x - m * .36f, y - m * .58f, x, y - m * .24f);
  c.cubic_to(x + m * .36f, y - m * .58f, x + m * .62f, y - m * .05f, x, y + m * .32f);
  c.fill(color);
}

void star(Canvas &c, float x, float y, float s, Color color) {
  c.begin_path();
  c.move_to(x, y - s);
  c.quad_to(x, y, x + s, y);
  c.quad_to(x, y, x, y + s);
  c.quad_to(x, y, x - s, y);
  c.quad_to(x, y, x, y - s);
  c.fill(color);
}

void dot(Canvas &c, float x, float y, float r, Color color) {
  c.begin_path();
  c.ellipse(x, y, r, r, 0, kTau);
  c.fill(color);
}

void draw_glyph(Canvas &c, Glyph glyph, float w, float h, Color color, float t) {
  const float m = std::min(w, h) * 1.05f;
  if (glyph == Glyph::heart) {
    const float s = 1 + .07f * std::sin(t * 6);
    c.save();
    c.scale(s, s);
    heart(c, 0, m * .05f, m * 1.15f, color);
    c.restore();
  } else if (glyph == Glyph::x) {
    const float q = m * .32f;
    c.begin_path();
    c.move_to(-q, -q);
    c.line_to(q, q);
    c.move_to(q, -q);
    c.line_to(-q, q);
    c.stroke(color, m * .14f);
  }
}

void draw_pupil(Canvas &c, const Character &ch, const Pose &p, float w, float h, float flip) {
  const auto &pal = ch.palette;
  const float b = std::min(w, h), sc = p.pupil_scale;
  if (ch.parts.pupil == Pupil::none) {
    if (ch.parts.highlight) {
      c.set_alpha(.55f);
      dot(c, -w * .2f * flip, -h * .24f, b * .1f, pal.hl);
      c.set_alpha(1);
    }
    return;
  }
  const float r = ch.parts.pupil == Pupil::iris ? b * .36f * sc : ch.parts.pupil == Pupil::slit ? b * .12f : b * .24f * sc;
  const float px = p.gaze_x * flip * std::max(0.0f, (w / 2 - r * 1.1f) * .78f);
  const float py = p.gaze_y * std::max(0.0f, (h / 2 - r * 1.1f) * .72f);
  if (ch.parts.pupil == Pupil::dot) {
    dot(c, px, py, r, pal.pupil);
  } else if (ch.parts.pupil == Pupil::iris) {
    dot(c, px, py, r, pal.iris);
    dot(c, px, py, r * .5f, pal.pupil);
  }
  if (ch.parts.highlight && ch.parts.pupil != Pupil::slit) {
    dot(c, px - r * .38f * flip, py - r * .4f, r * .28f, pal.hl);
    if (ch.parts.eye == Eye::anime) dot(c, px + r * .34f * flip, py + r * .36f, r * .13f, pal.hl);
  }
}

void draw_brow(Canvas &c, Brow brow, float curve, Color color, float k) {
  switch (brow) {
    case Brow::flat_bar:
      c.round_rect(-52 * k, -8 * k, 104 * k, 16 * k, 8 * k);
      c.fill(color);
      break;
    case Brow::pill:
      c.round_rect(-10 * k, -9 * k, 58 * k, 18 * k, 9 * k);
      c.fill(color);
      break;
    case Brow::chevron:
      c.begin_path();
      c.move_to(-54 * k, 8 * k);
      c.line_to(0, (-8 - curve * 12) * k);
      c.line_to(54 * k, 8 * k);
      c.stroke(color, 14 * k, Canvas::Join::kMiter);
      break;
    default: break;
  }
}

void draw_eye(Canvas &c, const Character &ch, const Pose &p, float s, float t) {
  const auto &pal = ch.palette;
  const auto &l = ch.layout;
  const auto [d, es, w, h] = eye_dims(ch, p);
  const float flip = s > 0 ? -1 : 1, shift = ch.parts.pupil == Pupil::none ? 24 : 8;
  const float cx = l.eye_x + s * l.spacing + p.gaze_x * shift, cy = l.eye_y + p.gaze_y * shift * .8f;
  float lid = p.lid_top + (s < 0 ? p.lid_asym : s > 0 ? -p.lid_asym * .6f : 0);
  lid = std::clamp(std::max({lid, p.blink, s <= 0 ? p.wink_l : 0.0f}), 0.0f, 1.0f);
  const float by = p.brow_y + (s < 0 ? -p.brow_asym / 2 : s > 0 ? p.brow_asym / 2 : 0);
  c.save();
  c.translate(cx, cy);
  c.scale(flip, 1);
  if (p.glyph != Glyph::none) {
    draw_glyph(c, p.glyph, w, h, pal.eye, t);
  } else {
    c.save();
    eye_path(c, d, w, h);
    c.clip();
    if (lid < .995f) {
      c.save();
      c.rotate(radians(p.lid_tilt));
      c.begin_path();
      c.rect(-w * 2, -h / 2 + lid * h, w * 4, h * 3);
      // The browser's restore() undoes the rotation but also any clip, so clip after it.
      c.restore();
      c.clip();
      if (p.lid_bot > .002f) {
        const float top = h / 2 - p.lid_bot * h;
        c.begin_path();
        c.rect(-w * 2, -h * 2, w * 4, h * 4);
        if (p.low_arc > .01f) {
          const float ry = h * (1.1f - p.low_arc * .6f), rx = w * (.95f - p.low_arc * .2f), y = top + ry;
          c.move_to(-w * 2, y);
          c.line_to(-rx, y);
          c.ellipse(0, y, rx, ry, kPi, kTau);
          c.line_to(w * 2, y);
          c.line_to(w * 2, h * 2);
          c.line_to(-w * 2, h * 2);
          c.close_path();
        } else {
          c.rect(-w * 2, top, w * 4, h * 2);
        }
        c.clip(Canvas::Rule::kEvenOdd);
      }
      c.begin_path();
      c.rect(-w, -h, 2 * w, 2 * h);
      c.fill(pal.eye);
      draw_pupil(c, ch, p, w, h, flip);
    }
    c.restore();
    if (lid > .9f) {
      c.set_alpha(std::clamp((lid - .9f) / .1f, 0.0f, 1.0f));
      c.begin_path();
      c.move_to(-w * .42f, h * .3f);
      c.quad_to(0, h * .42f, w * .42f, h * .3f);
      c.stroke(pal.eye, 7 * es);
      c.set_alpha(1);
    }
  }
  if (ch.parts.brow != Brow::none) {
    for (const float side : {1.0f, -1.0f}) {
      if (side < 0 && !l.mono) break;  // a single eye has two small brows
      c.save();
      c.scale(side, 1);
      c.translate(l.brow_x - (l.mono ? 34 * es : 0), -h / 2 - l.brow_gap * es + by);
      c.rotate(radians(p.brow_tilt));
      if (l.mono) c.scale(.62f, 1);
      draw_brow(c, ch.parts.brow, p.brow_curve, pal.feature, es * l.brow_scale);
      c.restore();
    }
  }
  c.restore();
}

void mouth_shape(Canvas &c, float w, float ly, float ry, float cx, float up, float o) {
  c.begin_path();
  c.move_to(-w / 2, ly);
  c.quad_to(cx, up * .55f - o * 8, w / 2, ry);
  c.quad_to(cx, up + o * 76, -w / 2, ly);
  c.close_path();
}

void draw_mouth(Canvas &c, const Character &ch, const Pose &p, Color behind) {
  const Mouth type = ch.parts.mouth;
  if (type == Mouth::none) return;
  const auto &l = ch.layout;
  const Color color = ch.palette.feature;
  c.save();
  c.translate(l.mouth_x, l.mouth_y);
  c.scale(l.mouth_scale, l.mouth_scale);
  const float w = 120 * p.mouth_width * (type == Mouth::tiny ? .45f : type == Mouth::cat ? .6f : 1);
  const float cv = p.mouth_curve, sk = p.mouth_skew, op = std::clamp(p.mouth_open, 0.0f, 1.0f);
  const float ly = -sk * 10, ry = sk * 10, cx = sk * w * .15f, up = cv * 42;
  if (type == Mouth::grille) {
    const float hh = 16 + op * 54, ww = w * 1.1f;
    c.rotate(sk * .12f);
    c.translate(0, -cv * 6);
    c.round_rect(-ww / 2, -hh / 2, ww, hh, std::min(10.0f, hh / 2));
    c.fill(color);
    for (int i = 1; i < 6; i++) {
      c.begin_path();
      c.rect(-ww / 2 + static_cast<float>(i) * ww / 6 - 2.5f, -hh / 2 + 4, 5, hh - 8);
      c.fill(behind);
    }
  } else if (type == Mouth::cat) {
    const float a = w / 2;
    c.begin_path();
    c.move_to(-a, ly - cv * 6);
    c.quad_to(-a / 2, 14 + cv * 12, 0, 0);
    c.quad_to(a / 2, 14 + cv * 12, a, ry - cv * 6);
    c.stroke(color, 8);
    if (op > .12f) {
      c.begin_path();
      c.ellipse(0, 12 + op * 14, a * .35f, op * 22, 0, kTau);
      c.fill(color);
    }
  } else {
    const float lw = type == Mouth::arc ? 12 : type == Mouth::tiny ? 7 : 9;
    if (op < .06f) {
      c.begin_path();
      c.move_to(-w / 2, ly);
      c.quad_to(cx, up, w / 2, ry);
      c.stroke(color, lw);
    } else {
      mouth_shape(c, w, ly, ry, cx, up, op);
      c.fill(color);
      c.stroke(color, lw * .6f);
    }
  }
  c.restore();
}

void draw_cheeks(Canvas &c, const Character &ch, const Pose &p) {
  if (ch.parts.cheeks != Cheeks::blush) return;
  const auto &l = ch.layout;
  const float a = std::clamp(p.blush + l.blush_base, 0.0f, 1.0f);
  if (a < .02f) return;
  const float h = eye_dims(ch, Pose()).h, k = l.cheek_scale;
  for (const float s : {-1.0f, 1.0f}) {
    c.set_alpha(a * .85f);
    c.save();
    c.translate(l.eye_x + s * (l.spacing + (l.mono ? 70 : 16) + l.cheek_x),
                l.eye_y + h / 2 + (l.mono ? 40 : 26) + l.cheek_y);
    c.scale(k * s, k);
    c.begin_path();
    c.ellipse(0, 0, 30, 15, 0, kTau);
    c.fill(ch.palette.blush);
    c.restore();
  }
  c.set_alpha(1);
}

void draw_fx(Canvas &c, const Character &ch, const Pose &p, float t) {
  if (p.fx == Fx::none) return;
  const auto &l = ch.layout;
  const Color color = ch.palette.fx;
  const float h = eye_dims(ch, Pose()).h;
  const float ax = l.eye_x + (l.mono ? 125 : l.spacing + 70), ay = l.eye_y - h / 2 - 70;
  if (p.fx == Fx::sparkle) {
    const Point at[] = {{ax, ay}, {2 * l.eye_x - ax - 6, ay + 36}, {ax + 26, ay + 150}};
    for (int i = 0; i < 3; i++)
      star(c, at[i].x, at[i].y, 8 + 7 * (.5f + .5f * std::sin(t * 4 + static_cast<float>(i) * 2)), color);
  } else if (p.fx == Fx::hearts) {
    for (int i = 0; i < 3; i++) {
      const float n = static_cast<float>(i), q = std::fmod(t * .5f + n / 3, 1.0f);
      c.set_alpha(1 - q);
      heart(c, ax - 14 + n * 16 + std::sin(q * kTau + n) * 10, ay + 50 - q * 90, 24, color);
    }
    c.set_alpha(1);
  } else if (p.fx == Fx::anger) {
    const float s = 1 + .12f * std::sin(t * 8);
    c.save();
    c.translate(ax, ay);
    c.scale(s, s);
    for (int q = 0; q < 4; q++) {
      c.rotate(kPi / 2);
      c.begin_path();
      c.ellipse(14, 14, 10, 10, kPi, kPi * 1.5f);
      c.stroke({0xFF, 0x4D, 0x4D}, 7);
    }
    c.restore();
  }
}

}  // namespace

void draw(Canvas &c, const Character &ch, const Pose &p, float t) {
  const auto &pal = ch.palette;
  const auto &l = ch.layout;
  c.begin(pal.bg);
  c.save();
  c.translate(240, 240);
  c.rotate(radians(l.rotation));
  if (ch.parts.plate == Plate::round) dot(c, 0, 0, 226, pal.plate);
  c.save();
  c.translate(l.face_x + p.head_x, l.face_y + p.head_y);
  c.rotate(radians(p.head_rot));
  c.scale(l.face_scale, l.face_scale);
  if (ch.parts.plate == Plate::visor) {
    const float hw = l.spacing + 125;
    c.round_rect(l.eye_x - hw, l.eye_y - 100, 2 * hw, 200, 100);
    c.fill(pal.plate);
  }
  draw_cheeks(c, ch, p);
  if (l.mono) {
    draw_eye(c, ch, p, 0, t);
  } else {
    draw_eye(c, ch, p, -1, t);
    draw_eye(c, ch, p, 1, t);
  }
  draw_mouth(c, ch, p, ch.parts.plate == Plate::round ? pal.plate : pal.bg);
  draw_fx(c, ch, p, t);
  c.restore();
  c.restore();
  if (uint32_t seed = p.glitch) {
    const auto random = [&] {
      seed ^= seed << 13;
      seed ^= seed >> 17;
      seed ^= seed << 5;
      return static_cast<float>(seed >> 8) / 16777216.0f;
    };
    for (int i = 0; i < 5; i++) {
      c.set_alpha(.18f + random() * .2f);
      c.begin_path();
      c.rect(0, random() * 480, 480, 3 + random() * 9);
      c.fill(pal.eye);
    }
  }
}

}  // namespace face
