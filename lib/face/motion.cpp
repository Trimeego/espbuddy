#include "motion.h"

#include <algorithm>
#include <cmath>

#include "wave.h"

namespace face {
namespace {

// A weather sway's amplitude and speed: one swing every 4 seconds. web/face.js has the same.
constexpr float kWeatherSway[] = {3, .25f};

// Rises and falls smoothly over the first and last fifth.
float ease_in_out(float p) {
  const auto smooth = [](float x) { return x * x * (3 - 2 * x); };
  return p < .2f ? smooth(p / .2f) : p > .8f ? smooth((1 - p) / .2f) : 1;
}

}  // namespace

Pose pose_for(State state, float intensity, const Character &character) {
  const StateInfo &s = kStates[static_cast<int>(state)];
  Pose pose;
  pose.effort = std::clamp(intensity * character.personality.expressiveness, 0.0f, 1.25f);
  for (int i = 0; i < s.target_count; i++) {
    float &value = pose.*s.targets[i].param;
    value += (s.targets[i].value - value) * pose.effort;
  }
  if (intensity >= s.glyph_from) pose.glyph = s.glyph;
  if (intensity >= s.fx_from) pose.fx = s.fx;
  const int flair = static_cast<int>(character.parts.flair);
  if (kFlairFx[flair] != Fx::none && intensity >= s.flair_from[flair]) pose.fx = kFlairFx[flair];
  if (intensity >= .4f) {
    pose.antenna = s.antenna;
    pose.orbit = s.orbit;
    pose.runes = s.runes;
    pose.sweat = s.sweat;
  }
  return pose;
}

namespace {

void move(Pose &p, Motion motion, float amplitude, float speed, float energy, double t, Random &random) {
  const float a = amplitude * p.effort * energy;
  const double hz = static_cast<double>(speed);
  const auto swing = [&](double k) { return std::sin(cycle(t, hz * k) * kTau); };
  switch (motion) {
    case Motion::bob: p.head_y += swing(1) * a; break;
    case Motion::bounce: p.head_y -= std::fabs(swing(.5)) * a; break;
    case Motion::sway:
      p.head_rot += swing(1) * a * .6f;
      p.head_x += swing(1) * a;
      break;
    case Motion::tremble: p.head_x += (swing(1) + swing(1.7)) * a * .5f; break;
    case Motion::scan:
      p.gaze_x += swing(1) * a / std::max(energy, .01f) * std::min(1.0f, energy + .3f);
      p.head_x += swing(1) * 2;
      break;
    case Motion::spin: p.head_rot += swing(1) * a; break;
    case Motion::glitch:
      if (sine(t, 7.3) + sine(t, 3.1) > 1.3f) {
        p.head_x += (random.next() - .5f) * a * 4;
        p.glitch = random.bits();
      }
      break;
  }
}

}  // namespace

void apply_motion(Pose &p, State state, float energy, double t, Random &random) {
  const StateInfo &s = kStates[static_cast<int>(state)];
  move(p, s.motion, s.amplitude, s.hz, energy, t, random);
}

void apply_motion(Pose &p, Motion motion, float energy, double t, Random &random) {
  for (const StateInfo &s : kStates)
    if (s.motion == motion) return move(p, motion, s.amplitude, s.hz, energy, t, random);
}

void apply_weather_motion(Pose &p, Motion motion, float energy, double t, Random &random) {
  if (motion == Motion::sway) return move(p, motion, kWeatherSway[0], kWeatherSway[1], energy, t, random);
  apply_motion(p, motion, energy, t, random);
}

void apply_gesture(Pose &p, Gesture gesture, float progress, Random &random) {
  const float e = ease_in_out(progress), bell = std::sin(progress * kPi), left = 1 - progress;
  switch (gesture) {
    case Gesture::nod: p.head_y += std::sin(progress * kTau * 2) * 12 * left; break;
    case Gesture::shake: p.head_x += std::sin(progress * kTau * 3) * 16 * left; break;
    case Gesture::bounce: p.head_y -= bell * 26; break;
    case Gesture::wink: p.wink_l = bell; break;
    case Gesture::blink: p.blink = std::max(p.blink, bell); break;
    case Gesture::startle: {
      const float k = progress < .15f ? progress / .15f : 1 - (progress - .15f) / .85f;
      p.eye_sy += .25f * k;
      p.eye_sx += .08f * k;
      p.brow_y -= 22 * k;
      p.pupil_scale -= .3f * k;
      p.head_y -= 10 * k;
      break;
    }
    case Gesture::glance_left: p.gaze_x += (-.9f - p.gaze_x) * e; break;
    case Gesture::glance_right: p.gaze_x += (.9f - p.gaze_x) * e; break;
    case Gesture::eyeroll: {
      const float a = kPi * left;
      p.gaze_x += (std::cos(a) * .85f - p.gaze_x) * e;
      p.gaze_y += (-std::sin(a) * .85f - p.gaze_y) * e;
      p.lid_top += .15f * e;
      break;
    }
    case Gesture::sigh:
      p.lid_top += .3f * bell;
      p.head_y += 8 * bell;
      p.mouth_open += .25f * bell;
      p.brow_tilt -= 6 * bell;
      p.puff = bell;
      break;
    case Gesture::glitch:
      p.head_x += (random.next() - .5f) * 24 * left;
      p.glitch = random.bits();
      break;
  }
}

}  // namespace face
