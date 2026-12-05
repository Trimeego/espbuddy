// Weather: what the sky is doing, worked out from Open-Meteo's reply, and which reactions it calls for.
// Needs no hardware, so it is tested on the Mac.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "face.h"

namespace weather {

// The sky draws wind at the windy setting at this level, so what is drawn and how characters react agree.
inline constexpr float kWindyLevel = 1.0f / 3;

// In the sky's unit.
struct Limits {
  float hot = 85, cold = 40;
};

// The sky's own condition (one of storm to night) and the temperature's (hot or cold), if any.
struct Conditions {
  face::Condition sky = face::Condition::night;
  std::optional<face::Condition> temperature;
  bool operator==(const Conditions &) const = default;
};

// In the order that decides between them: storm, snow, rain, fog (unless the wind clears it), wind, then sunny or cloudy by day or cloudy or night by night.
Conditions conditions(const face::Sky &sky, const Limits &limits);

// What Open-Meteo said about one place. Times are seconds since 1970, in UTC.
struct Reading {
  int64_t time = 0;
  float temperature = 0;  // in `unit`
  int code = 0;           // WMO weather code
  float clouds = 0;       // 0 to 1
  float wind = 0;         // mph for F, km/h for C
  bool day = true;        // Open-Meteo's own word, for when sunrise and sunset are missing
  char unit = 'F';
  int64_t sunrise[3] = {}, sunset[3] = {};  // yesterday, today and tomorrow, where known
  int days = 0;
};

// Where to ask for the weather at a place. `unit` is 'F' or 'C'.
std::string address(double latitude, double longitude, char unit);

// Reads Open-Meteo's reply. On a problem, says what it is in `error` and returns none.
std::optional<Reading> read_reply(std::string_view json, char unit, std::string &error);

// The sky at `now`. Wind at `windy` (in the reading's unit) or more draws at kWindyLevel or more.
face::Sky sky(const Reading &reading, int64_t now, float windy);

// A place on Earth, in degrees: latitude north, longitude east.
struct Place {
  double latitude, longitude;
};

// Adds the real moon at `now` to the sky: its phase, and where it is at `place`. Without a place, it takes the sun's path at night.
void add_moon(face::Sky &sky, int64_t now, std::optional<Place> place);

// A typical sky for one of the sky's conditions (storm to night), for trying how characters react. None if it is not one.
std::optional<face::Sky> typical_sky(std::string_view condition);

// A few words for people, such as "Light rain, 41°F".
std::string summary(const Reading &reading);

// Whether a character has any weather part. Only those react to the weather or show a sky.
bool has_weather(const face::Parts &parts);

}  // namespace weather
