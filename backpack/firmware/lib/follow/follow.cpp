#include "follow.h"

#include <ArduinoJson.h>

namespace follow {

namespace {

struct Entry {
  const char *state;
  Reaction r;
};

// Gestures for moments, poses for moods; slow for tired ones, fast for big ones. Every gesture ends at rest.
constexpr Entry kTable[] = {
    {"neutral", {nullptr, "rest", 0}},
    {"listening", {nullptr, "ready", 0}},
    {"happy", {"cheer", nullptr, 0}},
    {"excited", {"cheer", nullptr, 180}},
    {"love", {"flex", nullptr, 0}},
    {"smug", {"flex", nullptr, 0}},
    {"curious", {nullptr, "point", 0}},
    {"thinking", {nullptr, "think", 0}},
    {"focused", {nullptr, "ready", 0}},
    {"surprised", {nullptr, "raise", 200}},
    {"confused", {nullptr, "shrug", 0}},
    {"skeptical", {nullptr, "think", 0}},
    {"embarrassed", {nullptr, "droop", 0}},
    {"sad", {nullptr, "droop", 40}},
    {"angry", {"no", nullptr, 160}},
    {"scared", {nullptr, "raise", 200}},
    {"bored", {nullptr, "rest", 40}},
    {"sleepy", {nullptr, "droop", 30}},
    {"sleeping", {nullptr, "rest", 30}},
    {"dizzy", {"no", nullptr, 0}},
    {"error", {"no", nullptr, 0}},
};

constexpr Reaction kRest{nullptr, "rest", 40};

}  // namespace

std::optional<Reaction> reaction(std::string_view state) {
  for (const auto &e : kTable)
    if (state == e.state) return e.r;
  return std::nullopt;
}

std::optional<Seen> parse_state(std::string_view json) {
  JsonDocument doc;
  if (deserializeJson(doc, json.data(), json.size()) || !doc["state"].is<const char *>()) return std::nullopt;
  return Seen{doc["state"].as<const char *>(), doc["asleep"] | false};
}

std::optional<Reaction> Follower::update(const std::optional<Seen> &seen, uint32_t now, uint32_t direct) {
  const bool direct_wins = direct != 0 && now - direct < kDirectWinsMs;
  if (!seen) {
    // unanswered: after a while, Buddy is dozing or off, and the arms rest once
    if (started_ && !away_ && now - last_seen_ms_ >= kAwayMs) {
      away_ = true;
      if (!resting_ && !direct_wins) {
        resting_ = true;
        return kRest;
      }
    }
    return std::nullopt;
  }
  last_seen_ms_ = now;
  away_ = false;
  if (!started_) {  // the first look only takes note: nothing moves because the backpack was switched on
    started_ = true;
    last_ = seen->state;
    resting_ = seen->asleep;
    return std::nullopt;
  }
  if (seen->asleep) {
    last_ = seen->state;
    if (resting_ || direct_wins) return std::nullopt;
    resting_ = true;
    return kRest;
  }
  if (seen->state == last_ && !resting_) return std::nullopt;
  if (seen->state == last_ && resting_) {  // awake again with the same feeling: take it up again
    resting_ = false;
    return direct_wins ? std::nullopt : reaction(last_);
  }
  last_ = seen->state;
  resting_ = false;
  if (direct_wins) return std::nullopt;
  return reaction(last_);
}

}  // namespace follow
