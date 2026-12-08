#include "animator.h"

#include <algorithm>
#include <cmath>

#include "wave.h"

namespace face {

void Animator::set_character(const Character &character) {
  character_ = character;
  target_ = pose_for(state_, intensity_, character_);
}

void Animator::set_state(State state, float intensity) {
  state_ = state;
  intensity_ = intensity;
  target_ = pose_for(state_, intensity_, character_);
}

void Animator::play(Gesture gesture, double t) {
  if (gesture_count_ == kMaxGestures) std::move(gestures_ + 1, gestures_ + kMaxGestures, gestures_), gesture_count_--;
  gestures_[gesture_count_++] = {gesture, t};
}

void Animator::idle(Pose &p, double t, float dt) {
  const Personality &who = character_.personality;
  const float breath = std::sin(cycle(t, .35) * kTau);
  p.head_y += breath * 2.5f;
  p.brow_y += breath * 1.5f;

  if (kStates[static_cast<int>(state_)].blinks && who.blink_rate > 0) {
    if (t > when_.next_blink) {
      when_.blink_at = t;
      const bool twice = random_.next() < .15f;
      when_.next_blink = t + static_cast<double>(twice ? .35f : (3 + random_.next() * 2.5f) / who.blink_rate);
    }
    const float progress = static_cast<float>(t - when_.blink_at) / .13f;
    if (progress >= 0 && progress <= 1) p.blink = std::sin(progress * kPi);
  }

  if (gaze_ || who.restless <= 0) return;
  if (t > when_.next_dart) {
    dart_ = {around_zero(.3f), around_zero(.2f)};
    when_.next_dart = t + static_cast<double>((1.2f + random_.next() * 2.3f) / (.3f + who.restless));
  }
  if (t > when_.next_look) {
    look_ = {around_zero(1.4f), around_zero(.8f)};
    when_.look_until = t + .9;
    when_.next_look = t + static_cast<double>((6 + random_.next() * 6) / (.2f + who.restless));
  }
  const float looking = t < when_.look_until && state_ == State::neutral ? 1 : 0, follow = std::min(1.0f, dt * 18);
  eyes_.x += (dart_.x + look_.x * looking - eyes_.x) * follow;
  eyes_.y += (dart_.y + look_.y * looking - eyes_.y) * follow;
  p.gaze_x += eyes_.x * who.restless;
  p.gaze_y += eyes_.y * who.restless;
}

Pose Animator::step(double t) {
  const float dt = static_cast<float>(std::clamp(t - last_, 0.0, .05));
  last_ = t;
  Params goal = target_;
  if (gaze_) goal.gaze_x = gaze_->x, goal.gaze_y = gaze_->y;
  else goal.gaze_x += lean_.x, goal.gaze_y += lean_.y;
  const float rate = 1 - std::exp(-dt * (3 + character_.personality.snappiness * 16));
  for (const auto &f : kParamsFields) now_.*f.field += (goal.*f.field - now_.*f.field) * rate;

  Pose p = target_;
  static_cast<Params &>(p) = now_;
  apply_motion(p, state_, character_.personality.energy, t, random_);
  for (const auto &m : weather_motions_)
    if (m) apply_weather_motion(p, *m, character_.personality.energy, t, random_);
  if (weather_fx_ != Fx::none) p.fx = weather_fx_;
  idle(p, t, dt);

  int kept = 0;
  for (int i = 0; i < gesture_count_; i++) {
    const auto g = gestures_[i];
    const float progress = static_cast<float>(t - g.start) * 1000 / kGestureMs[static_cast<int>(g.gesture)];
    if (progress >= 1) continue;
    if (progress >= 0) apply_gesture(p, g.gesture, progress, random_);
    gestures_[kept++] = g;
  }
  gesture_count_ = kept;

  if (speaking_) {
    if (t > when_.next_syllable) {
      mouth_goal_ = random_.next() < .18f ? 0 : .15f + random_.next() * .6f;
      when_.next_syllable = t + static_cast<double>(.07f + random_.next() * .08f);
    }
    mouth_ += (mouth_goal_ - mouth_) * std::min(1.0f, dt * 25);
    p.mouth_open += mouth_;
  } else {
    mouth_ = 0;
  }
  p.gaze_x = std::clamp(p.gaze_x, -1.0f, 1.0f);
  p.gaze_y = std::clamp(p.gaze_y, -1.0f, 1.0f);
  p.lid_top = std::clamp(p.lid_top, 0.0f, 1.0f);
  p.mouth_open = std::clamp(p.mouth_open, 0.0f, 1.0f);
  return p;
}

}  // namespace face
