#include "arm.h"

#include <algorithm>
#include <cmath>

#include "linkage.gen.h"

namespace arm {

const char *const kJointNames[kJoints] = {"right shoulder", "right elbow", "left shoulder", "left elbow"};
const char *const kJointKeys[kJoints] = {"rs", "re", "ls", "le"};

std::optional<float> crank(Pose p) {
  using namespace linkage;
  const float u = (p.upper - kUpperMin) / kStep, f = (p.fore - kForeMin) / kStep;
  if (!(u >= 0 && f >= 0 && u <= kUpperCount - 1 && f <= kForeCount - 1)) return std::nullopt;
  const int u0 = std::min(static_cast<int>(u), kUpperCount - 2), f0 = std::min(static_cast<int>(f), kForeCount - 2);
  const float du = u - u0, df = f - f0;
  float sum = 0;
  for (int i = 0; i < 2; i++)
    for (int j = 0; j < 2; j++) {
      const float w = (i ? du : 1 - du) * (j ? df : 1 - df);
      if (w < 1e-4f) continue;  // a corner that doesn't count may be out of reach
      const int16_t v = kCrank[u0 + i][f0 + j];
      if (v == NONE) return std::nullopt;
      sum += w * v / 10.0f;
    }
  return sum;
}

bool reachable(Pose p) { return crank(p).has_value(); }
bool reachable(const Arms &a) { return reachable(a.right) && reachable(a.left); }

std::optional<Angles> angles(const Arms &a) {
  const auto r = crank(a.right), l = crank(a.left);
  if (!r || !l) return std::nullopt;
  const float up = linkage::kNeutralUpper;
  return Angles{{a.right.upper - up, *r, a.left.upper - up, *l}};
}

int pulse_us(float angle, const Calibration &c) {
  const float us = c.neutral_us + c.dir * angle * kUsPerDegree;
  return std::clamp(static_cast<int>(std::lround(us)), kMinUs, kMaxUs);
}

std::optional<int> clamped_joint(const Angles &a, const Calibration cal[kJoints]) {
  for (int j = 0; j < kJoints; j++) {
    const float us = cal[j].neutral_us + cal[j].dir * a.a[j] * kUsPerDegree;
    if (us < kMinUs || us > kMaxUs) return j;
  }
  return std::nullopt;
}

float test_angle(int joint) {
  if (joint == kRightShoulder || joint == kLeftShoulder) return 10;
  return *crank({static_cast<float>(linkage::kNeutralUpper), linkage::kNeutralFore + 8.0f});
}

namespace {

Pose mix(Pose a, Pose b, float t) { return {a.upper + (b.upper - a.upper) * t, a.fore + (b.fore - a.fore) * t}; }
Arms mix(const Arms &a, const Arms &b, float t) { return {mix(a.right, b.right, t), mix(a.left, b.left, t)}; }

float span(const Arms &a, const Arms &b) {  // the largest change of any servo, degrees
  const auto x = angles(a), y = angles(b);
  float m = std::max({std::fabs(a.right.upper - b.right.upper), std::fabs(a.left.upper - b.left.upper),
                      std::fabs(a.right.fore - b.right.fore), std::fabs(a.left.fore - b.left.fore)});
  if (x && y)
    for (int j = 0; j < kJoints; j++) m = std::max(m, std::fabs(x->a[j] - y->a[j]));
  return m;
}

}  // namespace

bool straight(const Arms &a, const Arms &b) {
  const int n = std::max(1, static_cast<int>(std::ceil(span(a, b))));
  for (int i = 0; i <= n; i++)
    if (!reachable(mix(a, b, static_cast<float>(i) / n))) return false;
  return true;
}

Move::Move(const Arms &from, const Arms &to, float speed, uint32_t hold_ms) : to_(to), hold_(hold_ms) {
  std::vector<Arms> way{from};
  if (!straight(from, to)) way.push_back(Arms{});  // by the neutral pose
  way.push_back(to);
  for (size_t i = 0; i + 1 < way.size(); i++) {
    // eased in and out, the middle runs at 1.5 times the average: keep that within `speed`
    const float ms = span(way[i], way[i + 1]) * 1.5f / std::max(speed, 1.0f) * 1000.0f;
    legs_.push_back({way[i], way[i + 1], static_cast<uint32_t>(std::lround(ms))});
  }
}

Arms Move::at(uint32_t t) const {
  for (const auto &leg : legs_) {
    if (t < leg.ms) {
      const float x = static_cast<float>(t) / leg.ms;
      return mix(leg.from, leg.to, x * x * (3 - 2 * x));
    }
    t -= leg.ms;
  }
  return to_;
}

std::optional<int> Move::clamps(const Calibration cal[kJoints]) const {
  for (uint32_t t = 0;; t += 20) {
    const auto a = angles(at(std::min(t, length_ms())));
    if (!a) return kRightShoulder;  // can't happen for a planned move; refuse rather than guess
    if (auto j = clamped_joint(*a, cal)) return j;
    if (t >= length_ms()) return std::nullopt;
  }
}

uint32_t Move::length_ms() const {
  uint32_t ms = hold_;
  for (const auto &leg : legs_) ms += leg.ms;
  return ms;
}

namespace {

constexpr Pose kRest{-25, 0};
Arms both(Pose p) { return {p, p}; }

}  // namespace

const std::vector<Named> kPoses = {
    {"rest", both(kRest), "upper arms a little down, forearms level: as assembled"},
    {"ready", both({0, 20}), "arms forward, forearms a little up, ready to lift"},
    {"reach", both({5, 0}), "arms straight out in front"},
    {"lift", both({20, 25}), "both arms up and forward, as if holding a crate"},
    {"raise", both({55, 30}), "both arms high"},
    {"droop", both({-55, -10}), "arms hanging down"},
    {"shrug", both({-10, 30}), "forearms up, upper arms down"},
    {"point", {{5, 5}, kRest}, "the right arm points ahead"},
    {"think", {{30, 30}, kRest}, "the right arm up, as if scratching its head"},
};

const std::vector<Gesture> kGestureSteps = {
    {"wave",
     {{{{50, 0}, kRest}, 150}, {{{50, 30}, kRest}, 100}, {{{50, 0}, kRest}, 100}, {{{50, 30}, kRest}, 100},
      {{{50, 0}, kRest}, 300}},
     "the right arm waves"},
    {"cheer", {{both({55, 30}), 250}, {both({35, 20}), 80}, {both({55, 30}), 250}, {both({35, 20}), 80},
               {both({55, 30}), 600}}, "both arms up, twice"},
    {"flex", {{both({0, 35}), 400}, {both({0, 15}), 150}, {both({0, 35}), 800}}, "forearms up, like a strongman"},
    {"pickup", {{both({0, 20}), 300}, {both({20, 25}), 1200}, {both({0, 20}), 300}}, "the Power Loader picks up a crate"},
    {"no", {{{{5, 0}, {5, 0}}, 100}, {{{5, 20}, {5, -10}}, 80}, {{{5, -10}, {5, 20}}, 80}, {{{5, 20}, {5, -10}}, 80},
            {{{5, 0}, {5, 0}}, 300}}, "forearms cross and uncross"},
};

Needs needs() {
  Needs n;
  for (int j = 0; j < kJoints; j++) n.lo[j] = n.hi[j] = 0;  // neutral
  auto add = [&](const Arms &a) {
    const auto x = angles(a);
    if (!x) return;
    for (int j = 0; j < kJoints; j++) {
      n.lo[j] = std::min(n.lo[j], x->a[j]);
      n.hi[j] = std::max(n.hi[j], x->a[j]);
    }
  };
  for (const auto &p : kPoses) add(p.arms);
  for (const auto &g : kGestures)
    for (const auto &s : g.steps) add(s.arms);
  return n;
}

// Every gesture ends back at rest, so the servos are let go soon after instead of holding a raised arm for a minute.
const std::vector<Gesture> kGestures = [] {
  auto g = kGestureSteps;
  for (auto &x : g) x.steps.push_back({Arms{}, 0});
  return g;
}();

const Named *find_pose(std::string_view name) {
  for (const auto &p : kPoses)
    if (name == p.name) return &p;
  return nullptr;
}

const Gesture *find_gesture(std::string_view name) {
  for (const auto &g : kGestures)
    if (name == g.name) return &g;
  return nullptr;
}

}  // namespace arm
