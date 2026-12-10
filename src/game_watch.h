// Game day on the device (plans/game-day-plan.md): follows the owner's teams' games live from ESPN's public scoreboards
// and hands them to the director, and replays a recorded game for rehearsals. With no team chosen, it reaches nothing
// on the internet.
#pragma once
#include <ArduinoJson.h>

#include <string>

#include "device_settings.h"

namespace game_watch {

// Call once Wi-Fi has started.
void start();

// Call whenever the settings change.
void configure(const Settings &settings);

// For GET /api/games and the MCP tool get_games: the teams followed with their next games, the games being shown, and
// any problem. A spoiler-free game's score and tension are left out until revealed.
void write(JsonObject out);

// A league's teams, for the app to pick from, as GET /api/games/teams gives them: {"league", "teams": [{"id", "abbr",
// "name", "short", "color"}]}, by name. Fetched from ESPN (the browser can't ask it) and kept for an hour. Returns
// false with a reason for people if it couldn't; it can take several seconds.
bool teams(const std::string &league, std::string &json, std::string &error);

// Shows the scores of spoiler-free games now being shown (the app's Show me). Returns how many there were.
int reveal();

// Whether a followed game is on, or its anticipation starts within `seconds`, so a night install can wait for it.
bool game_soon(double seconds);

// Replays Houston's overtime comeback against Baltimore (test/games/nfl_comeback.json) from one side, a poll every
// kRehearsalStep seconds, starting with ten seconds of anticipation. A second rehearsal replaces the first.
constexpr double kRehearsalStep = 2;
constexpr double kRehearsalLead = 10;
// Returns how long it lasts in seconds, or 0 if it couldn't start.
double rehearse(bool home);

}  // namespace game_watch
