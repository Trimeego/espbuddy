// Game day on the device (plans/game-day-plan.md). Phase 1: rehearsals only, replaying a recorded game so the whole
// thing can be watched in a few minutes. Phase 2 adds following teams' live games.
#pragma once

namespace game_watch {

// Replays Houston's overtime comeback against Baltimore (test/games/nfl_comeback.json) from one side, a poll every
// kRehearsalStep seconds, starting with ten seconds of anticipation. A second rehearsal replaces the first.
constexpr double kRehearsalStep = 2;
constexpr double kRehearsalLead = 10;
// Returns how long it lasts in seconds, or 0 if it couldn't start.
double rehearse(bool home);

}  // namespace game_watch
