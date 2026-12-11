// What people chose for this device.
#pragma once
#include <ArduinoJson.h>

#include <optional>
#include <string>
#include <vector>

#include "recipe.h"

struct Settings {
  std::string name = "espbuddy";                  // its address is <name>.local
  std::string default_character = "buddy_duck";  // shown at startup
  int orientation = 180;                          // degrees; upright in the printed enclosure
  int brightness = 100;                           // percent
  int idle_minutes = 15;                          // before sleep; 0 for never
  bool repeats_wake = false;                      // whether the same message again wakes Buddy and counts as use
  // Live weather, from Open-Meteo, for characters with weather parts.
  bool weather = false;
  std::string weather_place;  // for people; the latitude and longitude are what count
  double weather_lat = 0, weather_lon = 0;
  char weather_units = 'f';       // f: °F and mph; c: °C and km/h
  bool weather_reactions = true;  // whether characters react, or only show the sky
  double weather_hot = 85, weather_cold = 40, weather_windy = 20;  // in weather_units
  std::string time_zone;  // an IANA name such as America/Chicago, chosen with the place; "" for UTC
  // Buddy mode: a life of its own while nobody sends anything. Its day needs the time zone, which comes with a place.
  bool buddy_mode = false;
  int wake_time = 7 * 60, bedtime = 21 * 60 + 30;  // minutes after local midnight
  // Self-update (plans/self-update-plan.md): installs new releases by itself at night. Off, it still checks.
  bool auto_update = true;
  std::string update_manifest;  // another release manifest, http or https, from the maker page, for testing; "" for GitHub's latest
  // The sky (plans/sky-plan.md): space-station passes over the weather place.
  bool sky = false;
  int sky_min_height = 25;  // degrees: lower passes aren't announced
  std::string sky_facing;   // the way the screen faces, "N" to "NW" in eight points, or "" if unknown
  bool sky_wake = false;    // whether a pass may wake Buddy from sleep
  // Game day (plans/game-day-plan.md): up to three teams to follow, each an ESPN league path ("hockey/nhl") and the
  // team's id in it. None: nothing is fetched.
  struct Team {
    std::string league, team;
    bool operator==(const Team &) const = default;
  };
  std::vector<Team> games_teams;
  int games_delay = 0;          // seconds the TV is behind the game: reactions wait this long
  bool games_spoilers = false;  // spoiler-free: no scores until the owner asks to see them
  bool games_wake = true;       // whether a game may wake Buddy from sleep
  // Sounds (plans/multi-board-plan.md, phase 4), on boards with a speaker. Every board keeps them, so they survive a move.
  bool sound = true;        // whether Buddy makes its sounds at all
  bool sound_quiet = true;  // silent in buddy mode's night, focus time, asleep and with the eyes closed
  int volume = 85;          // percent; loud moments (celebrations, game moments, errors) play at 100
};

// Changes the settings that `in` names. On a problem, returns it and changes nothing.
std::optional<Problem> read_settings(JsonObjectConst in, Settings &settings);

void write_settings(const Settings &settings, JsonObject out);

// The POSIX rule for an IANA time zone, for TZ: "UTC0" for "", nullptr for a name it does not know.
const char *time_zone_rule(std::string_view name);
