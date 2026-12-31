#include "face.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cmath>
#include <initializer_list>

#include "random.h"
#include "text.h"
#include "wave.h"

namespace face {
namespace {

constexpr Color kSteam = {0xDF, 0xE5, 0xEC}, kLamp = {0xFF, 0x9A, 0x1F}, kGrease = {0x3B, 0x34, 0x33};
constexpr Color kWater = {0x6C, 0xC4, 0xFF}, kAnger = {0xFF, 0x4D, 0x4D}, kThroat = {0x6B, 0x1F, 0x2A}, kTongue = {0xFF, 0x7F, 0x86};

float radians(float degrees) { return degrees * (kPi / 180); }

struct EyeDims {
  EyeSize base;
  float es, w, h;
};

EyeDims eye_dims(const Character &c, const Params &p) {
  const EyeSize d = kEyes[static_cast<int>(c.parts.eye)];
  const float es = c.layout.eye_scale * (c.layout.mono ? 1.35f : 1);
  return {d, es, d.w * es * p.eye_sx, d.h * es * p.eye_sy};
}

// Joins the points with straight lines.
void polygon(Canvas &c, std::initializer_list<Point> points) {
  c.begin_path();
  for (const Point p : points) c.line_to(p.x, p.y);
  c.close_path();
}

void eye_path(Canvas &c, Eye eye, float w, float h) {
  if (eye == Eye::almond)
    return polygon(c, {{-w / 2, h * .05f}, {-w * .28f, -h / 2}, {w * .38f, -h / 2}, {w / 2, -h * .12f}, {w * .3f, h / 2}, {-w * .36f, h / 2}});
  if (eye == Eye::diamond) return polygon(c, {{0, -h / 2}, {w / 2, 0}, {0, h / 2}, {-w / 2, 0}});
  if (eye == Eye::hexagon) {
    const float x = w / 4, y = h * .4330127f;
    return polygon(c, {{w / 2, 0}, {x, y}, {-x, y}, {-w / 2, 0}, {-x, -y}, {x, -y}});
  }
  const EyeSize &d = kEyes[static_cast<int>(eye)];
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

void drop(Canvas &c, float x, float y, float r, Color color) {
  c.begin_path();
  c.move_to(x, y - r * 1.8f);
  c.quad_to(x + r * 1.1f, y - r * .3f, x + r, y + r * .2f);
  c.ellipse(x, y + r * .2f, r, r, 0, kPi);
  c.quad_to(x - r * 1.1f, y - r * .3f, x, y - r * 1.8f);
  c.fill(color);
}

void dot(Canvas &c, float x, float y, float r, Color color) {
  c.begin_path();
  c.ellipse(x, y, r, r, 0, kTau);
  c.fill(color);
}

void draw_glyph(Canvas &c, Glyph glyph, float w, float h, Color color, double t) {
  const float m = std::min(w, h) * 1.05f;
  if (glyph == Glyph::heart) {
    const float s = 1 + .07f * sine(t, 6);
    c.save();
    c.scale(s, s);
    heart(c, 0, m * .05f, m * 1.15f, color);
    c.restore();
  } else if (glyph == Glyph::spiral) {
    const float turn = cycle(t, 5 / 6.283185307179586) * kTau;
    c.begin_path();
    for (int i = 0; i * .15f <= 5 * kPi; i++) {
      const float a = static_cast<float>(i) * .15f, r = a / (5 * kPi) * m * .5f;
      c.line_to(std::cos(a + turn) * r, std::sin(a + turn) * r);
    }
    c.stroke(color, m * .08f);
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
  } else if (ch.parts.pupil == Pupil::slit) {
    c.begin_path();
    c.ellipse(px, py, b * .08f * sc, h * .36f, 0, kTau);
    c.fill(pal.pupil);
  } else if (ch.parts.pupil == Pupil::ring) {
    c.begin_path();
    c.ellipse(px, py, r * .85f, r * .85f, 0, kTau);
    c.stroke(pal.pupil, r * .35f);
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
    case Brow::thick_block:
      c.round_rect(-55 * k, -13 * k, 110 * k, 26 * k, 4 * k);
      c.fill(color);
      break;
    case Brow::arched_thin:
      c.begin_path();
      c.move_to(-55 * k, 8 * k);
      c.quad_to(-5 * k, (-16 - curve * 22) * k, 55 * k, 8 * k);
      c.stroke(color, 10 * k);
      break;
    case Brow::tapered_blade:
      c.begin_path();
      c.move_to(56 * k, -12 * k);
      c.quad_to(0, (-10 - curve * 14) * k, -56 * k, -2 * k);
      c.line_to(-56 * k, 3 * k);
      c.quad_to(0, (-2 - curve * 14) * k, 56 * k, 12 * k);
      c.fill(color);
      break;
    case Brow::brush:
      c.begin_path();
      c.move_to(-58 * k, 8 * k);
      c.quad_to(0, (-26 - curve * 18) * k, 58 * k, 2 * k);
      c.quad_to(0, (-4 - curve * 18) * k, -58 * k, 8 * k);
      c.fill(color);
      break;
    case Brow::maro:
      c.begin_path();
      c.ellipse(18 * k, 0, 21 * k, 12 * k, 0, kTau);
      c.fill(color);
      break;
    case Brow::dotted:
      for (const float x : {-38.0f, 0.0f, 38.0f})
        dot(c, x * k, -(1 - (x / 56) * (x / 56)) * curve * 12 * k, 7.5f * k, color);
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
    case Brow::none: break;
  }
}

void draw_eye(Canvas &c, const Character &ch, const Pose &p, float s, double t) {
  const auto &pal = ch.palette;
  const auto &l = ch.layout;
  const auto [d, es, w, h] = eye_dims(ch, p);
  const float flip = s > 0 ? -1 : 1, shift = ch.parts.pupil == Pupil::none ? 24 : 8;
  const float cx = l.eye_x + s * l.spacing + p.gaze_x * shift, cy = l.eye_y + p.gaze_y * shift * .8f;
  float lid = p.lid_top + (s < 0 ? p.lid_asym : s > 0 ? -p.lid_asym * .6f : 0);
  if (d.min_lid > 0) lid = std::max(lid, d.min_lid - (p.eye_sy - 1) * 1.6f);
  lid = std::clamp(std::max({lid, p.blink, s <= 0 ? p.wink_l : 0.0f}), 0.0f, 1.0f);
  const float by = p.brow_y + (s < 0 ? -p.brow_asym / 2 : s > 0 ? p.brow_asym / 2 : 0);
  c.save();
  c.translate(cx, cy);
  c.scale(flip, 1);
  if (p.glyph != Glyph::none) {
    draw_glyph(c, p.glyph, w, h, pal.eye, t);
  } else {
    c.save();
    eye_path(c, ch.parts.eye, w, h);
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
      if (d.ring) {
        c.begin_path();
        c.ellipse(0, 0, std::max(1.0f, w / 2 - 9 * es), std::max(1.0f, h / 2 - 9 * es), 0, kTau);
        c.stroke(pal.eye, 18 * es);
      } else {
        c.fill_rect(-w, -h, 2 * w, 2 * h, pal.eye);
      }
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

Color shade(Color c, float k) {
  const auto part = [k](uint8_t v) { return static_cast<uint8_t>(static_cast<float>(v) * k + .5f); };
  return {part(c.r), part(c.g), part(c.b)};
}

// ---- sky ----

Color ink_on(Color c) { return c.r * 299 + c.g * 587 + c.b * 114 > 140000 ? Color{0, 0, 0} : Color{255, 255, 255}; }

Color mix(Color a, Color b, float k) {
  const auto part = [k](uint8_t x, uint8_t y) { return static_cast<uint8_t>(std::floor(static_cast<float>(x) * (1 - k) + static_cast<float>(y) * k + .5f)); };
  return {part(a.r, b.r), part(a.g, b.g), part(a.b, b.b)};
}

// The moon in its phase, at x, y. Waxing, it is lit on the right north of the equator and on the left south of it.
void draw_moon(Canvas &c, Moon style, float x, float y, float r, const Sky &sky, const Palette &pal) {
  const bool waxing = sky.phase < .5f;
  const float side = waxing != sky.south ? 1 : -1, bulge = 4.0f / 3 * std::cos(kTau * (waxing ? sky.phase : 1 - sky.phase)) * r;
  const auto lit = [&] {  // the bright edge, then back along the line between light and dark
    c.begin_path();
    c.move_to(0, -r);
    c.ellipse(0, 0, r, r, -kPi / 2, kPi / 2);
    c.cubic_to(bulge, r, bulge, -r, 0, -r);
  };
  c.save();
  c.translate(x, y);
  c.scale(side, 1);
  if (style != Moon::crescent) dot(c, 0, 0, r, mix(pal.bg, pal.moon, .25f));  // the dark side, faintly
  lit();
  c.fill(pal.moon);
  if (style != Moon::crescent) {
    lit();
    c.clip();
    for (const auto [dx, dy, k] : {std::array{-.3f, -.25f, .22f}, std::array{.25f, .15f, .16f}, std::array{-.1f, .4f, .12f}})
      dot(c, dx * side * r, dy * r, k * r, shade(pal.moon, .8f));
  }
  c.restore();
}

int cloud_count(const Sky &sky) { return sky.clouds < .15f ? 0 : sky.clouds < .45f ? 1 : sky.clouds < .75f ? 2 : 3; }

int rounded(float x) { return static_cast<int>(std::floor(x + .5f)); }

void draw_cloud(Canvas &c, Cloud type, float x, float y, float w, Color color) {
  if (type == Cloud::puffy) {
    for (const auto [dx, dy, r] : {std::array{-.28f, .02f, .24f}, std::array{0.0f, -.1f, .32f}, std::array{.27f, .03f, .22f}}) dot(c, x + dx * w, y + dy * w, r * w, color);
    c.fill_rect(x - .28f * w, y - .02f * w, .55f * w, .24f * w, color);
  } else if (type == Cloud::pill) {
    c.round_rect(x - .5f * w, y - .06f * w, w, .26f * w, .13f * w);
    c.fill(color);
    c.round_rect(x - .26f * w, y - .26f * w, .56f * w, .24f * w, .12f * w);
    c.fill(color);
  } else {
    const float b = static_cast<float>(rounded(w / 8)), l = static_cast<float>(rounded(x)) - 4 * b, t = static_cast<float>(rounded(y)) - 2 * b;
    for (const auto [r, a, e] : {std::array{0, 2, 5}, std::array{1, 1, 7}, std::array{2, 0, 8}})
      c.fill_rect(l + static_cast<float>(a) * b, t + static_cast<float>(r) * b, static_cast<float>(e - a) * b, b, color);
  }
}

void draw_sky(Canvas &c, const Character &ch, const Sky &sky, double t) {
  const Parts &pt = ch.parts;
  const Layout &l = ch.layout;
  const Palette &pal = ch.palette;
  const float s = l.sky_scale, top = -240 + l.sky_y, u = std::clamp(sky.sun, 0.0f, 1.0f);
  const auto along = [&](float k) {  // a place on the arc the sun and moon follow, 0 where they rise and 1 where they set
    return std::array{static_cast<float>(rounded(-l.sky_span + 2 * l.sky_span * k)), static_cast<float>(rounded(top - l.sky_arc * std::sin(kPi * k)))};
  };
  const auto [ox, oy] = along(u);
  const float orb_r = 30 * s;
  // The real moon goes where it is; without its phase, it takes the sun's path at night.
  const bool real_moon = sky.phase >= 0;
  const float moon_at = real_moon ? sky.moon : sky.day ? -1 : sky.sun;
  const auto [mx, my] = along(std::clamp(moon_at, 0.0f, 1.0f));
  // One kind of rain or snow at a time, and no fog with either or in a strong wind, so a busy sky fits on the canvas.
  const float rain = sky.rain > sky.snow ? sky.rain : 0, snow = rain > 0 ? 0 : sky.snow;
  const float fog = rain > 0 || snow > 0 || sky.wind >= 1.0f / 3 ? 0 : sky.fog;
  const bool wet = rain > 0 || snow > 0;
  const bool clear = sky.clouds < .85f && !wet;  // a thick cover, rain or snow hides the sun and the moon
  const bool sun = clear && sky.day && pt.sun != Sun::none, moon = clear && moon_at >= 0 && moon_at <= 1 && pt.moon != Moon::none;
  const int n = pt.cloud == Cloud::none ? 0 : std::min(wet || fog > 0 ? 2 : 3, cloud_count(sky));  // two clouds, at most, over rain, snow or fog
  const Color cloud_color = sky.storm ? shade(pal.cloud, .62f) : rain > .5f || snow > .5f ? shade(pal.cloud, .82f) : pal.cloud;
  const double speed = 6 + 30 * static_cast<double>(sky.wind), drift = std::floor(t * speed);
  struct Puff {
    float x, y, w;
  } clouds[3];
  const Puff *middle = nullptr;
  for (int i = 0; i < n; i++) {
    const float w = 150 * s * std::array{1.0f, .8f, .64f}[i];
    const double offset = std::array{300, 150, 430}[i];
    clouds[i] = {-240 - w / 2 + static_cast<float>(std::fmod(offset + drift, 480.0 + static_cast<double>(w))), top + std::array{10, -14, 28}[i] * s, w};
    if (!middle || std::fabs(clouds[i].x) < std::fabs(middle->x)) middle = &clouds[i];  // the temperature goes in the cloud nearest the middle
  }

  // The sun or the moon.
  if (sun && pt.sun == Sun::glow) {
    c.set_alpha(.25f);
    dot(c, ox, oy, orb_r * 1.5f, pal.sun);
    c.set_alpha(1);
  }
  if (sun) {
    dot(c, ox, oy, pt.sun == Sun::rays ? orb_r * .78f : orb_r, pal.sun);
    if (pt.sun == Sun::rays) {
      const float spin = static_cast<float>(std::floor(t * 2) / 2 * .3);
      for (int i = 0; i < 8; i++) {
        const float a = spin + static_cast<float>(i) * kTau / 8;
        polygon(c, {{ox + std::cos(a) * orb_r * 1.5f, oy + std::sin(a) * orb_r * 1.5f},
                    {ox + std::cos(a + .14f) * orb_r * 1.02f, oy + std::sin(a + .14f) * orb_r * 1.02f},
                    {ox + std::cos(a - .14f) * orb_r * 1.02f, oy + std::sin(a - .14f) * orb_r * 1.02f}});
        c.fill(pal.sun);
      }
    }
  }
  if (moon) {  // in front of the sun, and by day half faded into the sky
    const float r = orb_r * .9f;
    Palette shown = pal;
    if (sky.day) shown.moon = mix(pal.bg, pal.moon, .5f);
    if (real_moon) {
      draw_moon(c, pt.moon, mx, my, r, sky, shown);
    } else if (pt.moon == Moon::crescent) {
      c.begin_path();
      c.move_to(mx, my - r);
      c.ellipse(mx, my, r, r, -kPi / 2, kPi / 2);
      c.quad_to(mx + r * .7f, my, mx, my - r);
      c.fill(pal.moon);
    } else {
      dot(c, mx, my, r, pal.moon);
      for (const auto [dx, dy, k] : {std::array{-.3f, -.25f, .22f}, std::array{.25f, .15f, .16f}, std::array{-.1f, .4f, .12f}})
        dot(c, mx + dx * r, my + dy * r, k * r, shade(pal.moon, .8f));
    }
  }
  for (int i = 0; i < n; i++) draw_cloud(c, pt.cloud, clouds[i].x, clouds[i].y, clouds[i].w, cloud_color);

  // Lightning, in two quick flashes every four seconds.
  const float flash = cycle(t, .25);
  if (sky.storm && pt.lightning == Lightning::bolt && (flash < .06f || (flash > .09f && flash < .13f))) {
    const float x = middle ? middle->x : 60 * s, y = middle ? middle->y + .16f * middle->w : top + 10 * s, k = 1.2f * s;
    c.begin_path();
    for (const auto [a, b] : {std::array{0, 0}, {-14, 26}, {-2, 26}, {-12, 52}, {16, 18}, {3, 18}, {12, 0}})
      c.line_to(x + static_cast<float>(a) * k, y + static_cast<float>(b) * k);
    c.close_path();
    c.fill(pal.sun);
  }

  // Rain and snow fall under the clouds.
  const auto fall = [&](int k, double hz) -> std::array<float, 2> {
    const float q = cycle(t, hz, k * .37), g = static_cast<float>(std::fmod(k * .618, 1.0));
    if (n) {
      const Puff &p = clouds[k % n];
      return {p.x + (g - .5f) * p.w * .8f, p.y + .2f * p.w + q * 70 * s};
    }
    return {-l.sky_span + g * 2 * l.sky_span, top + q * 70 * s};
  };
  if (rain > 0 && pt.rain != Rain::none)
    for (int k = 0, count = rounded(3 + rain * 4); k < count; k++) {
      const auto [fx, fy] = fall(k, 1.1);
      const float x = static_cast<float>(rounded(fx)), y = static_cast<float>(rounded(fy));
      if (pt.rain == Rain::streaks) {
        const float dx = -(5 + 8 * sky.wind) * s, h = 1.5f * s;
        polygon(c, {{x - h, y}, {x + h, y}, {x + dx + h, y + 14 * s}, {x + dx - h, y + 14 * s}});
        c.fill(pal.weather);
      } else {
        drop(c, x, y, 4 * s, pal.weather);
      }
    }
  if (snow > 0 && pt.snow != Snow::none)
    for (int k = 0, count = rounded(3 + snow * 6); k < count; k++) {
      const auto [fx, fy] = fall(k, .25);
      const float x = static_cast<float>(rounded(fx + static_cast<float>(std::sin(std::floor(t * 8) / 8 * 1.3 + k)) * 8 * s)), y = static_cast<float>(rounded(fy));
      if (pt.snow == Snow::dots) {
        dot(c, x, y, 3.5f * s, pal.weather);
        continue;
      }
      for (int j = 0; j < 3; j++) {
        const float a = static_cast<float>(j) * kPi / 3 + static_cast<float>(k), ux = std::cos(a) * 8 * s, uy = std::sin(a) * 8 * s,
                    vx = -std::sin(a) * 1.1f * s, vy = std::cos(a) * 1.1f * s;
        polygon(c, {{x + ux + vx, y + uy + vy}, {x - ux + vx, y - uy + vy}, {x - ux - vx, y - uy - vy}, {x + ux - vx, y + uy - vy}});
        c.fill(pal.weather);
      }
    }

  // Gusts sweep across.
  if (sky.wind > 0 && pt.wind != Wind::none) {
    const int count = std::min(pt.wind == Wind::streams ? (wet || n >= 2 ? 1 : 2) : 3, 1 + static_cast<int>(std::floor(sky.wind * 2.5f)));
    const float len = 120 * s;
    const double go = std::floor(t * (140 + 80 * static_cast<double>(sky.wind)));
    c.set_alpha(.75f);
    for (int k = 0; k < count; k++) {
      const float x = -240 - len + static_cast<float>(std::fmod(k * 211 + go, 480.0 + static_cast<double>(len))), y = top + std::array{30, -6, 54}[k] * s;
      c.begin_path();
      if (pt.wind == Wind::streams) {
        c.move_to(x, y);
        c.cubic_to(x + len * .3f, y - 10 * s, x + len * .6f, y + 10 * s, x + len * .85f, y);
        c.ellipse(x + len * .85f, y - 9 * s, 9 * s, 9 * s, kPi / 2, kPi / 2 + 1.6f * kPi);
      } else {
        for (int d = 0; d < 3; d++) {
          c.move_to(x + static_cast<float>(d) * 22 * s, y + static_cast<float>(d - 1) * 9 * s);
          c.line_to(x + static_cast<float>(d) * 22 * s + len * .45f, y + static_cast<float>(d - 1) * 9 * s);
        }
      }
      c.stroke(pal.weather, 4 * s);
    }
    c.set_alpha(1);
  }

  // Fog lies along the bottom, under the face.
  if (fog > 0 && pt.fog != Fog::none) {
    const float a = .3f + .45f * fog;
    for (int k = 0; k < 3; k++) {
      const float kf = static_cast<float>(k);
      if (pt.fog == Fog::haze) {
        c.set_alpha(a * (.25f + kf * .15f));
        c.fill_rect(-240, 240 - (84 - kf * 28) * s, 480, (84 - kf * 28) * s, pal.weather);
      } else {
        const float w = std::array{380, 300, 420}[k] * s, x = static_cast<float>(rounded(-w / 2 + static_cast<float>(std::sin(std::floor(t * 4) / 4 * .4 + k * 2)) * 14));
        c.set_alpha(a);
        c.round_rect(x, 240 - (78 - kf * 24) * s, w, 14 * s, 7 * s);
        c.fill(pal.weather);
      }
    }
    c.set_alpha(1);
  }

  // The temperature.
  if (pt.readout == Readout::none) return;
  char text[16];
  std::snprintf(text, sizeof text, "%d°", rounded(sky.temperature));
  Readout place = pt.readout;
  if (place == Readout::in_icon) {
    float hx = 0, hy = 0;
    Color host;
    // A crescent leaves most of its circle empty, so the temperature goes in a cloud or the corner instead.
    const bool round = moon && pt.moon != Moon::crescent && (!real_moon || std::fabs(sky.phase - .5f) < .2f);
    if (sky.clouds < .6f && (sun || round)) hx = sun ? ox : mx, hy = sun ? oy : my, host = sun ? pal.sun : pal.moon;
    else if (middle) hx = middle->x, hy = middle->y + .04f * middle->w, host = cloud_color;
    else place = Readout::corner;
    if (place == Readout::in_icon) {
      const float size = 22 * s;
      return draw_text(c, text, hx - text_width(text, size) / 2, hy + size * .36f, size, ink_on(host));
    }
  }
  if (place == Readout::corner) return draw_text(c, text, 222 - text_width(text, 26), -200, 26, ink_on(pal.bg));
  const float f = sky.unit == 'C' ? sky.temperature * 9 / 5 + 32 : sky.temperature, level = std::clamp(f / 100, 0.0f, 1.0f);
  const Color color = mix({0x4a, 0xa3, 0xff}, {0xff, 0x5a, 0x4a}, level);
  const float x = 212, y = -222, h = 80 * s, m = (h - 8 * s) * level + 4 * s;
  c.set_alpha(.35f);
  c.round_rect(x - 8 * s, y, 16 * s, h, 8 * s);
  c.fill(pal.weather);
  c.set_alpha(1);
  c.fill_rect(x - 4 * s, y + h - m, 8 * s, m, color);
  dot(c, x, y + h + 6 * s, 11 * s, color);
  draw_text(c, text, x - 18 * s - text_width(text, 24), y + h * .5f + 9, 24, ink_on(pal.bg));
}

// ---- the loader plate ----

// A cargo loader's cage around the display: hazard-striped posts, a bar overhead and a work light that blinks once a second.
// It stays put while the head moves.
void draw_cage(Canvas &c, const Palette &pal, double t) {
  const Color dark = shade(pal.bg, .5f);
  for (const float s : {-1.0f, 1.0f}) {
    c.fill_rect(s < 0 ? -240 : 210, -240, 30, 480, pal.fx);
    c.begin_path();
    for (int i = 0; i < 8; i++) {
      const float y = -216 + static_cast<float>(i) * 60;
      c.move_to(s * 210, y);
      c.line_to(s * 240, y - 26);
      c.line_to(s * 240, y);
      c.line_to(s * 210, y + 26);
      c.close_path();
    }
    c.fill(dark);
  }
  c.fill_rect(-240, -240, 480, 22, pal.fx);
  c.fill_rect(-240, -218, 480, 4, dark);
  const bool on = cycle(t, 1) < .5f;
  c.begin_path();
  c.move_to(-188, -214);
  c.cubic_to(-188, -178, -156, -178, -156, -214);
  c.close_path();
  c.fill(on ? kLamp : shade(kLamp, .5f));
}

// As cubic_to from the current point `p`, in `steps` lines: under a pixel off on short curves, for a fraction of the edges.
void coarse_to(Canvas &c, Point p, Point a, Point b, Point q, int steps) {
  for (int i = 1; i <= steps; i++) {
    const float t = static_cast<float>(i) / static_cast<float>(steps), u = 1 - t;
    const float w0 = u * u * u, w1 = 3 * u * u * t, w2 = 3 * u * t * t, w3 = t * t * t;
    c.line_to(w0 * p.x + w1 * a.x + w2 * b.x + w3 * q.x, w0 * p.y + w1 * a.y + w2 * b.y + w3 * q.y);
  }
}

// A head turned a little to the right: the far side is a profile of brow, cheekbone and jaw. Curls all round, and a stray
// one on the forehead that a sigh blows up. It takes about 500 of the canvas's edges, which leaves room for a long caption.
void draw_operator(Canvas &c, const Character &ch, const Pose &p) {
  const auto &l = ch.layout;
  const Palette &pal = ch.palette;
  const float x = l.eye_x, y = l.eye_y, m = l.mouth_y;
  const Color hair = pal.hair, lock = shade(hair, .72f), line = shade(pal.plate, .74f);
  const auto curls = [&](std::initializer_list<Point> at) {  // through the points clockwise, bulging out between them
    Point a = *at.begin();
    c.move_to(x + a.x, y + a.y);
    for (const Point b : at) {
      if (a.x == b.x && a.y == b.y) continue;  // the first
      const float ox = (b.y - a.y) * .7f, oy = (a.x - b.x) * .7f;  // the top of the bulge, from the middle
      for (int i = 1; i <= 5; i++) {
        const float t = static_cast<float>(i) / 5, k = 2 * t * (1 - t);
        c.line_to(x + a.x + (b.x - a.x) * t + ox * k, y + a.y + (b.y - a.y) * t + oy * k);
      }
      a = b;
    }
    c.close_path();
  };
  c.begin_path();
  curls({{-60, 226}, {-106, 226}, {-144, 196}, {-160, 152}, {-168, 104}, {-166, 54}, {-154, 6}, {-116, -40}});
  curls({{66, 150}, {104, 136}, {124, 168}, {124, 208}, {104, 238}, {56, 246}});
  c.fill(hair);
  // The neck, long enough to reach the bottom when the face is drawn smaller.
  c.begin_path();
  c.move_to(x - 70, m - 10);
  c.line_to(x + 52, m + 40);
  c.line_to(x + 66, 420);
  c.line_to(x - 86, 420);
  c.close_path();
  c.fill(line);
  c.begin_path();  // the head, from the top of the forehead down the far side
  Point at = {x - 20, y - 128};
  c.move_to(at.x, at.y);
  for (const auto &[a, b, q] : {std::array<Point, 3>{{{x + 60, y - 132}, {x + 114, y - 104}, {x + 120, y - 50}}},
                                {{{x + 122, y - 30}, {x + 108, y - 16}, {x + 109, y + 4}}},
                                {{{x + 110, y + 22}, {x + 134, y + 34}, {x + 128, y + 60}}},
                                {{{x + 124, y + 84}, {x + 102, m - 36}, {x + 100, m - 4}}},
                                {{{x + 99, m + 24}, {x + 94, m + 46}, {x + 80, m + 64}}},
                                {{{x + 64, m + 82}, {x + 20, m + 82}, {x, m + 70}}},
                                {{{x, m + 70}, {x - 86, m + 16}, {x - 86, m + 16}}},
                                {{{x - 108, m - 6}, {x - 114, y + 70}, {x - 116, y + 20}}},
                                {{{x - 122, y - 70}, {x - 90, y - 126}, {x - 20, y - 128}}}}) {
    coarse_to(c, at, a, b, q, a.x == at.x && a.y == at.y ? 1 : 8);
    at = q;
  }
  c.close_path();
  c.fill(pal.plate);
  // The hollow under the cheekbone, and the dent in the chin.
  c.begin_path();
  c.move_to(x - 96, m - 50);
  c.quad_to(x - 74, m - 34, x - 62, m + 4);
  c.move_to(x + 44, m + 56);
  c.line_to(x + 43, m + 66);
  c.stroke(line, 6);
  c.begin_path();
  curls({{-108, 34}, {-136, 2}, {-146, -42}, {-128, -86}, {-92, -120}, {-46, -138}, {2, -142}, {48, -134}, {90, -112}, {120, -76}, {116, -48}, {94, -84}, {58, -100}, {16, -104}, {-28, -102}, {-66, -92}, {-94, -58}, {-104, -12}, {-108, 34}});
  c.fill(hair);
  c.begin_path();  // coils in the hair
  for (const Point d : {Point{-126, -36}, {-142, 44}, {-138, 122}, {-24, -118}}) {
    c.move_to(x + d.x + 15, y + d.y);
    const auto by = [&](float dx, float dy) { return Point{x + d.x + dx, y + d.y + dy}; };
    coarse_to(c, by(15, 0), by(10, 24), by(-28, 14), by(-6, -14), 7);
  }
  c.stroke(lock, 5);
  // The stray one, down between the brows.
  const float k = p.puff, ex = 20 + 110 * k, ey = -52 - 84 * k;
  c.begin_path();
  c.move_to(x + 10, y - 104);
  coarse_to(c, {x + 10, y - 104}, {x - 14 + 50 * k, y - 76 - 84 * k}, {x + ex - 14 - 16 * k, y + ey + 8 - 6 * k}, {x + ex, y + ey}, 8);
  coarse_to(c, {x + ex, y + ey}, {x + ex + 13, y + ey - 9}, {x + ex + 10, y + ey - 24}, {x + ex - 1, y + ey - 19}, 5);
  c.stroke(mix(hair, lock, std::min(1.0f, k * 2)), 10);
}

void draw_beak(Canvas &c, const Pose &p, Color color) {
  const Color dark = shade(color, .78f);
  const float w = 72 * (.55f + .45f * p.mouth_width), open = std::clamp(p.mouth_open, 0.0f, 1.0f);
  const float l = -p.mouth_curve * 13 - p.mouth_skew * 9, r = -p.mouth_curve * 13 + p.mouth_skew * 9;
  const float lip = 13 + p.mouth_curve * 7, drop = lip + 9 + open * 46, inside = w * .6f;
  const auto jaw = [&c](float x, float y) {
    c.begin_path();
    c.move_to(-x, 4);
    c.cubic_to(-x * .95f, y * .75f, -x * .5f, y, 0, y);
    c.cubic_to(x * .5f, y, x * .95f, y * .75f, x, 4);
    c.close_path();
  };
  c.rotate(p.mouth_skew * .05f);
  jaw(inside + 7, drop + 7);
  c.fill(dark);
  if (open > .04f) {
    c.save();
    jaw(inside - 3, drop - 3);
    c.clip();
    c.fill_rect(-w, -10, 2 * w, 120, kThroat);
    c.begin_path();
    c.ellipse(0, drop + 6, inside * .6f, 10 + open * 16, 0, kTau);
    c.fill(kTongue);
    c.restore();
  }
  c.begin_path();
  c.move_to(-w, l - 4);
  c.cubic_to(-w * .8f, l - 16, -w * .5f, -12, -w * .36f, -26);
  c.cubic_to(-w * .2f, -42, w * .2f, -42, w * .36f, -26);
  c.cubic_to(w * .5f, -12, w * .8f, r - 16, w, r - 4);
  c.cubic_to(w * 1.14f, r + 6, w * 1.04f, r + 20, w * .86f, r + 19);
  c.cubic_to(w * .6f, r * .4f + 17, w * .3f, lip, 0, lip);
  c.cubic_to(-w * .3f, lip, -w * .6f, l * .4f + 17, -w * .86f, l + 19);
  c.cubic_to(-w * 1.04f, l + 20, -w * 1.14f, l + 6, -w, l - 4);
  c.close_path();
  c.fill(color);
  for (const float s : {-1.0f, 1.0f}) {
    c.save();
    c.translate(s * w * .15f, -19);
    c.rotate(s * .35f);
    c.begin_path();
    c.ellipse(0, 0, 3.2f, 5, 0, kTau);
    c.fill(dark);
    c.restore();
  }
}

void draw_mouth(Canvas &c, const Character &ch, const Pose &p, Color behind, double t) {
  const Mouth type = ch.parts.mouth;
  if (type == Mouth::none) return;
  const auto &l = ch.layout;
  const Color color = ch.palette.feature, hl = ch.palette.hl;
  c.save();
  c.translate(l.mouth_x, l.mouth_y);
  c.scale(l.mouth_scale, l.mouth_scale);
  const float w = 120 * p.mouth_width * (type == Mouth::tiny ? .45f : type == Mouth::cat ? .6f : 1);
  const float cv = p.mouth_curve, sk = p.mouth_skew, op = std::clamp(p.mouth_open, 0.0f, 1.0f);
  const float ly = -sk * 10, ry = sk * 10, cx = sk * w * .15f, up = cv * 42;
  // How far a smile bends down at `u`, which runs from 0 to 1 across the mouth.
  const auto bend = [](float u) { return 1 - (2 * u - 1) * (2 * u - 1); };
  switch (type) {
    case Mouth::beak: draw_beak(c, p, ch.palette.beak); break;
    case Mouth::grille: {
      const float hh = 16 + op * 54, ww = w * 1.1f;
      c.rotate(sk * .12f);
      c.translate(0, -cv * 6);
      c.round_rect(-ww / 2, -hh / 2, ww, hh, std::min(10.0f, hh / 2));
      c.fill(color);
      for (int i = 1; i < 6; i++)
        c.fill_rect(-ww / 2 + static_cast<float>(i) * ww / 6 - 2.5f, -hh / 2 + 4, 5, hh - 8, behind);
      break;
    }
    case Mouth::grit: {
      // A set line that bares its teeth when the brows bear down, and talks through them.
      const float clench = std::clamp((p.brow_tilt - 3.5f) / 3, 0.0f, 1.0f);
      const Color lips = mix(color, ch.palette.blush, .45f);
      const float hh = clench * 30 + std::max(0.0f, op - .25f * clench) * 66;
      if (hh < 5) {
        c.begin_path();
        c.move_to(-w / 2, ly);
        c.quad_to(cx, up * .8f, w / 2, ry);
        c.stroke(lips, 12);
        break;
      }
      const float mid = up * .8f;
      const auto band = [&](float a, float b) {  // from `a` to `b` below the middle of the mouth, thinner at the corners
        c.begin_path();
        c.move_to(-w / 2, ly + a * .7f);
        c.quad_to(cx, mid + a * 1.3f, w / 2, ry + a * .7f);
        c.line_to(w / 2, ry + b * .7f);
        c.quad_to(cx, mid + b * 1.3f, -w / 2, ly + b * .7f);
        c.close_path();
      };
      const float top = std::min(hh / 2 - 1.5f, 9 + 5 * clench), low = std::min(hh / 2 - 1.5f, 14 * clench);
      band(-hh / 2, hh / 2);
      c.fill(kThroat);
      band(-hh / 2, -hh / 2 + top);
      c.fill(hl);
      if (low > 1) {
        band(hh / 2 - low, hh / 2);
        c.fill(hl);
      }
      if (clench > .3f)
        for (const bool upper : {true, false}) {
          c.begin_path();
          for (int i = -2; i <= 2; i++) {
            const float u = .5f + static_cast<float>(i) / 6, b = 2 * u * (1 - u), k = .7f + .6f * b;
            const float yy = (1 - u) * (1 - u) * ly + b * mid + u * u * ry, xx = -w / 2 * (1 - u) * (1 - u) + b * cx + w / 2 * u * u;
            const float from = yy + (upper ? -hh / 2 : hh / 2 - low) * k, to = yy + (upper ? -hh / 2 + top : hh / 2) * k;
            c.rect(xx - 1.25f, from, 2.5f, to - from);
          }
          c.fill(shade(hl, .6f));
        }
      band(-hh / 2, hh / 2);
      c.stroke(lips, 9);
      break;
    }
    case Mouth::cat: {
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
      break;
    }
    case Mouth::ring:
      c.save();
      c.translate(sk * 12, -cv * 8);
      c.rotate(sk * .3f);
      c.begin_path();
      c.ellipse(0, 0, w * .13f * (.7f + op * .8f), 8 + op * 30, 0, kTau);
      c.restore();
      c.stroke(color, 9);
      break;
    case Mouth::wave:
      if (op > .08f) {
        mouth_shape(c, w, ly, ry, cx, up, op);
        c.fill(color);
        break;
      }
      c.begin_path();
      for (int i = 0; i <= 24; i++) {
        const float u = static_cast<float>(i) / 24;
        c.line_to(-w / 2 + u * w, std::sin(u * kTau * 2) * 6 + bend(u) * up * .5f + (u - .5f) * sk * 20);
      }
      c.stroke(color, 8);
      break;
    case Mouth::pixel: {
      const float b = std::floor(w / 7 + .5f);
      const int rows = 1 + static_cast<int>(op * 3 + .5f);
      for (int i = 0; i < 7; i++) {
        const float u = (static_cast<float>(i) + .5f) / 7;
        const float y = std::floor((bend(u) * up * .8f + (u - .5f) * sk * 24) / b + .5f) * b;
        for (int j = 0; j < rows; j++)
          c.fill_rect(-w / 2 + static_cast<float>(i) * b + 1, y + static_cast<float>(j) * b - b / 2 + 1, b - 2, b - 2, color);
      }
      break;
    }
    case Mouth::equalizer: {
      const float b = w / 7;
      for (int i = 0; i < 7; i++) {
        const float n = static_cast<float>(i), u = (n + .5f) / 7;
        const float y = bend(u) * up * .6f + (u - .5f) * sk * 24;
        const float hh = 8 + op * 64 * (.35f + .65f * std::fabs(sine(t, 9, n * 1.9f)));
        c.round_rect(-w / 2 + n * b + 2, y - hh / 2, b - 4, hh, 4);
        c.fill(color);
      }
      break;
    }
    default: {
      const float lw = type == Mouth::arc ? 12 : type == Mouth::tiny ? 7 : 9;
      const float o = type == Mouth::open ? std::max(op, .18f) : type == Mouth::teeth ? std::max(op, .3f) : op;
      if (o < .06f) {
        c.begin_path();
        c.move_to(-w / 2, ly);
        c.quad_to(cx, up, w / 2, ry);
        c.stroke(color, lw);
      } else {
        mouth_shape(c, w, ly, ry, cx, up, o);
        c.fill(color);
        c.stroke(color, lw * .6f);
        if (type == Mouth::teeth) {
          c.save();
          c.clip();
          c.fill_rect(-w, std::min({ly, ry, up * .5f}) - 12, w * 2, up * .28f + 16, hl);
          c.restore();
        }
      }
      if (type == Mouth::fang)
        for (const float s : {-1.0f, 1.0f}) {
          const float x = s * w * .2f, y = up * .5f * (1 - (2 * x / w) * (2 * x / w)) + (x / w) * sk * 20;
          polygon(c, {{x - 6, y}, {x + 6, y}, {x, y + 14}});
          c.fill(hl);
        }
    }
  }
  c.restore();
}

void draw_cheeks(Canvas &c, const Character &ch, const Pose &p) {
  const Cheeks type = ch.parts.cheeks;
  if (type == Cheeks::none) return;
  const auto &l = ch.layout;
  const Color color = ch.palette.blush;
  const bool marking = type != Cheeks::blush && type != Cheeks::lines && type != Cheeks::smudge;
  const float a = std::clamp(marking ? .55f + p.blush * .45f + l.blush_base * .2f : p.blush + l.blush_base, 0.0f, 1.0f);
  if (a < .02f && type != Cheeks::smudge) return;
  const float h = eye_dims(ch, Params()).h, k = l.cheek_scale;
  for (const float s : {-1.0f, 1.0f}) {
    c.set_alpha(a * .85f);
    c.save();
    c.translate(l.eye_x + s * (l.spacing + (l.mono ? 70 : 16) + l.cheek_x),
                l.eye_y + h / 2 + (l.mono ? 40 : 26) + l.cheek_y);
    c.scale(k * s, k);
    switch (type) {
      case Cheeks::blush:
        c.begin_path();
        c.ellipse(0, 0, 30, 15, 0, kTau);
        c.fill(color);
        break;
      case Cheeks::smudge:  // blush on both, and grease wiped across the near one
        if (a >= .02f) {
          c.begin_path();
          c.ellipse(0, 0, 30, 15, 0, kTau);
          c.fill(color);
        }
        if (s > 0) break;
        c.set_alpha(.7f);
        c.begin_path();
        c.move_to(-24, 2);
        c.cubic_to(-22, -14, 4, -16, 30, -12);
        c.line_to(12, -5);
        c.line_to(32, 1);
        c.line_to(10, 4);
        c.line_to(22, 12);
        c.cubic_to(2, 14, -22, 16, -24, 2);
        c.fill(kGrease);
        break;
      case Cheeks::lines:
        for (const float x : {-14.0f, 0.0f, 14.0f}) {
          c.begin_path();
          c.move_to(x - 5, 8);
          c.line_to(x + 5, -8);
          c.stroke(color, 5);
        }
        break;
      case Cheeks::dots:
        for (const Point d : {Point{-12, -4}, {4, -8}, {14, 4}, {-2, 8}}) dot(c, d.x, d.y, 3.5f, color);
        break;
      case Cheeks::rings:
        c.begin_path();
        c.ellipse(0, 0, 16, 16, 0, kTau);
        c.stroke(color, 5);
        break;
      case Cheeks::stripes:
        for (const float y : {-7.0f, 7.0f}) {
          c.round_rect(-24, y - 4, 48, 8, 4);
          c.fill(color);
        }
        break;
      case Cheeks::whiskers:
        for (const float d : {-1.0f, 0.0f, 1.0f}) {
          c.begin_path();
          c.move_to(4, d * 9);
          c.line_to(52, d * 16 - 4);
          c.stroke(ch.palette.feature, 4);
        }
        break;
      case Cheeks::none: break;
    }
    c.restore();
  }
  c.set_alpha(1);
}

void centered(Canvas &c, std::string_view text, float x, float y, float size, Color color) {
  draw_text(c, text, x - text_width(text, size) / 2, y, size, color);
}

void draw_feather(Canvas &c, float m, Color color, Color quill) {
  c.begin_path();
  c.move_to(m * .12f, -m * 1.1f);
  c.cubic_to(m * .6f, -m * .95f, m * .72f, -m * .4f, m * .6f, -m * .12f);
  c.line_to(m * .3f, -m * .12f);
  c.line_to(m * .58f, m * .06f);
  c.cubic_to(m * .55f, m * .4f, m * .3f, m * .62f, 0, m * .72f);
  c.cubic_to(-m * .3f, m * .6f, -m * .5f, m * .45f, -m * .52f, m * .24f);
  c.line_to(-m * .24f, m * .2f);
  c.line_to(-m * .56f, m * .02f);
  c.cubic_to(-m * .62f, -m * .5f, -m * .3f, -m * .95f, m * .12f, -m * 1.1f);
  c.fill(color);
  c.begin_path();
  c.move_to(m * .1f, -m * .7f);
  c.quad_to(m * .04f, 0, 0, m * .7f);
  c.stroke(quill, m * .09f);
  c.begin_path();
  c.move_to(0, m * .7f);
  c.line_to(-m * .1f, m * 1.15f);
  c.stroke(color, m * .13f);
}

// Five stars circling above the head: faster in delight, scattered by a fright, spiralling when dizzy, dim when low.
void draw_orbit(Canvas &c, const Character &ch, const Pose &p, double t) {
  const auto &l = ch.layout;
  const float h = eye_dims(ch, Params()).h, cy = std::max(l.eye_y - h / 2 - 100, -190.0f);
  const Orbit m = p.orbit;
  const float speed = m == Orbit::fast ? 2.4f : m == Orbit::spiral ? 1.6f : m == Orbit::dim ? .25f : .6f;
  const float spin = cycle(t, speed / kTau) * kTau;  // in a cycle, so it stays smooth however long the board runs
  c.set_alpha(m == Orbit::dim ? .35f : 1);
  c.begin_path();
  for (int i = 0; i < 5; i++) {
    const float fi = static_cast<float>(i), a = spin + fi * kTau / 5;
    const float k = m == Orbit::scatter ? 1.45f + .1f * sine(t, 9, fi) : m == Orbit::spiral ? .55f + .45f * sine(t, 3, fi * .8f) : 1;
    const float x = l.eye_x + std::cos(a) * 190 * k, y = cy + std::sin(a) * 28 * k, s = (m == Orbit::fast ? 12 : 9) + 4 * std::sin(a);
    for (int j = 0; j < 8; j++) {
      const float r = j % 2 ? s * .32f : s, b = static_cast<float>(j) * kTau / 8;
      if (j) c.line_to(x + std::cos(b) * r, y + std::sin(b) * r);
      else c.move_to(x + r, y);
    }
    c.close_path();
  }
  c.fill(ch.palette.fx);
  c.set_alpha(1);
}

// Four runes floating beside the face: bright in thought, flaring at a surprise, red in anger, faint when low.
void draw_runes(Canvas &c, const Character &ch, const Pose &p, double t) {
  const auto &l = ch.layout;
  const Runes m = p.runes;
  const bool flare = m == Runes::flare;
  const float x = std::min(l.spacing + 120, 195.0f), s = flare ? 21 : 16;
  const Point at[] = {{-x, l.eye_y - 70}, {x, l.eye_y - 70}, {-x, l.mouth_y + 30}, {x, l.mouth_y + 30}};
  c.set_alpha(m == Runes::bright ? .6f + .35f * sine(t, 4) : flare ? 1 : m == Runes::red ? .9f : m == Runes::faint ? .2f : .45f);
  c.begin_path();
  for (int i = 0; i < 4; i++) {
    const float ax = at[i].x, y = at[i].y + 6 * sine(t, 1.3, static_cast<float>(i) * 1.7f) + (m == Runes::faint ? 8 : 0);
    const auto M = [&](float dx, float dy) { c.move_to(ax + dx * s, y + dy * s); };
    const auto N = [&](float dx, float dy) { c.line_to(ax + dx * s, y + dy * s); };
    if (i == 0) {
      M(0, -1), N(0, 1), M(0, -.3f), N(.7f, -.9f);
    } else if (i == 1) {
      M(0, -1), N(.6f, 0), N(0, 1), N(-.6f, 0);
      c.close_path();
    } else if (i == 2) {
      M(0, 1), N(0, -1), M(-.6f, -.4f), N(0, -1), N(.6f, -.4f);
    } else {
      M(0, 1), N(0, -1), M(-.6f, -1), N(0, -.3f), N(.6f, -1);
    }
  }
  c.stroke(m == Runes::red ? Color{0xFF, 0x4A, 0x3D} : ch.palette.fx, flare ? 5 : 4);
  c.set_alpha(1);
}

// A stalk on top of the head with a bulb: the bulb pulses or sparks, or the stalk droops, with the feeling.
void draw_antenna(Canvas &c, const Character &ch, const Pose &p, double t) {
  const auto &l = ch.layout;
  const float h = eye_dims(ch, Params()).h, len = 70;
  const bool droop = p.antenna == Antenna::droop;
  const float bx = l.eye_x, by = l.eye_y - h / 2 - 30, lean = droop ? 1.9f : .12f * sine(t, 1.7);
  const float tx = bx + std::sin(lean) * len, ty = by - std::cos(lean) * len;
  const Color bulb = ch.palette.fx;
  c.begin_path();
  c.move_to(bx, by);
  c.quad_to(bx, by - len * .55f, tx, ty);
  c.stroke(ch.palette.feature, 6);
  if (p.antenna == Antenna::pulse) {
    c.set_alpha(.25f + .25f * sine(t, 5));
    dot(c, tx, ty, 22, bulb);
  }
  if (p.antenna == Antenna::spark) {
    c.begin_path();
    for (int i = 0; i < 6; i++) {
      if (sine(t, 14, static_cast<float>(i) * 2.1f) < 0) continue;
      const float a = static_cast<float>(i) * kTau / 6 + .3f;
      c.move_to(tx + std::cos(a) * 17, ty + std::sin(a) * 17);
      c.line_to(tx + std::cos(a) * 28, ty + std::sin(a) * 28);
    }
    c.stroke(bulb, 4);
  }
  c.set_alpha(droop ? .55f : 1);
  dot(c, tx, ty, 11, bulb);
  c.set_alpha(1);
}

// A nose between the eyes and the mouth, over a mustache.
void draw_nose(Canvas &c, const Character &ch) {
  const Nose type = ch.parts.nose;
  if (type == Nose::none) return;
  const auto &l = ch.layout;
  const float h = eye_dims(ch, Params()).h, x = l.mouth_x, y = (l.eye_y + h / 2 + l.mouth_y - 10) / 2 + l.nose_y, s = l.nose_scale;
  const Color col = ch.palette.nose;
  const auto by = [&](float dx, float dy) { return Point{x + dx * s, y + dy * s}; };
  c.begin_path();
  if (type == Nose::button) {
    c.ellipse(x, y, 13 * s, 10 * s, 0, kTau);
  } else if (type == Nose::bulb) {
    c.ellipse(x, y, 40 * s, 32 * s, 0, kTau);
  } else if (type == Nose::profile) {  // long and straight, turned to the right
    c.move_to(x - 28 * s, y - 80 * s);
    c.line_to(x - 12 * s, y - 80 * s);
    c.line_to(x + 34 * s, y + 6 * s);
    coarse_to(c, by(34, 6), by(40, 18), by(28, 25), by(14, 22), 5);
    coarse_to(c, by(14, 22), by(2, 30), by(-24, 28), by(-22, 8), 6);
    c.close_path();
  } else if (type == Nose::snout) {
    c.ellipse(x, y, 30 * s, 21 * s, 0, kTau);
  } else {
    c.move_to(x - 16 * s, y - 10 * s);
    c.quad_to(x, y - 16 * s, x + 16 * s, y - 10 * s);
    c.quad_to(x + 4 * s, y + 16 * s, x, y + 16 * s);
    c.quad_to(x - 4 * s, y + 16 * s, x - 16 * s, y - 10 * s);
  }
  c.fill(col);
  if (type == Nose::profile) {  // the ridge, the tip and the near nostril
    c.begin_path();
    c.move_to(x - 12 * s, y - 80 * s);
    c.line_to(x + 34 * s, y + 6 * s);
    coarse_to(c, by(34, 6), by(40, 18), by(28, 25), by(14, 22), 5);
    c.move_to(x - 22 * s, y + 8 * s);
    coarse_to(c, by(-22, 8), by(-24, 24), by(-10, 27), by(0, 24), 4);
    c.stroke(shade(col, .68f), 5 * s);
  }
  if (type == Nose::bulb) {
    c.stroke(shade(col, .8f), 3 * s);
    c.set_alpha(.55f);
    c.begin_path();
    c.ellipse(x - 14 * s, y - 12 * s, 9 * s, 6 * s, 0, kTau);
    c.fill(ch.palette.hl);
    c.set_alpha(1);
  }
  if (type == Nose::snout) {
    c.begin_path();
    c.ellipse(x - 10 * s, y, 5 * s, 8 * s, 0, kTau);
    c.ellipse(x + 10 * s, y, 5 * s, 8 * s, 0, kTau);
    c.fill(shade(col, .6f));
  }
}

// Facial hair: beards behind the mouth, mustaches over it, so the mouth peeks out between them.
void draw_beard(Canvas &c, const Character &ch, bool over) {
  const Beard type = ch.parts.beard;
  if (type == Beard::none) return;
  const auto &l = ch.layout;
  const float mx = l.mouth_x, my = l.mouth_y, w = l.mono ? 110 : l.spacing + 40;
  const Color hair = ch.palette.hair;
  if (!over) {
    if (type == Beard::full || type == Beard::wizard) {
      const float d = type == Beard::wizard ? 200 : 100;
      c.begin_path();
      c.move_to(mx - w, my - 60);
      c.cubic_to(mx - w, my + d * .5f, mx - w * .45f, my + d * .95f, mx, my + d);
      c.cubic_to(mx + w * .45f, my + d * .95f, mx + w, my + d * .5f, mx + w, my - 60);
      c.quad_to(mx + w * .55f, my - 10, mx + 30, my - 6);
      c.line_to(mx - 30, my - 6);
      c.quad_to(mx - w * .55f, my - 10, mx - w, my - 60);
      c.close_path();
      c.fill(hair);
      if (type == Beard::wizard) {
        c.begin_path();
        for (const float k : {-1.0f, 0.0f, 1.0f}) {
          c.move_to(mx + k * 26, my + 44);
          c.quad_to(mx + k * 30, my + 110, mx + k * 12, my + 170);
        }
        c.stroke(shade(hair, .78f), 4);
      }
    } else if (type == Beard::goatee) {
      c.begin_path();
      c.move_to(mx - 18, my + 22);
      c.quad_to(mx, my + 16, mx + 18, my + 22);
      c.quad_to(mx + 15, my + 50, mx, my + 68);
      c.quad_to(mx - 15, my + 50, mx - 18, my + 22);
      c.close_path();
      c.fill(hair);
    }
    return;
  }
  if (type == Beard::goatee) return;
  c.begin_path();
  for (const float s : {-1.0f, 1.0f}) {
    c.move_to(mx, my - 22);
    if (type == Beard::wizard) {
      c.cubic_to(mx + s * 28, my - 34, mx + s * 64, my - 20, mx + s * 70, my + 26);
      c.cubic_to(mx + s * 50, my, mx + s * 24, my - 4, mx, my - 12);
    } else {
      c.cubic_to(mx + s * 26, my - 34, mx + s * 56, my - 22, mx + s * 62, my - 2);
      c.cubic_to(mx + s * 44, my - 10, mx + s * 22, my - 6, mx, my - 12);
    }
    c.close_path();
  }
  c.fill(hair);
  c.stroke(shade(hair, .78f), 3);  // an outline, so a mustache shows on its beard
  if (type == Beard::handlebar) {
    c.begin_path();
    for (const float s : {-1.0f, 1.0f}) {
      c.move_to(mx + s * 60, my - 4);
      c.quad_to(mx + s * 80, my - 10, mx + s * 76, my - 28);
      c.quad_to(mx + s * 72, my - 36, mx + s * 64, my - 30);
    }
    c.stroke(hair, 6);
  }
}

// Where a drop would hang from the nose.
Point nose_end(const Character &ch) {
  const auto &l = ch.layout;
  const float h = eye_dims(ch, Params()).h, y = (l.eye_y + h / 2 + l.mouth_y - 10) / 2 + l.nose_y, s = l.nose_scale;
  return ch.parts.nose == Nose::profile ? Point{l.mouth_x + 27 * s, y + 22 * s} : Point{l.mouth_x, y + 16 * s};
}

// Sweat: beads on the brow, a drop that hangs off the nose while thinking hard, or streams of it. In whole pixels, so little
// is redrawn. Hot weather's sweat, and a state's own, make it run.
void draw_sweat(Canvas &c, const Character &ch, const Pose &p, double t) {
  const Sweat type = p.fx == Fx::sweat ? Sweat::run : p.sweat;
  if (type == Sweat::none) return;
  const auto &l = ch.layout;
  const float side = l.mono ? 95 : l.spacing + 48, h = eye_dims(ch, Params()).h;
  const Point tip = nose_end(ch);
  if (type == Sweat::run) {
    for (int i = 0; i < 4; i++) {
      const float n = static_cast<float>(i / 2), s = i % 2 ? 1 : -1, q = cycle(t, .75, i * .29);
      c.set_alpha(std::min({1.0f, q * 8, (1 - q) * 5}));
      drop(c, l.eye_x + s * side, l.eye_y - h / 2 - 32 + static_cast<float>(rounded(q * (170 + n * 22))), 10 - n, kWater);
    }
    c.set_alpha(1);
  } else {
    const float slide = static_cast<float>(rounded(cycle(t, .2) * 8));
    drop(c, l.eye_x - side + 14, l.eye_y - h / 2 - 24 + slide, 10, kWater);
    drop(c, l.eye_x - side + 6, l.eye_y + h / 2 + 26, 8, kWater);
    drop(c, l.eye_x + side - 14, l.eye_y - h / 2 - 32, 9, kWater);
  }
  if (type == Sweat::beads) return;
  // It swells, hangs on far too long, then falls.
  const float q = cycle(t, type == Sweat::run ? .9 : .25), fall = q < .85f ? 0 : (q - .85f) / .15f;
  c.set_alpha(1 - fall * .7f);
  const float r = static_cast<float>(rounded(std::min(1.0f, .3f + q * 2) * 24)) / 2;
  drop(c, tip.x, tip.y + r + static_cast<float>(rounded(fall * fall * 130)), r, kWater);
  c.set_alpha(1);
}

void draw_fx(Canvas &c, const Character &ch, const Pose &p, double t) {
  const auto &l = ch.layout;
  const Color color = ch.palette.fx;
  const float h = eye_dims(ch, Params()).h;
  const float ax = l.eye_x + (l.mono ? 125 : l.spacing + 70), ay = l.eye_y - h / 2 - 70;
  switch (p.fx) {
    case Fx::none: break;
    case Fx::feathers:
      for (int i = 0; i < 7; i++) {
        const float n = static_cast<float>(i), third = static_cast<float>(i % 3), s = i % 2 ? 1 : -1;
        const float q = cycle(t, .3 + i % 3 * .05, i * .381), out = std::min(1.0f, q * 5);
        c.save();
        c.set_alpha(std::min({1.0f, q * 12, (1 - q) * 3}));
        c.translate(l.eye_x + s * (l.mono ? 150 : l.spacing + 50 + out * (24 + third * 14)) + std::sin(q * 9 + n) * 12,
                    l.eye_y - 95 - third * 22 - out * 18 + q * q * 250 + q * 60);
        c.rotate(s * .7f + std::sin(q * 9 + n + .8f) * .75f);
        draw_feather(c, 17 + third * 4, color, shade(ch.palette.bg, .8f));
        c.restore();
      }
      break;
    case Fx::steam:
      for (int i = 0; i < 6; i++) {
        const float s = i % 2 ? 1 : -1, q = cycle(t, .8, i / 6.0);
        c.set_alpha(.75f * (1 - q) * std::min(1.0f, q * 6));
        dot(c, l.eye_x + s * ((l.mono ? 70 : l.spacing + 30) + q * 34), l.eye_y - h / 2 - 24 - q * 96, 9 + q * 15, kSteam);
      }
      break;
    case Fx::fireworks: {
      const Color colors[] = {color, ch.palette.blush, ch.palette.eye};
      const float fy = std::max(ay, -135.0f);  // on the display, however high the eyes
      const Point at[] = {{l.eye_x - (l.mono ? 120 : l.spacing + 60), fy + 10}, {l.eye_x + 20, fy - 25}, {ax + 10, fy + 40}};
      for (int i = 0; i < 3; i++) {
        const float q = cycle(t, .6, i / 3.0), r = 14 + 56 * (1 - (1 - q) * (1 - q));
        c.set_alpha(std::min(1.0f, (1 - q) * 2.5f));
        c.begin_path();
        for (int j = 0; j < 8; j++) {
          const float a = static_cast<float>(j) * kTau / 8 + static_cast<float>(i);
          c.move_to(at[i].x + std::cos(a) * r * .55f, at[i].y + std::sin(a) * r * .55f);
          c.line_to(at[i].x + std::cos(a) * r, at[i].y + std::sin(a) * r);
        }
        c.stroke(colors[i], 4);
      }
      break;
    }
    case Fx::sparkle: {
      const Point at[] = {{ax, ay}, {2 * l.eye_x - ax - 6, ay + 36}, {ax + 26, ay + 150}};
      for (int i = 0; i < 3; i++)
        star(c, at[i].x, at[i].y, 8 + 7 * (.5f + .5f * sine(t, 4, static_cast<float>(i) * 2)), color);
      break;
    }
    case Fx::hearts:
      for (int i = 0; i < 3; i++) {
        const float n = static_cast<float>(i), q = cycle(t, .5, i / 3.0);
        c.set_alpha(1 - q);
        heart(c, ax - 14 + n * 16 + std::sin(q * kTau + n) * 10, ay + 50 - q * 90, 24, color);
      }
      break;
    case Fx::tear: {
      const float q = cycle(t, .7);
      c.set_alpha(1 - q * .6f);
      drop(c, l.eye_x + (l.mono ? -40 : -l.spacing + 16), l.eye_y + h / 2 + 10 + q * 90, 9, kWater);
      break;
    }
    case Fx::sweat:
      if (ch.parts.flair != Flair::sweat) drop(c, ax + 6, ay + 40 + cycle(t, .4) * 22, 12, kWater);
      break;
    case Fx::anger: {
      const float s = 1 + .12f * sine(t, 8);
      c.save();
      c.translate(ax, ay);
      c.scale(s, s);
      for (int q = 0; q < 4; q++) {
        c.rotate(kPi / 2);
        c.begin_path();
        c.ellipse(14, 14, 10, 10, kPi, kPi * 1.5f);
        c.stroke(kAnger, 7);
      }
      c.restore();
      break;
    }
    case Fx::exclaim: centered(c, "!", ax, ay + 26, 72, color); break;
    case Fx::question:
      c.save();
      c.translate(ax, ay + sine(t, 3) * 6);
      c.rotate(.15f * sine(t, 2));
      centered(c, "?", 0, 24, 68, color);
      c.restore();
      break;
    case Fx::zzz:
      for (int i = 0; i < 3; i++) {
        const float q = cycle(t, .35, i / 3.0);
        c.set_alpha(1 - q);
        centered(c, "z", ax - 20 + q * 50, ay + 40 - q * 80, 18 + q * 24, color);
      }
      break;
    case Fx::dots:
      for (int i = 0; i < 3; i++) {
        const float n = static_cast<float>(i);
        c.set_alpha(.25f + .75f * (.5f + .5f * sine(t, 5, -n * .9f)));
        dot(c, ax - 30 + n * 22, ay + 20, 7, color);
      }
      break;
  }
  c.set_alpha(1);
}

}  // namespace

Touched touched(const Character &ch, Point at, int quarter_turns) {
  // The steps of draw(), backwards.
  const auto &l = ch.layout;
  float x = at.x - 240, y = at.y - 240;
  for (int i = 0; i < (quarter_turns & 3); i++) std::swap(x, y), y = -y;
  const float angle = radians(l.rotation), s = std::sin(angle), c = std::cos(angle);
  const float fx = (x * c + y * s - l.face_x) / l.face_scale - l.eye_x, fy = (y * c - x * s - l.face_y) / l.face_scale - l.eye_y;
  const auto eye = eye_dims(ch, Params());
  constexpr float kFinger = 12, kFar = 160;  // a little outside still counts, and this far away is a full glance
  const float from_eye = l.mono ? std::fabs(fx) : std::fabs(std::fabs(fx) - l.spacing);
  return {{std::clamp(fx / kFar, -1.0f, 1.0f), std::clamp(fy / kFar, -1.0f, 1.0f)},
          from_eye < eye.w / 2 + kFinger && std::fabs(fy) < eye.h / 2 + kFinger};
}

void draw(Canvas &c, const Character &ch, const Pose &p, double t, int quarter_turns, const Sky *sky) {
  const auto &pal = ch.palette;
  const auto &l = ch.layout;
  c.begin(pal.bg, quarter_turns);
  c.save();
  c.translate(240, 240);
  c.rotate(radians(l.rotation));
  if (ch.parts.plate == Plate::round) dot(c, 0, 0, 226, pal.plate);
  if (sky) {
    c.save();
    c.rotate(-radians(l.rotation));
    draw_sky(c, ch, *sky, t);
    c.restore();
  }
  if (ch.parts.plate == Plate::loader) draw_cage(c, pal, t);
  c.translate(l.face_x + p.head_x, l.face_y + p.head_y);
  c.rotate(radians(p.head_rot));
  c.scale(l.face_scale, l.face_scale);
  if (ch.parts.plate == Plate::visor) {
    const float hw = l.spacing + 125;
    c.round_rect(l.eye_x - hw, l.eye_y - 100, 2 * hw, 200, 100);
    c.fill(pal.plate);
  }
  if (ch.parts.plate == Plate::loader) draw_operator(c, ch, p);
  if (ch.parts.flair == Flair::antenna) draw_antenna(c, ch, p, t);
  if (ch.parts.flair == Flair::runes || ch.parts.flair == Flair::arcane) draw_runes(c, ch, p, t);
  if (ch.parts.flair == Flair::orbit || ch.parts.flair == Flair::arcane) draw_orbit(c, ch, p, t);
  draw_cheeks(c, ch, p);
  if (l.mono) {
    draw_eye(c, ch, p, 0, t);
  } else {
    draw_eye(c, ch, p, -1, t);
    draw_eye(c, ch, p, 1, t);
  }
  draw_beard(c, ch, false);
  draw_mouth(c, ch, p, ch.parts.plate == Plate::round || ch.parts.plate == Plate::loader ? pal.plate : pal.bg, t);
  draw_beard(c, ch, true);
  draw_nose(c, ch);
  if (ch.parts.flair == Flair::sweat) draw_sweat(c, ch, p, t);
  draw_fx(c, ch, p, t);
  c.restore();
  if (p.glitch) {
    Random random(p.glitch);
    for (int i = 0; i < 5; i++) {
      c.set_alpha(.18f + random.next() * .2f);
      const float y = random.next() * 480, h = 3 + random.next() * 9;
      c.fill_rect(0, y, 480, h, pal.eye);
    }
    c.set_alpha(1);
  }
}

void draw_caption(Canvas &c, const Character &ch, std::string_view text) {
  constexpr float kSize = 24, kWidest = 420, kLine = 30;
  if (text.empty()) return;
  const auto drop_last = [](std::string_view &t) {
    while (t.size() > 1 && (t.back() & 0xC0) == 0x80) t.remove_suffix(1);  // the rest of a character
    t.remove_suffix(1);
  };
  // One line if it fits. Otherwise the first line takes whole words while they fit, or as many letters as fit if the
  // first word alone doesn't, and the second line the rest, cut short with an ellipsis if it is still too long.
  std::string_view lines[2] = {text, {}};
  if (text_width(text, kSize) > kWidest) {
    size_t end = 0;
    for (size_t space = text.find(' '); space != std::string_view::npos; space = text.find(' ', space + 1)) {
      if (text_width(text.substr(0, space), kSize) > kWidest) break;
      end = space;
    }
    std::string_view first = text.substr(0, end);
    while (first.empty() || text_width(first, kSize) > kWidest) {
      if (first.empty()) first = text;
      drop_last(first);
    }
    std::string_view rest = text.substr(first.size());
    while (!rest.empty() && rest.front() == ' ') rest.remove_prefix(1);
    lines[0] = first;
    lines[1] = rest;
  }
  const float dots = text_width("\u2026", kSize);
  const bool cut = text_width(lines[1], kSize) > kWidest;
  while (cut && !lines[1].empty() && text_width(lines[1], kSize) + dots > kWidest) drop_last(lines[1]);
  const int count = lines[1].empty() && !cut ? 1 : 2;
  float widths[2] = {text_width(lines[0], kSize), text_width(lines[1], kSize) + (cut ? dots : 0)};
  const float all = std::max(widths[0], count == 2 ? widths[1] : 0.0f);
  const Color bg = ch.palette.bg;
  const bool light = bg.r * 299 + bg.g * 587 + bg.b * 114 > 140000;
  const Color ink = light ? Color{0, 0, 0} : Color{255, 255, 255};
  const float top = 424 - kLine * static_cast<float>(count - 1);
  c.round_rect(240 - all / 2 - 18, top, all + 36, 40 + kLine * static_cast<float>(count - 1), 20);
  c.fill(bg);
  for (int i = 0; i < count; i++) {
    const float x = 240 - widths[i] / 2, y = top + 28 + kLine * static_cast<float>(i);
    draw_text(c, lines[i], x, y, kSize, ink);
    if (i == 1 && cut) draw_text(c, "\u2026", x + widths[1] - dots, y, kSize, ink);
  }
}

void draw_notice(Canvas &c, Character ch, Pose pose, double t, const std::vector<std::string> &lines, int quarter_turns) {
  constexpr float kSize = 28, kLine = 38, kWidest = 420;
  ch.layout.face_scale *= .7f;
  ch.layout.face_y -= 80;
  // Spiral eyes, feathers and fireworks take the room that the text needs.
  pose.glyph = Glyph::none;
  if (pose.fx == Fx::feathers || pose.fx == Fx::fireworks) pose.fx = Fx::none;
  draw(c, ch, pose, t, quarter_turns);
  const float height = kLine * static_cast<float>(lines.size()) + 24;
  c.round_rect(12, 468 - height, 456, height, 20);
  c.fill({16, 19, 23});
  float y = 468 - height + 12 + 28;
  for (const std::string &line : lines) {
    const float width = text_width(line, kSize), size = kSize * std::min(1.0f, kWidest / std::max(width, 1.0f));
    draw_text(c, line, 240 - width * size / kSize / 2, y, size, {255, 255, 255});
    y += kLine;
  }
}

void draw_card(Canvas &c, Character ch, Pose pose, double t, std::string_view title, const std::vector<std::string> &lines,
               int modules, const uint8_t *dark, int quarter_turns) {
  constexpr float kTop = 196, kRoom = 204, kLeft = 28, kRight = 456;
  ch.layout.face_scale *= .5f;
  ch.layout.face_y -= 135;
  pose.glyph = Glyph::none;
  if (pose.fx == Fx::feathers || pose.fx == Fx::fireworks) pose.fx = Fx::none;
  draw(c, ch, pose, t, quarter_turns);
  c.round_rect(12, kTop, 456, 468 - kTop, 20);
  c.fill({16, 19, 23});
  const auto fitted = [](std::string_view text, float size, float widest) {
    return size * std::min(1.0f, widest / std::max(text_width(text, size), 1.0f));
  };
  const float title_size = fitted(title, 26, 420);
  draw_text(c, title, 240 - text_width(title, title_size) / 2, kTop + 36, title_size, {255, 255, 255});
  // A white square with the code inside its quiet zone of 4 modules, in whole pixels so every module is the same size.
  const float cell = std::max(1.0f, std::floor(kRoom / static_cast<float>(modules + 8))), side = cell * static_cast<float>(modules + 8);
  const float top = kTop + 52;
  c.round_rect(kLeft, top, side, side, 6);
  c.fill({255, 255, 255});
  if (modules > 0) c.fill_grid(kLeft + 4 * cell, top + 4 * cell, cell, modules, dark, {0, 0, 0});
  // The lines beside it, in the middle of its height.
  constexpr float kSize = 24, kLine = 32;
  const float x = kLeft + side + 16, widest = kRight - x;
  float y = top + side / 2 - kLine * static_cast<float>(lines.size()) / 2 + 22;
  for (const std::string &line : lines) {
    draw_text(c, line, x, y, fitted(line, kSize, widest), {255, 255, 255});
    y += kLine;
  }
}

namespace {

// Black or white, whichever reads on the character's background.
Color ink_on(const Character &ch) {
  const Color bg = ch.palette.bg;
  return bg.r * 299 + bg.g * 587 + bg.b * 114 > 140000 ? Color{0, 0, 0} : Color{255, 255, 255};
}

}  // namespace

Box focus_button(int i) { return {i % 2 ? 250.f : 50.f, i / 2 ? 290.f : 130.f, 180, 140}; }

Point upright(Point at, int quarter_turns) {
  // The steps of Canvas::begin, backwards, as touched() takes them.
  float x = at.x - 240, y = at.y - 240;
  for (int i = 0; i < (quarter_turns & 3); i++) std::swap(x, y), y = -y;
  return {x + 240, y + 240};
}

void draw_focus_close(Canvas &c, const Character &ch) {
  const Color ink = ink_on(ch);
  const Box b = kFocusClose;
  const float cx = b.x + b.w / 2, cy = b.y + b.h / 2, r = b.w / 2 - 6, arm = r * .45f;
  dot(c, cx, cy, r, ch.palette.bg);
  c.begin_path();
  c.ellipse(cx, cy, r, r, 0, kTau);
  c.stroke(ink, 4);
  c.begin_path();
  c.move_to(cx - arm, cy - arm);
  c.line_to(cx + arm, cy + arm);
  c.move_to(cx + arm, cy - arm);
  c.line_to(cx - arm, cy + arm);
  c.stroke(ink, 6);
}

void draw_muted(Canvas &c, const Character &ch) {
  const Color ink = ink_on(ch);
  const Box b = kMuteButton;
  const float cx = b.x + b.w / 2, cy = b.y + b.h / 2, r = b.w / 2 - 6;
  dot(c, cx, cy, r, ch.palette.bg);
  c.begin_path();
  c.ellipse(cx, cy, r, r, 0, kTau);
  c.stroke(ink, 4);
  // A speaker, struck through.
  c.begin_path();
  c.move_to(cx - 16, cy - 7);
  c.line_to(cx - 8, cy - 7);
  c.line_to(cx + 4, cy - 17);
  c.line_to(cx + 4, cy + 17);
  c.line_to(cx - 8, cy + 7);
  c.line_to(cx - 16, cy + 7);
  c.close_path();
  c.fill(ink);
  c.begin_path();
  c.move_to(cx - 20, cy - 20);
  c.line_to(cx + 20, cy + 20);
  c.stroke(ch.palette.bg, 9);
  c.begin_path();
  c.move_to(cx - 20, cy - 20);
  c.line_to(cx + 20, cy + 20);
  c.stroke(ink, 5);
}

void draw_focus_picker(Canvas &c, const Character &ch, int quarter_turns) {
  const Color ink = ink_on(ch);
  c.begin(ch.palette.bg, quarter_turns);
  centered(c, "Focus for…", 215, 92, 40, ink);
  for (int i = 0; i < 4; i++) {
    const Box b = focus_button(i);
    c.begin_path();
    c.round_rect(b.x, b.y, b.w, b.h, 28);
    c.stroke(ink, 5);
    centered(c, std::to_string(kFocusMinutes[i]), b.x + b.w / 2, b.y + 82, 64, ink);
    centered(c, "minutes", b.x + b.w / 2, b.y + 118, 24, ink);
  }
  centered(c, "Tap a length to start", 240, 466, 22, ink);
  draw_focus_close(c, ch);
}

}  // namespace face
