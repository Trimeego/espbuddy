// Happenings: something in the world, at a time, that Buddy reacts to: a space-station pass, a game (plans/sky-plan.md,
// plans/game-day-plan.md). They know nothing of orbits or scores; their sources build them.
#pragma once
#include <ArduinoJson.h>

#include <optional>
#include <string>
#include <vector>

#include "face.h"

namespace happening {

// A face to show: a state or alias, how strongly, a gesture to play as it begins, and a caption.
// In captions, {until} is the time until the happening starts ("4 min", "30 s"), {left} the time until it ends, and
// {where} the words of the track point showing.
struct Face {
  std::string state = "neutral";
  float intensity = .7f;
  std::optional<face::Gesture> gesture;
  std::string caption;
};

// Where to look while it happens, at a time: gaze from -1 to 1 (negative y is up), and words for {where}.
struct Point {
  double at = 0;
  float x = 0, y = 0;
  std::string words;
};

struct Happening {
  std::string id;      // its source's name for it, such as "sky:iss"; a second one with the same id replaces it
  std::string caller;  // shown as the caller in GET /api/state, such as "Sky"
  int priority = 0;    // when several are due, the highest shows
  double starts = 0;
  std::optional<double> ends;  // none: until its source ends it
  double lead = 0;             // seconds of anticipation before it starts, showing `before`
  double linger = 0;           // seconds `after` shows once it ends
  Face before, during, after;
  std::vector<Point> track;  // during: where to look over time, in time order. Empty: wherever the face looks
  // Recipe overrides lent to the character from the anticipation until `look_tail` seconds after it ends, whatever the
  // face shows, such as team colors; null for none. Lent colors are made to stand out against the character's
  // background, and a character whose recipe says "team_colors": false keeps its own.
  JsonDocument look;
  double look_tail = 0;
  bool wakes = false;        // may wake Buddy from idle or night sleep to show
  bool over_programs = false;  // shows over programs' fresh faces and holds too (never help or error): a short, rare one
  bool catch_up = true;        // if its `after` shows unseen, it waits to show later
  // Where it stands now, for someone whose moments of it waited (focus time, sleep): one moment shown in place of them,
  // and of an `after` missed. {away} in its caption becomes "While you focused" or "While you were away". None: the
  // moments that waited show, the newest few, and then the `after`.
  std::optional<Face> summary;
};

// What a happening is doing at a time.
enum class Phase { waiting, before, during, after, over };
inline Phase phase_of(const Happening &h, double now) {
  if (now < h.starts - h.lead) return Phase::waiting;
  if (now < h.starts) return Phase::before;
  if (!h.ends || now < *h.ends) return Phase::during;
  return now < *h.ends + h.linger ? Phase::after : Phase::over;
}

}  // namespace happening
