// Games (plans/game-day-plan.md): a game as a scoreboard shows it, read from ESPN's public scoreboard JSON. No ESP-IDF,
// so the host tests use it as the device does.
#pragma once
#include <ArduinoJson.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace games {

enum class Sport { football, basketball, baseball, hockey, soccer };

// A league Buddy can follow: its path in ESPN's API ("football/nfl") and how long its periods are, for tension.
struct League {
  std::string_view path, name;
  Sport sport;
  int period_seconds;    // 0 for baseball
  int overtime_seconds;  // one overtime period; 0 if none or untimed
};
extern const League kLeagues[];
extern const int kLeagueCount;
const League *find_league(std::string_view path);

struct Team {
  std::string id, abbr, name;
  uint32_t color = 0, alt = 0;  // 0xRRGGBB
};

// pre: not started. live: being played, between periods included. half: halftime. delay: stopped, as for rain, which
// ESPN shows as still in progress ("Rain Delay, Top 1st"), started or not. final: over, with a result. off: postponed,
// cancelled, suspended, or over without a result.
enum class Phase { pre, live, half, delay, final, off };

// The phase from a scoreboard's status.type: its name, state and completed. Checked against ESPN's 2026 baseball
// season (the Internet Archive's copies of the MLB scoreboard) and live NBA, NHL, college basketball and Champions
// League scoreboards recorded on 2026-12-08.
Phase phase_of(std::string_view name, std::string_view state, bool completed);

// Baseball: where in the inning, from the scoreboard's short detail: "Top 7th", "Mid 7th", "Bot 7th", "End 7th", or
// spelled out after a delay's name, "Delayed, Bottom 2nd".
enum class Half { top, middle, bottom, end };
Half half_of(std::string_view detail);

struct Game {
  std::string id;
  const League *league = nullptr;
  Team home, away;
  int home_score = 0, away_score = 0;
  Phase phase = Phase::pre;
  int period = 0;  // the inning in baseball
  int regulation = 4;
  double clock = 0;  // seconds left in the period; soccer's counts up through the match
  Half half = Half::top;
  std::string clock_text, detail;  // as the scoreboard shows them ("1:48", "Q4 1:48"), for captions
  double start = 0;                // Unix seconds
  bool start_known = true;         // false while the time is to be decided

  bool overtime() const { return period > regulation; }
  // Whether the team plays in it, and on which side.
  std::optional<bool> home_side(std::string_view team_id) const;
};

// The ArduinoJson filter for a scoreboard: only what read_scoreboard uses reaches memory.
void scoreboard_filter(JsonDocument &filter);

// ESPN's scoreboards nest 15 deep (checked 2026-12-08), past ArduinoJson's default limit of 10, which counts the parts
// the filter drops too.
constexpr uint8_t kNesting = 24;

// Parses a scoreboard from anything deserializeJson reads (a string, a stream) through the filter.
template <typename Input>
DeserializationError parse_scoreboard(JsonDocument &doc, Input &&input) {
  JsonDocument filter;
  scoreboard_filter(filter);
  return deserializeJson(doc, input, DeserializationOption::Filter(filter), DeserializationOption::NestingLimit(kNesting));
}

// The games in a scoreboard, in its order. Events it can't read are skipped.
std::vector<Game> read_scoreboard(JsonVariantConst scoreboard, const League &league);

// One game, as scoreboard/{id} gives it: the same event as in its day's scoreboard (checked 2026-12-09 on 20 games in
// ten leagues, before, during and after play), from about 10 to 30 KB where a day's scoreboard reaches 880 KB. Live
// games are polled this way.
void event_filter(JsonDocument &filter);
std::optional<Game> read_one(JsonVariantConst event, const League &league);

// The ArduinoJson filter for a team's page (teams/{id}), for its next game: about 20 KB unfiltered.
void team_filter(JsonDocument &filter);
// The team's next game from its page, as a scoreboard shows it, with this team's colors. Nothing if the page has none,
// as out of season.
std::optional<Game> read_next(JsonVariantConst page, const League &league);

// The ArduinoJson filter for a league's team list (teams?limit=1000): from 25 KB for a soccer league to 1.8 MB for
// college football's 763 teams, of which a few dozen bytes each are kept.
void teams_filter(JsonDocument &filter);
// The teams in a league's list, sorted by name, each {"id", "abbr", "name", "short", "color"} in `out`: the full name
// to pick from ("Abilene Christian Wildcats"), the short one as scoreboards show it ("Abilene Chrstn").
void read_teams(JsonVariantConst list, JsonArray out);

// A recorded game (test/games/*.json) as the polls a scoreboard would have given, the first starting at `start`.
// Timelines rebuilt from summaries (tools/games_fixtures.py) have no clock text, and a detail only in baseball ("Bot
// 9th"); games recorded live (tools/games_live.py) have the scoreboard's status names, clock text and details.
std::vector<Game> read_recording(JsonVariantConst recording, double start = 0);

// "2026-12-04T01:15Z" or "2026-12-04T01:15:00Z" to Unix seconds; nullopt if it isn't one.
std::optional<double> parse_time(std::string_view iso);

}  // namespace games
