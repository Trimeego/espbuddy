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

// "NYG 21–20 PHI": our side first.
std::string score_line(const games::Game &game, bool home);
// When in the game it is, for a caption: "Q4 1:48", "P3 12:04", "H2 0:52", "OT 3:10", "67'", "Bot 7th".
std::string when(const games::Game &game);

// The steady face while it plays: content with a comfortable lead, focused while level or a little behind,
// disappointed far behind, nervous rising toward scared as a close game runs out, bored at halftime.
happening::Face steady(const games::Game &game, bool home);

// A short reaction over the game's face, as Director::moment takes it.
struct Moment {
  happening::Face face;
  double seconds;
};
// The moments for what changed between two polls: the start, scores (in basketball only from the second half, and
// only those that change who leads or come late in a close game), a score taken back, halftime, overtime and the result.
std::vector<Moment> moments(const std::vector<games::Change> &changes, const games::Game &game, bool home);

// Follows one team's game from poll to poll.
class Watch {
 public:
  Watch(std::string team, bool wakes) : team_(std::move(team)), wakes_(wakes) {}

  struct Update {
    std::string id;                                 // the happening's: "game:" and ESPN's event id; "" if not our game
    std::optional<happening::Happening> happening;  // to show, replacing the one with its id
    std::vector<Moment> moments;
    bool forget = false;  // the game went off (postponed, suspended): forget its happening
  };
  // What to show after this poll. A game first seen under way shows its steady face without moments; one first seen
  // over shows nothing; one whose start is to be decided shows nothing until it is known.
  Update update(const games::Game &game, double now);

 private:
  std::string team_;
  bool wakes_;
  std::optional<games::Game> last_;
  std::optional<double> started_, ended_;
};

// Hands an update to the director.
void play(const Watch::Update &update, Director &director, double now);

}  // namespace game_show
