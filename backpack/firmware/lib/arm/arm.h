// The Power Loader backpack's two arms: poses, the elbow linkage, servo calibration and smooth moves.
// No device code here, so it is tested on the computer (test/test_arm). See plans/backpack-plan.md.
#pragma once
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace arm {

// Angles are degrees above pointing straight forward, in the arm's own plane: 0 is level and forward, 90 straight up.
struct Pose {
  float upper = -25, fore = 0;  // the neutral pose the arms were assembled in
};
struct Arms {
  Pose right, left;             // Buddy's own right and left
};

enum Joint { kRightShoulder, kRightElbow, kLeftShoulder, kLeftElbow, kJoints };
extern const char *const kJointNames[kJoints];  // "right shoulder", ...
extern const char *const kJointKeys[kJoints];   // "rs", "re", "ls", "le": short names for the console and storage

// One servo: its pulse with the arm in the neutral pose, and which way is up. Unset until calibrated, and an
// uncalibrated servo is never driven by a pose.
struct Calibration {
  int neutral_us = 0;   // 0: not calibrated
  int8_t dir = 1;       // +1 or -1: the sign of the pulse change that raises the joint
  bool set() const { return neutral_us != 0; }
};

constexpr float kUsPerDegree = 10.0f;      // a 9 g servo: about 1000 us for 100 degrees
constexpr int kMinUs = 550, kMaxUs = 2450;  // never outside these, whatever the calibration says

// The elbow crank's angle from neutral for a pose, or nothing if the pushrod can't take the arm there safely.
std::optional<float> crank(Pose p);
bool reachable(Pose p);
bool reachable(const Arms &a);

// The servos' angles from neutral: the shoulder turns with the upper arm, the elbow servo turns the crank.
struct Angles {
  float a[kJoints];
};
std::optional<Angles> angles(const Arms &a);
int pulse_us(float angle, const Calibration &c);  // clamped to kMinUs..kMaxUs

// The joint a set of angles would push past kMinUs..kMaxUs with this calibration, if any. Clamping one servo and not
// its partner would put the arm in a pose off the table, so such a move is refused instead.
std::optional<int> clamped_joint(const Angles &a, const Calibration cal[kJoints]);

// For calibration's test: the servo angle that raises the joint a little. The crank turns against the forearm, so an
// elbow's "up" is a negative crank angle.
float test_angle(int joint);

// The servo angles the poses and gestures need, lowest and highest, for each joint (including neutral).
struct Needs {
  float lo[kJoints], hi[kJoints];
};
Needs needs();

// Whether every pose on the straight way from a to b is reachable (checked every degree or so).
bool straight(const Arms &a, const Arms &b);

// A move, eased in and out, from one pose to another, no joint faster than `speed` degrees a second. If the straight
// way leaves the reachable poses, it goes by the neutral pose.
class Move {
 public:
  Move() = default;
  Move(const Arms &from, const Arms &to, float speed, uint32_t hold_ms = 0);
  Arms at(uint32_t t_ms) const;   // t from the start of the move
  uint32_t length_ms() const;     // including the hold at the end
  const Arms &target() const { return to_; }
  // The first joint any frame of the move (every 20 ms) would push past kMinUs..kMaxUs, if any.
  std::optional<int> clamps(const Calibration cal[kJoints]) const;

 private:
  struct Leg {
    Arms from, to;
    uint32_t ms;
  };
  std::vector<Leg> legs_;
  Arms to_;
  uint32_t hold_ = 0;
};

struct Named {
  const char *name;
  Arms arms;
  const char *about;
};
extern const std::vector<Named> kPoses;
const Named *find_pose(std::string_view name);

// A gesture: poses in turn, each reached at the move's speed and then held.
struct Step {
  Arms arms;
  uint32_t hold_ms;
};
struct Gesture {
  const char *name;
  std::vector<Step> steps;
  const char *about;
};
extern const std::vector<Gesture> kGestures;
const Gesture *find_gesture(std::string_view name);

}  // namespace arm
