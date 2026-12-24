#include <unity.h>

#include <cmath>
#include <cstdio>

#include "arm.h"

using namespace arm;

void setUp() {}
void tearDown() {}

void neutral_is_zero() {
  auto a = angles(Arms{});
  TEST_ASSERT_TRUE(a.has_value());
  for (float x : a->a) TEST_ASSERT_FLOAT_WITHIN(0.05, 0, x);
}

void out_of_reach_is_refused() {
  TEST_ASSERT_FALSE(reachable(Pose{-75, -90}));  // the rod can't reach
  TEST_ASSERT_FALSE(reachable(Pose{60, 90}));    // past the rod's toggle point
  TEST_ASSERT_FALSE(reachable(Pose{80, 0}));     // off the table
  TEST_ASSERT_FALSE(angles({{-75, -90}, {}}).has_value());
}

void between_the_table_is_smooth() {
  // the crank turns the other way to the forearm, between half a degree and two for each degree near neutral
  float a = *crank({-25, -2.5f}), b = *crank({-25, 2.5f});
  TEST_ASSERT_TRUE(a > 0 && b < 0);
  TEST_ASSERT_TRUE(a - b > 2.5f && a - b < 10);
}

void every_pose_and_gesture_is_reachable_from_rest() {
  for (const auto &p : kPoses) {
    TEST_ASSERT_TRUE_MESSAGE(reachable(p.arms), p.name);
    TEST_ASSERT_TRUE_MESSAGE(straight(Arms{}, p.arms), p.name);
  }
  for (const auto &g : kGestures) {
    Arms at;
    for (const auto &s : g.steps) {
      TEST_ASSERT_TRUE_MESSAGE(reachable(s.arms), g.name);
      TEST_ASSERT_TRUE_MESSAGE(straight(at, s.arms), g.name);  // its own steps go straight
      at = s.arms;
    }
  }
}

void gestures_end_at_rest() {
  for (const auto &g : kGestures) {
    const Arms &last = g.steps.back().arms;
    TEST_ASSERT_EQUAL_FLOAT_MESSAGE(-25, last.right.upper, g.name);
    TEST_ASSERT_EQUAL_FLOAT_MESSAGE(0, last.left.fore, g.name);
  }
}

void names_are_unique() {
  for (const auto &p : kPoses) TEST_ASSERT_NULL_MESSAGE(find_gesture(p.name), p.name);  // typing it would be ambiguous
}

void pulses_follow_calibration_and_stay_in_range() {
  Calibration c{1500, 1};
  TEST_ASSERT_EQUAL(1500, pulse_us(0, c));
  TEST_ASSERT_EQUAL(1700, pulse_us(20, c));
  c.dir = -1;
  TEST_ASSERT_EQUAL(1300, pulse_us(20, c));
  TEST_ASSERT_EQUAL(kMinUs, pulse_us(500, c));
  TEST_ASSERT_EQUAL(kMaxUs, pulse_us(-500, c));
}

void a_move_eases_and_keeps_to_its_speed() {
  Arms to{{20, 25}, {20, 25}};
  Move m(Arms{}, to, 90);
  TEST_ASSERT_FLOAT_WITHIN(0.01, -25, m.at(0).right.upper);
  TEST_ASSERT_FLOAT_WITHIN(0.01, 20, m.at(m.length_ms()).right.upper);
  // no servo faster than 90 degrees a second, sampled every 20 ms like the servos' frames
  auto prev = *angles(m.at(0));
  for (uint32_t t = 20; t <= m.length_ms(); t += 20) {
    auto now = *angles(m.at(t));
    for (int j = 0; j < kJoints; j++) TEST_ASSERT_TRUE(std::fabs(now.a[j] - prev.a[j]) <= 90 * 0.02f + 0.05f);
    prev = now;
  }
}

void a_move_that_would_leave_reach_goes_by_neutral() {
  // forearms high to arms forward: the straight way passes poses beyond the rod's toggle point
  Arms a{{-25, 65}, {-25, 65}}, b{{10, 30}, {10, 30}};
  TEST_ASSERT_TRUE(reachable(a) && reachable(b));
  TEST_ASSERT_FALSE(straight(a, b));
  Move m(a, b, 90);
  for (uint32_t t = 0; t <= m.length_ms(); t += 10) TEST_ASSERT_TRUE(reachable(m.at(t)));
}

void elbow_test_raises_the_forearm() {
  TEST_ASSERT_EQUAL_FLOAT(10, test_angle(kRightShoulder));
  // the crank angle that raises the forearm 8 degrees from neutral: negative, as the crank turns against it
  TEST_ASSERT_TRUE(test_angle(kRightElbow) < -4);
  TEST_ASSERT_FLOAT_WITHIN(0.01, *crank({-25, 8}), test_angle(kLeftElbow));
}

void every_reachable_pose_goes_straight_to_neutral() {
  // Move goes by neutral when the straight way fails: that leg must itself be safe, from anywhere
  int n = 0;
  for (int u = -75; u <= 60; u += 5)
    for (int f = -90; f <= 90; f += 5) {
      const Arms a{{float(u), float(f)}, {float(u), float(f)}};
      if (!reachable(a)) continue;
      n++;
      char msg[32];
      snprintf(msg, sizeof msg, "%d / %d", u, f);
      TEST_ASSERT_TRUE_MESSAGE(straight(a, Arms{}), msg);
    }
  TEST_ASSERT_TRUE(n > 300);
}

void a_move_that_would_clamp_is_found() {
  Calibration ok[kJoints] = {{1500, 1}, {1500, 1}, {1500, -1}, {1500, -1}};
  for (const auto &p : kPoses) TEST_ASSERT_FALSE_MESSAGE(Move(Arms{}, p.arms, 90).clamps(ok).has_value(), p.name);
  // a horn fitted far off: the right shoulder's neutral at 2200 us leaves no room to raise the arm 80 degrees
  Calibration off[kJoints] = {{2200, 1}, {1500, 1}, {1500, -1}, {1500, -1}};
  auto j = Move(Arms{}, find_pose("raise")->arms, 90).clamps(off);
  TEST_ASSERT_TRUE(j.has_value());
  TEST_ASSERT_EQUAL(kRightShoulder, *j);
}

void the_poses_need_less_than_a_servos_travel() {
  const Needs n = needs();
  for (int j = 0; j < kJoints; j++) {
    TEST_ASSERT_TRUE(n.lo[j] <= 0 && n.hi[j] >= 0);
    TEST_ASSERT_TRUE_MESSAGE((n.hi[j] - n.lo[j]) * kUsPerDegree < kMaxUs - kMinUs, kJointNames[j]);
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(neutral_is_zero);
  RUN_TEST(out_of_reach_is_refused);
  RUN_TEST(between_the_table_is_smooth);
  RUN_TEST(every_pose_and_gesture_is_reachable_from_rest);
  RUN_TEST(names_are_unique);
  RUN_TEST(gestures_end_at_rest);
  RUN_TEST(pulses_follow_calibration_and_stay_in_range);
  RUN_TEST(a_move_eases_and_keeps_to_its_speed);
  RUN_TEST(a_move_that_would_leave_reach_goes_by_neutral);
  RUN_TEST(elbow_test_raises_the_forearm);
  RUN_TEST(every_reachable_pose_goes_straight_to_neutral);
  RUN_TEST(a_move_that_would_clamp_is_found);
  RUN_TEST(the_poses_need_less_than_a_servos_travel);
  return UNITY_END();
}
