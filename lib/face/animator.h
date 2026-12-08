// Brings a character to life: moves smoothly between expressions, and blinks, looks around and speaks.
// Ported from the Lab's frame loop. Time is always passed in, in seconds, so tests can skip ahead.
#pragma once
#include <optional>

#include "motion.h"

namespace face {

class Animator {
 public:
  explicit Animator(uint32_t seed) : random_(seed) {}

  void set_character(const Character &character);
  void set_state(State state, float intensity);
  void set_gaze(std::optional<Point> gaze) { gaze_ = gaze; }  // none: look around freely
  // Where looking around freely centres, instead of straight ahead, such as toward the sun.
  void set_lean(Point lean) { lean_ = lean; }
  void set_speaking(bool speaking) { speaking_ = speaking; }
  void play(Gesture gesture, double t);
  // Weather on top of the state: an effect in place of the state's, and up to two movements added to its own.
  void set_weather(Fx fx, std::optional<Motion> motion, std::optional<Motion> second) { weather_fx_ = fx, weather_motions_[0] = motion, weather_motions_[1] = second; }

  const Character &character() const { return character_; }

  // The pose to draw now. Call once per frame.
  Pose step(double t);

 private:
  void idle(Pose &pose, double t, float dt);
  // Evenly spread around 0, `width` wide.
  float around_zero(float width) { return (random_.next() - .5f) * width; }

  Random random_;
  Character character_;
  State state_ = State::neutral;
  float intensity_ = .7f;
  Pose target_;
  Params now_;
  std::optional<Point> gaze_;
  Point lean_ = {};
  bool speaking_ = false;
  Fx weather_fx_ = Fx::none;
  std::optional<Motion> weather_motions_[2];
  double last_ = 0;

  static constexpr int kMaxGestures = 4;
  struct {
    Gesture gesture;
    double start;
  } gestures_[kMaxGestures];
  int gesture_count_ = 0;

  struct {
    double next_blink = 0, blink_at = -1;
    double next_dart = 0, next_look = 0, look_until = 0, next_syllable = 0;
  } when_;
  Point dart_ = {}, look_ = {}, eyes_ = {};
  float mouth_goal_ = 0, mouth_ = 0;
};

}  // namespace face
