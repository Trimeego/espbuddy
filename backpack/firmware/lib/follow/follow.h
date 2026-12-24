// Following Buddy (plans/backpack-plan.md, phase 3): which move each of Buddy's feelings gets, and when to make it.
// No device code here, so it is tested on the computer (test/test_follow).
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace follow {

// A move for a feeling: a gesture or a pose by name (arm::kGestures, arm::kPoses), and a speed for it, or 0 for the
// backpack's own.
struct Reaction {
  const char *gesture = nullptr;
  const char *pose = nullptr;
  float speed = 0;
};

// The move for one of Buddy's states (its canonical names, as /api/state gives them), or nothing to do.
std::optional<Reaction> reaction(std::string_view state);

// What the backpack last read from Buddy.
struct Seen {
  std::string state;
  bool asleep = false;
};

// Buddy's GET /api/state, read: nothing if it isn't that.
std::optional<Seen> parse_state(std::string_view json);

constexpr uint32_t kDirectWinsMs = 30000;  // after a pose sent to the backpack itself, Buddy's feelings wait this long
constexpr uint32_t kAwayMs = 10000;        // Buddy unanswered this long: it dozes or is off, and the arms rest

// Decides when the arms act out Buddy's feelings.
class Follower {
 public:
  // Called every poll: what Buddy shows, or nothing if it didn't answer; now; and when a pose was last sent to the
  // backpack directly (0 for never). Returns the move to make now, if any.
  std::optional<Reaction> update(const std::optional<Seen> &seen, uint32_t now_ms, uint32_t direct_ms);
  const std::string &state() const { return last_; }  // Buddy's feeling as last seen, "" before any
  bool away() const { return away_; }

 private:
  std::string last_;
  bool started_ = false, away_ = false, resting_ = false;
  uint32_t last_seen_ms_ = 0;
};

}  // namespace follow
