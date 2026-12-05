#include "weather.h"

#include <ArduinoJson.h>

#include <algorithm>
#include <cmath>
#include <climits>
#include <cstdio>
#include <utility>

using face::Condition;

namespace weather {
namespace {

// What a WMO weather code draws.
struct Code {
  int code;
  const char *words;
  float rain, snow, fog;
  bool storm;
};
constexpr Code kCodes[] = {
    {0, "Clear", 0, 0, 0, false},           {1, "Mostly clear", 0, 0, 0, false},       {2, "Partly cloudy", 0, 0, 0, false},
    {3, "Overcast", 0, 0, 0, false},        {45, "Fog", 0, 0, .7f, false},             {48, "Freezing fog", 0, 0, .9f, false},
    {51, "Light drizzle", .2f, 0, 0, false}, {53, "Drizzle", .3f, 0, 0, false},         {55, "Heavy drizzle", .4f, 0, 0, false},
    {56, "Freezing drizzle", .3f, 0, 0, false}, {57, "Freezing drizzle", .4f, 0, 0, false},
    {61, "Light rain", .4f, 0, 0, false},   {63, "Rain", .7f, 0, 0, false},            {65, "Heavy rain", 1, 0, 0, false},
    {66, "Freezing rain", .5f, 0, 0, false}, {67, "Freezing rain", .8f, 0, 0, false},
    {71, "Light snow", 0, .4f, 0, false},   {73, "Snow", 0, .7f, 0, false},            {75, "Heavy snow", 0, 1, 0, false},
    {77, "Snow grains", 0, .3f, 0, false},  {80, "Showers", .4f, 0, 0, false},         {81, "Showers", .7f, 0, 0, false},
    {82, "Heavy showers", 1, 0, 0, false},  {85, "Snow showers", 0, .5f, 0, false},    {86, "Heavy snow showers", 0, .9f, 0, false},
    {95, "Thunderstorm", .8f, 0, 0, true},  {96, "Thunderstorm with hail", 1, 0, 0, true}, {99, "Thunderstorm with hail", 1, 0, 0, true},
};

const Code &code_of(int code) {
  for (const Code &c : kCodes)
    if (c.code == code) return c;
  return kCodes[0];
}

}  // namespace

std::string address(double latitude, double longitude, char unit) {
  char text[400];
  std::snprintf(text, sizeof text,
                "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
                "&current=temperature_2m,weather_code,cloud_cover,wind_speed_10m,is_day&daily=sunrise,sunset"
                "&timeformat=unixtime&timezone=auto&past_days=1&forecast_days=2&temperature_unit=%s&wind_speed_unit=%s",
                latitude, longitude, unit == 'C' ? "celsius" : "fahrenheit", unit == 'C' ? "kmh" : "mph");
  return text;
}

std::optional<Reading> read_reply(std::string_view json, char unit, std::string &error) {
  JsonDocument filter;
  for (const char *key : {"time", "temperature_2m", "weather_code", "cloud_cover", "wind_speed_10m", "is_day"}) filter["current"][key] = true;
  filter["daily"]["sunrise"] = filter["daily"]["sunset"] = true;
  filter["reason"] = true;
  JsonDocument doc;
  if (json.size() > 16384) {
    error = "the reply was too large";
    return {};
  }
  if (deserializeJson(doc, json.data(), json.size(), DeserializationOption::Filter(filter))) {
    error = "the reply was not JSON";
    return {};
  }
  if (doc["reason"].is<const char *>()) {
    error = std::string("Open-Meteo said: ") + doc["reason"].as<const char *>();
    return {};
  }
  const JsonObjectConst now = doc["current"];
  if (!now["time"].is<int64_t>() || !now["temperature_2m"].is<float>() || !now["weather_code"].is<int>()) {
    error = "the reply had no current weather";
    return {};
  }
  Reading r;
  r.unit = unit;
  r.time = now["time"].as<int64_t>();
  r.temperature = now["temperature_2m"].as<float>();
  r.code = now["weather_code"].as<int>();
  r.clouds = std::clamp((now["cloud_cover"] | 0.0f) / 100, 0.0f, 1.0f);
  r.wind = std::max(0.0f, now["wind_speed_10m"] | 0.0f);
  r.day = (now["is_day"] | 1) != 0;
  const JsonArrayConst rises = doc["daily"]["sunrise"], sets = doc["daily"]["sunset"];
  for (size_t i = 0; i < 3 && i < rises.size() && i < sets.size(); i++) {
    if (!rises[i].is<int64_t>() || !sets[i].is<int64_t>()) break;
    r.sunrise[i] = rises[i].as<int64_t>();
    r.sunset[i] = sets[i].as<int64_t>();
    r.days = static_cast<int>(i) + 1;
  }
  return r;
}

face::Sky sky(const Reading &r, int64_t now, float windy) {
  face::Sky s;
  s.temperature = r.temperature;
  s.unit = r.unit;
  const Code &c = code_of(r.code);
  s.rain = c.rain, s.snow = c.snow, s.fog = c.fog, s.storm = c.storm;
  s.clouds = c.rain > 0 || c.snow > 0 || c.storm ? std::max(r.clouds, .8f) : r.code == 3 ? std::max(r.clouds, .9f) : r.clouds;
  if (windy > 0) {
    s.wind = r.wind < windy / 2 ? 0 : std::min(1.0f, (r.wind - windy / 2) / (windy * 1.5f));
    if (r.wind >= windy) s.wind = std::max(s.wind, kWindyLevel);
  }
  // By day the sun goes from sunrise to sunset; by night the moon goes from sunset to the next sunrise.
  s.day = r.day;
  s.sun = .5f;
  int64_t last = INT64_MIN, next = INT64_MAX;
  bool rose = r.day;
  for (int i = 0; i < r.days; i++)
    for (const auto &[at, rise] : {std::pair{r.sunrise[i], true}, std::pair{r.sunset[i], false}}) {
      if (at <= now && at > last) last = at, rose = rise;
      if (at > now && at < next) next = at;
    }
  if (last != INT64_MIN && next != INT64_MAX) {
    s.day = rose;
    s.sun = static_cast<float>(static_cast<double>(now - last) / static_cast<double>(next - last));
  }
  return s;
}

// From the low-precision formulas of the Astronomical Almanac, good to about a degree, which is plenty for a picture.
void add_moon(face::Sky &sky, int64_t now, std::optional<Place> place) {
  constexpr double kPi = 3.14159265358979323846, rad = kPi / 180, kTilt = 23.4397 * rad;
  const double d = static_cast<double>(now - 946728000) / 86400;  // days since noon UTC on 1 January 2000
  // The moon's place along the ecliptic, and the sun's, give the phase.
  const double anomaly = (134.963 + 13.064993 * d) * rad, from_node = (93.272 + 13.229350 * d) * rad;
  const double moon_lon = (218.316 + 13.176396 * d + 6.289 * std::sin(anomaly)) * rad, moon_lat = 5.128 * std::sin(from_node) * rad;
  const double sun_anomaly = (357.5291 + .98560028 * d) * rad;
  const double sun_lon = sun_anomaly + (1.9148 * std::sin(sun_anomaly) + .02 * std::sin(2 * sun_anomaly) + 102.9372) * rad + kPi;
  const double phase = std::fmod(moon_lon - sun_lon, 2 * kPi) / (2 * kPi);
  sky.phase = static_cast<float>(phase < 0 ? phase + 1 : phase);
  if (!place) {
    sky.moon = sky.day ? -1 : sky.sun;
    sky.south = false;
    return;
  }
  sky.south = place->latitude < 0;
  // Where it is: rising when its hour angle is -h0, setting at +h0.
  const double ra = std::atan2(std::sin(moon_lon) * std::cos(kTilt) - std::tan(moon_lat) * std::sin(kTilt), std::cos(moon_lon));
  const double dec = std::asin(std::sin(moon_lat) * std::cos(kTilt) + std::cos(moon_lat) * std::sin(kTilt) * std::sin(moon_lon));
  const double lat = place->latitude * rad;
  double hour = std::fmod((280.16 + 360.9856235 * d + place->longitude) * rad - ra, 2 * kPi);
  if (hour > kPi) hour -= 2 * kPi;
  if (hour < -kPi) hour += 2 * kPi;
  const double up = (std::sin(.125 * rad) - std::sin(lat) * std::sin(dec)) / (std::cos(lat) * std::cos(dec));
  if (up >= 1) sky.moon = -1;                                                     // down all day
  else if (up <= -1) sky.moon = static_cast<float>(.5 + hour / (2 * kPi));       // up all day
  else {
    const double h0 = std::acos(up);
    sky.moon = std::fabs(hour) < h0 ? static_cast<float>((hour + h0) / (2 * h0)) : -1;
  }
}

std::optional<face::Sky> typical_sky(std::string_view condition) {
  face::Sky s;
  if (condition == "storm") s.clouds = 1, s.rain = 1, s.wind = .7f, s.storm = true;
  else if (condition == "snow") s.clouds = .8f, s.snow = .8f;
  else if (condition == "rain") s.clouds = .9f, s.rain = .7f, s.wind = .2f;
  else if (condition == "fog") s.fog = .8f, s.clouds = .2f;
  else if (condition == "wind") s.clouds = .3f, s.wind = .8f;
  else if (condition == "cloudy") s.clouds = .7f;
  else if (condition == "night") s.day = false;
  else if (condition != "sunny") return {};
  return s;
}

std::string summary(const Reading &r) {
  char text[64];
  std::snprintf(text, sizeof text, "%s, %d\u00b0%c", code_of(r.code).words, static_cast<int>(std::lround(r.temperature)), r.unit);
  return text;
}

Conditions conditions(const face::Sky &sky, const Limits &limits) {
  Conditions c;
  c.sky = sky.storm                  ? Condition::storm
          : sky.snow > 0             ? Condition::snow
          : sky.rain > 0             ? Condition::rain
          : sky.fog > 0 && sky.wind < kWindyLevel ? Condition::fog  // a strong wind clears it
          : sky.wind >= kWindyLevel  ? Condition::wind
          : sky.clouds >= .4f        ? Condition::cloudy
          : sky.day                  ? Condition::sunny
                                     : Condition::night;
  if (sky.temperature >= limits.hot) c.temperature = Condition::hot;
  else if (sky.temperature <= limits.cold) c.temperature = Condition::cold;
  return c;
}

bool has_weather(const face::Parts &p) {
  using namespace face;
  return p.sun != Sun::none || p.moon != Moon::none || p.cloud != Cloud::none || p.fog != Fog::none || p.wind != Wind::none ||
         p.rain != Rain::none || p.snow != Snow::none || p.lightning != Lightning::none || p.readout != Readout::none;
}

}  // namespace weather
