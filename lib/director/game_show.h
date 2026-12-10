// A followed team's game as Buddy shows it (plans/game-day-plan.md, phase 1): the pregame anticipation, a steady face
// that follows the score and the tension, moments for what changes, and the result. It knows nothing of where scores
// come from; a source hands it each poll.
#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "changes.h"
#include "game.h"
#include "happening.h"

class Director;

namespace game_show {

constexpr std::string_view kCaller = "Game day";
constexpr int kPriority = 30;  // under sky events and passes: they are short and rare, and the game resumes after
constexpr double kLead = 600;   // the anticipation starts ten minutes before the start, when polling starts
constexpr double kLinger = 600; // the result stays this long after the final
constexpr double kColorsAfter = 3000;  // and the team's colors this much longer: an hour after the final in all

// The team's colors lent to the character (plans/game-day-plan.md, phase 4): its color for the eyes, brows and mouth,
// its alternate for the iris and effects. ESPN gives 000000 for a color it doesn't have, so black counts as none.
// Null if it has neither.
JsonDocument team_look(const games::Team &team);

// "NYG 21–20 PHI": our side first.
std::string score_line(const games::Game &game, bool home);
// When in the game it is, for a caption: "Q4 1:48", "P3 12:04", "H2 0:52", "OT 3:10", "67'", "Bot 7th".
std::string when(const games::Game &game);

// The steady face while it plays: content with a comfortable lead, focused while level or a little behind,
// disappointed far behind, nervous rising toward scared as a close game runs out, bored at halftime and in a delay.
happening::Face steady(const games::Game &game, bool home);

// A short reaction over the game's face, as Director::moment takes it.
struct Moment {
  happening::Face face;
  double seconds;
};
// The moments for what changed between two polls: the start, scores (in basketball only from the second half, and
// only those that change who leads or come late in a close game), a score taken back, halftime, overtime and the result.
std::vector<Moment> moments(const std::vector<games::Change> &changes, const games::Game &game, bool home);

// What a delay is called in a caption: "Rain delay", "Delayed", from the scoreboard's detail ("Rain Delay, Top 1st").
std::string delay_words(const games::Game &game);

// Whether a game may wake Buddy (durable decision 4): with `games_wake` on, and in buddy mode only for a game that starts
// in Buddy's day, from `wake_minute` to before `bedtime_minute` (minutes after local midnight; the day may wrap past
// midnight). `start_minute` is the game's local start. Without buddy mode, pass no rhythm.
bool may_wake(bool games_wake, std::optional<std::pair<int, int>> rhythm, int start_minute);

// Follows one team's game from poll to poll.
class Watch {
 public:
  // `spoilers`: spoiler-free (durable decision 6): no scores and no score moments until reveal().
  Watch(std::string team, bool wakes, bool spoilers = false) : team_(std::move(team)), wakes_(wakes), spoilers_(spoilers) {}

  struct Update {
    std::string id;                                 // the happening's: "game:" and ESPN's event id; "" if not our game
    std::optional<happening::Happening> happening;  // to show, replacing the one with its id
    std::vector<Moment> moments;
    bool forget = false;  // the game went off (postponed, suspended): forget its happening
  };
  // What to show after this poll. A game first seen under way shows its steady face without moments; one first seen
  // over shows nothing; one whose start is to be decided shows nothing until it is known.
  // A delay before play is the start still to come: the anticipation goes on, and "Here we go!" comes once play does.
  Update update(const games::Game &game, double now);
  // Shows the scores of a spoiler-free game, from now on; a finished game's result plays as it would have at the final.
  Update reveal(double now);
  bool hidden() const { return spoilers_ && !revealed_; }
  const std::optional<games::Game> &last() const { return last_; }  // as last shown: a delay before play as pre

 private:
  std::optional<happening::Happening> show(const games::Game &game, bool home, double now);
  std::string team_;
  bool wakes_, spoilers_, revealed_ = false, played_ = false;
  std::optional<games::Game> last_;
  std::optional<double> started_, ended_;
};

// Holds polls back by the TV's delay (durable decision 5, `games_delay`), so Buddy doesn't cheer before the TV shows it.
class Held {
 public:
  explicit Held(double seconds = 0) : seconds_(seconds) {}
  void set_seconds(double seconds) { seconds_ = seconds; }
  void push(games::Game game, double now) { queue_.push_back({now + seconds_, std::move(game)}); }
  // The polls whose time has come, oldest first.
  std::vector<games::Game> due(double now);
  void clear() { queue_.clear(); }
  bool empty() const { return queue_.empty(); }

 private:
  double seconds_;
  std::vector<std::pair<double, games::Game>> queue_;
};

// Hands an update to the director.
void play(const Watch::Update &update, Director &director, double now);

}  // namespace game_show
