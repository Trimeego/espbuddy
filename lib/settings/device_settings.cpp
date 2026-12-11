#include "device_settings.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string_view>

#include "game.h"
#include "time_zones.gen.h"

namespace {

constexpr struct {
  const char *key;
  int Settings::*field;
  int min, max, step;
} kNumbers[] = {
    {"orientation", &Settings::orientation, 0, 270, 90},
    {"brightness", &Settings::brightness, 5, 100, 1},
    {"idle_minutes", &Settings::idle_minutes, 0, 1440, 1},
    {"wake_time", &Settings::wake_time, 0, 1439, 1},
    {"bedtime", &Settings::bedtime, 0, 1439, 1},
    {"sky_min_height", &Settings::sky_min_height, 10, 80, 1},
    {"games_delay", &Settings::games_delay, 0, 180, 1},
    {"volume", &Settings::volume, 0, 100, 1},
};

bool valid_name(std::string_view name) {
  return !name.empty() && name.size() <= 32 && name.front() != '-' && name.back() != '-' &&
         std::all_of(name.begin(), name.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'; });
}

// Weather settings that are numbers, in °F and mph. Celsius ranges are converted.
constexpr struct {
  const char *key;
  double Settings::*field;
  double min, max;
  bool temperature;
} kWeatherNumbers[] = {
    {"weather_lat", &Settings::weather_lat, -90, 90, false},
    {"weather_lon", &Settings::weather_lon, -180, 180, false},
    {"weather_hot", &Settings::weather_hot, -40, 140, true},
    {"weather_cold", &Settings::weather_cold, -40, 140, true},
    {"weather_windy", &Settings::weather_windy, 1, 150, false},
};

double to_celsius(double f) { return (f - 32) * 5 / 9; }
double to_fahrenheit(double c) { return c * 9 / 5 + 32; }
double round_to_tenth(double x) { return std::round(x * 10) / 10; }
// Converted limits keep four decimals, and become a tenth when within 0.001 of one, so changing units back and forth
// gives the same limits again. The settings page shows them rounded.
double round_limit(double x) {
  const double fine = std::round(x * 10000) / 10000;
  return std::fabs(fine - round_to_tenth(x)) <= .001 ? round_to_tenth(x) : fine;
}

std::string number_text(double x) {
  char text[16];
  std::snprintf(text, sizeof text, "%g", x);
  return text;
}

}  // namespace

std::optional<Problem> read_settings(JsonObjectConst in, Settings &settings) {
  Settings next = settings;
  // Changing the units alone carries the limits over, so they mean the same weather.
  if (in["weather_units"].is<const char *>()) {
    const std::string_view units = in["weather_units"].as<const char *>();
    if (units != "f" && units != "c") return Problem{"weather_units", "must be \"f\" or \"c\""};
    if (units[0] != next.weather_units) {
      const bool to_c = units == "c";
      for (double Settings::*t : {&Settings::weather_hot, &Settings::weather_cold})
        next.*t = round_limit(to_c ? to_celsius(next.*t) : to_fahrenheit(next.*t));
      next.weather_windy = round_limit(to_c ? next.weather_windy * 1.609344 : next.weather_windy / 1.609344);
      next.weather_units = units[0];
    }
  } else if (!in["weather_units"].isNull()) {
    return Problem{"weather_units", "must be \"f\" or \"c\""};
  }
  for (const JsonPairConst pair : in) {
    const std::string key = pair.key().c_str(), text = pair.value() | "";
    if (key == "weather_units") continue;
    static constexpr std::pair<const char *, bool Settings::*> kSwitches[] = {
        {"weather", &Settings::weather}, {"weather_reactions", &Settings::weather_reactions}, {"buddy_mode", &Settings::buddy_mode},
        {"auto_update", &Settings::auto_update}, {"sky", &Settings::sky}, {"sky_wake", &Settings::sky_wake},
        {"games_spoilers", &Settings::games_spoilers}, {"games_wake", &Settings::games_wake},
        {"repeats_wake", &Settings::repeats_wake}, {"sound", &Settings::sound}, {"sound_quiet", &Settings::sound_quiet}};
    if (const auto s = std::find_if(std::begin(kSwitches), std::end(kSwitches), [&](const auto &w) { return key == w.first; });
        s != std::end(kSwitches)) {
      if (!pair.value().is<bool>()) return Problem{key, "must be true or false"};
      next.*s->second = pair.value().as<bool>();
      continue;
    }
    if (key == "games_teams") {
      constexpr const char *kTeams = "must be a list of at most 3 teams, each {\"league\": a league such as \"hockey/nhl\", \"team\": its id}, with none twice";
      if (!pair.value().is<JsonArrayConst>() || pair.value().size() > 3) return Problem{key, kTeams};
      std::vector<Settings::Team> teams;
      for (JsonVariantConst t : pair.value().as<JsonArrayConst>()) {
        const std::string league = t["league"] | "", team = t["team"] | "";
        const bool id = !team.empty() && team.size() <= 12 &&
                        std::all_of(team.begin(), team.end(), [](char c) { return std::isalnum(static_cast<unsigned char>(c)); });
        if (!t.is<JsonObjectConst>() || t.size() != 2 || !games::find_league(league) || !id) return Problem{key, kTeams};
        const Settings::Team followed{league, team};
        if (std::find(teams.begin(), teams.end(), followed) != teams.end()) return Problem{key, kTeams};
        teams.push_back(followed);
      }
      next.games_teams = std::move(teams);
      continue;
    }
    if (key == "sky_facing") {
      static constexpr std::string_view kPoints[] = {"", "N", "NE", "E", "SE", "S", "SW", "W", "NW"};
      if (!pair.value().is<const char *>() || std::find(std::begin(kPoints), std::end(kPoints), text) == std::end(kPoints))
        return Problem{key, "must be N, NE, E, SE, S, SW, W or NW, or \"\" if not known"};
      next.sky_facing = text;
      continue;
    }
    if (key == "update_manifest") {
      // Plain http is allowed, for a test server: what it serves must still be signed with the maker's key.
      if (!pair.value().is<const char *>() || text.size() > 300 || !(text.empty() || text.starts_with("https://") || text.starts_with("http://")))
        return Problem{key, "must be an http or https address of at most 300 bytes, or \"\" for the latest release"};
      next.update_manifest = text;
      continue;
    }
    if (key == "time_zone") {
      if (!pair.value().is<const char *>() || !time_zone_rule(text)) return Problem{key, "must be a time zone such as \"America/Chicago\", or \"\" for UTC"};
      next.time_zone = text;
      continue;
    }
    if (key == "weather_place") {
      if (!pair.value().is<const char *>() || text.size() > 96) return Problem{key, "must be text of at most 96 bytes"};
      next.weather_place = text;
      continue;
    }
    if (const auto w = std::find_if(std::begin(kWeatherNumbers), std::end(kWeatherNumbers), [&](const auto &n) { return key == n.key; });
        w != std::end(kWeatherNumbers)) {
      const bool c = next.weather_units == 'c';
      double lo = w->min, hi = w->max;
      // Rounded as converted limits are, so a limit at either end stays valid in the other units.
      if (w->temperature && c) lo = round_limit(to_celsius(lo)), hi = round_limit(to_celsius(hi));
      else if (key == "weather_windy" && c) lo = round_limit(lo * 1.609344), hi = round_limit(hi * 1.609344);
      const double value = pair.value() | std::nan("");
      // A limit shown to a tenth and sent back, such as 1.6 for 1.6093, is taken as the end it was rounded from.
      if (!pair.value().is<double>() || !(value >= lo - .05 && value <= hi + .05))
        return Problem{key, "must be a number from " + number_text(lo) + " to " + number_text(hi)};
      next.*w->field = std::clamp(value, lo, hi);
      continue;
    }
    if (key == "name") {
      if (!valid_name(text)) return Problem{key, "must be 1 to 32 lowercase letters, digits or hyphens, with no hyphen at either end"};
      next.name = text;
    } else if (key == "default_character") {
      next.default_character = text;
    } else {
      const auto number = std::find_if(std::begin(kNumbers), std::end(kNumbers), [&](const auto &n) { return key == n.key; });
      if (number == std::end(kNumbers)) return Problem{key, "is not a setting"};
      const int value = pair.value() | -1;
      if (!pair.value().is<int>() || value < number->min || value > number->max || value % number->step != 0)
        return Problem{key, number->step > 1 ? "must be 0, 90, 180 or 270"
                                             : "must be a whole number from " + std::to_string(number->min) + " to " + std::to_string(number->max)};
      next.*number->field = value;
    }
  }
  if (next.weather_cold >= next.weather_hot) return Problem{"weather_cold", "must be below weather_hot"};
  if (next.bedtime == next.wake_time) return Problem{"bedtime", "must not be the same as wake_time"};
  settings = next;
  return {};
}

void write_settings(const Settings &settings, JsonObject out) {
  out["name"] = settings.name;
  out["default_character"] = settings.default_character;
  for (const auto &n : kNumbers) out[n.key] = settings.*n.field;
  out["repeats_wake"] = settings.repeats_wake;
  out["weather"] = settings.weather;
  out["weather_place"] = settings.weather_place;
  out["weather_units"] = std::string(1, settings.weather_units);
  out["weather_reactions"] = settings.weather_reactions;
  for (const auto &n : kWeatherNumbers) out[n.key] = settings.*n.field;
  out["time_zone"] = settings.time_zone;
  out["buddy_mode"] = settings.buddy_mode;
  out["auto_update"] = settings.auto_update;
  out["update_manifest"] = settings.update_manifest;
  out["sky"] = settings.sky;
  out["sky_facing"] = settings.sky_facing;
  out["sky_wake"] = settings.sky_wake;
  JsonArray teams = out["games_teams"].to<JsonArray>();
  for (const Settings::Team &t : settings.games_teams) {
    JsonObject j = teams.add<JsonObject>();
    j["league"] = t.league;
    j["team"] = t.team;
  }
  out["games_spoilers"] = settings.games_spoilers;
  out["games_wake"] = settings.games_wake;
  out["sound"] = settings.sound;
  out["sound_quiet"] = settings.sound_quiet;
}

const char *time_zone_rule(std::string_view name) {
  if (name.empty()) return "UTC0";
  const auto at = std::lower_bound(std::begin(kTimeZones), std::end(kTimeZones), name, [](const TimeZone &z, std::string_view n) { return std::string_view(z.name) < n; });
  return at != std::end(kTimeZones) && at->name == name ? at->rule : nullptr;
}
