// Repeating motion. Time is a double, reduced to one cycle before any float math, so motion stays smooth
// after weeks of running.
#pragma once
#include <cmath>

namespace face {

constexpr float kPi = 3.14159265f, kTau = 2 * kPi;

// How far through a cycle, from 0 up to 1.
inline float cycle(double t, double hz, double offset = 0) {
  const double at = t * hz + offset;
  return static_cast<float>(at - std::floor(at));
}

// sin(t * speed + offset), with speed in radians per second.
inline float sine(double t, double speed, float offset = 0) {
  return std::sin(cycle(t, speed / 6.283185307179586) * kTau + offset);
}

}  // namespace face
