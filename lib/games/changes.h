// What changed in a game between two polls, from one team's side, and how tense it is (plans/game-day-plan.md).
#pragma once
#include <vector>

#include "game.h"

namespace games {

enum class Kind {
  start,        // the game began
  taken_back,   // a score was taken away, as after a review; `ours` says whose
  theirs,       // the other side scored `points`
  ours,         // our side scored `points`
  tied,         // a score levelled it
  lead_change,  // the lead went from one side to the other
  halftime,
  overtime,     // play went past the regulation periods (extra innings in baseball)
  final,        // it ended, with `result`
};

enum class Result { none, won, lost, drew };

struct Change {
  Kind kind;
  int points = 0;     // for a score, or a score taken back
  bool ours = true;   // for taken_back: whose score
  Result result = Result::none;
};

// What happened between `before` and `after` for the side playing at home if `home`, in this order: start, scores
// taken back, their scores, ours, a tie or lead change, halftime, overtime, the final.
// - Nothing happens on first sight (no `before`), so a game found under way or over says nothing.
// - Several scores between two polls are one change, with all their points.
// - At the final, a last change of score is part of the final, not a change of its own: a walk-off, or a shootout's
//   winner, which ESPN's summaries count only in the final score.
// - A game that goes off (postponed, suspended) says nothing.
// - A delay is no start: a game delayed before it began starts when play does, which the caller sees to by passing a
//   delay before play as `pre` (game_show::Watch does). Scores and overtime count through a delay.
std::vector<Change> changes(const Game *before, const Game &after, bool home);

// How tense the game is, 0 to 1, the same for both sides: a close game late is near 1, a blowout near 0. 0 before it
// starts, during a delay and once it's over.
float tension(const Game &game);

}  // namespace games
