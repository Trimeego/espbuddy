// Decides what is showing. The latest message wins. Times are in seconds and always passed in, so tests can skip ahead.
#pragma once
#include <ArduinoJson.h>

#include <optional>
#include <string>
#include <vector>

#include "animator.h"
#include "characters.h"
#include "recipe.h"

class Director {
 public:
  // Starts with the character called `id`, or the first one if there is none. Keep `characters` as long as the director.
  Director(uint32_t seed, const Characters &characters, std::string_view id);

  // Applies a message to POST /api/express. Returns what stopped it, in which case nothing changed.
  // Smaller problems are added to `warnings`.
  std::optional<Problem> express(JsonObjectConst message, double now, std::vector<Problem> &warnings);

  // Call after saving a character, in case it is the one showing.
  void character_saved(const CharacterEntry &entry);

  // Runs through every character and expression, then goes back to what was showing. Any message stops it.
  void play_demo(double seconds_each, double now);

  // The body of GET /api/state.
  void write_state(JsonObject out, double now) const;

  // The pose to draw now. Call once per frame.
  face::Pose step(double now);
  const face::Character &character() const { return animator_.character(); }
  std::string caption() const { return reel_.empty() ? shown_.caption : ""; }

 private:
  struct Step {
    double after;
    std::optional<face::State> state;
    std::optional<float> intensity;
    bool operator==(const Step &) const = default;
  };
  // Everything that a message with a state replaces.
  struct Expression {
    const face::StateWord *word;
    float intensity;
    double started = 0;
    std::vector<Step> steps;
    std::optional<double> ends;
    const face::StateWord *then;
    std::optional<face::Point> gaze;
    std::optional<double> speaks_until;
    std::string caption, caller;
    bool stay_awake = false;
  };
  struct Now {
    face::State state;
    float intensity;
    bool operator==(const Now &) const = default;
  };

  static Expression start(const face::StateWord *word, double now);
  static bool read_steps(JsonVariantConst value, float intensity, std::vector<Step> &steps, std::vector<Problem> &warnings);
  Now current(double now) const;
  void expire(double now);  // moves on from a face whose time is up
  void show(double now);
  void wear(const face::Character &look);

  face::Animator animator_;
  const Characters &characters_;
  std::string who_;       // the id of the character showing,
  face::Character look_;  // and a copy of it, because it may be deleted
  face::Character worn_;  // look_ with any overrides
  struct Scene {
    face::Character look;
    Now now;
  };
  std::vector<Scene> reel_;  // the demo, while it plays
  double reel_started_ = 0, reel_each_ = 1;
  Expression shown_;
  Now posed_;
  double last_message_ = 0;
};
