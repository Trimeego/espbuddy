// Reading Open-Meteo's replies, the sky they draw, and the conditions characters react to.
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

#include "weather.h"

namespace {

int failures = 0;

#define CHECK(condition) \
  if (!(condition)) failures++, std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #condition)

using face::Condition;

const char *kConditionName(Condition c) { return face::kConditionNames[static_cast<int>(c)]; }

// What Open-Meteo answered for Paris on the evening of 5 December 2026, asked as weather::address() asks.
std::string saved_reply() {
  std::ifstream file("test/open_meteo_paris.json");
  return {std::istreambuf_iterator<char>(file), {}};
}

void reading() {
  std::string error;
  const auto r = weather::read_reply(saved_reply(), 'F', error);
  CHECK(r && error.empty());
  if (!r) return;
  CHECK(r->time == 1796497200 && std::fabs(r->temperature - 41.2f) < .01f && r->code == 61 && r->clouds == 1);
  CHECK(std::fabs(r->wind - 2.9f) < .01f && !r->day && r->days == 3 && r->sunrise[1] == 1796455647 && r->sunset[2] == 1796572464);
  CHECK(weather::summary(*r) == "Light rain, 41°F");

  for (const char *bad : {"", "nope", "[]", R"({"current":{}})", R"({"current":{"time":"x","temperature_2m":1,"weather_code":0}})"}) {
    error.clear();
    CHECK(!weather::read_reply(bad, 'F', error) && !error.empty());
  }
  error.clear();
  CHECK(!weather::read_reply(R"({"error":true,"reason":"Latitude must be in range of -90 to 90°."})", 'F', error) && error.find("Latitude") != std::string::npos);
  CHECK(!weather::read_reply(std::string(20000, ' '), 'F', error));
  // Without sunrise and sunset, Open-Meteo's own day or night stands.
  const auto bare = weather::read_reply(R"({"current":{"time":5,"temperature_2m":-3,"weather_code":3,"is_day":0}})", 'C', error);
  CHECK(bare && bare->days == 0 && !bare->day && bare->unit == 'C');
  if (bare) {
    const face::Sky s = weather::sky(*bare, 5, 32);
    CHECK(!s.day && s.sun == .5f && s.clouds >= .9f && s.unit == 'C' && s.temperature == -3);
  }
}

void skies() {
  std::string error;
  weather::Reading r = *weather::read_reply(saved_reply(), 'F', error);
  face::Sky s = weather::sky(r, r.time, 20);
  // Three hours after sunset, a fifth of the way through the night, with light rain and hardly any wind.
  CHECK(!s.day && s.sun > .19f && s.sun < .21f && s.rain > 0 && s.clouds == 1 && s.wind == 0);
  s = weather::sky(r, (r.sunrise[1] + r.sunset[1]) / 2, 20);
  CHECK(s.day && std::fabs(s.sun - .5f) < .001f);
  s = weather::sky(r, r.sunset[1] + 60, 20);
  CHECK(!s.day && s.sun < .01f);
  s = weather::sky(r, r.sunrise[1] - 60, 20);
  CHECK(!s.day && s.sun > .99f);
  // Wind below half the windy setting draws none; at the setting, the reaction starts.
  r.wind = 9;
  CHECK(weather::sky(r, r.time, 20).wind == 0);
  r.wind = 20;
  CHECK(weather::sky(r, r.time, 20).wind >= weather::kWindyLevel);
  r.wind = 19.9f;
  CHECK(weather::sky(r, r.time, 20).wind < weather::kWindyLevel);
  r.wind = 90;
  CHECK(weather::sky(r, r.time, 20).wind == 1);
  r.code = 95;
  CHECK(weather::sky(r, r.time, 20).storm);
  r.code = 45;
  CHECK(weather::sky(r, r.time, 20).fog > 0);
  r.code = 1234;  // unknown codes draw a clear sky
  CHECK(weather::sky(r, r.time, 20).rain == 0);
  CHECK(weather::address(48.85, 2.35, 'C').find("temperature_unit=celsius&wind_speed_unit=kmh") != std::string::npos);
}

// The phases of March 2025, from the US Naval Observatory, and where the full moon was in Chicago.
void moon() {
  const auto at = [](int64_t now, std::optional<weather::Place> place = {}, bool day = false) {
    face::Sky s;
    s.day = day, s.sun = .3f;
    weather::add_moon(s, now, place);
    return s;
  };
  const auto near = [](float phase, float want) { return std::fabs(std::remainder(phase - want, 1.0f)) < .02f; };
  CHECK(near(at(1741278720).phase, .25f));  // first quarter, 6 March 16:32 UTC
  CHECK(near(at(1741935300).phase, .5f));   // full, 14 March 06:55
  CHECK(near(at(1742642940).phase, .75f));  // last quarter, 22 March 11:29
  CHECK(near(at(1743245880).phase, 0));     // new, 29 March 10:58
  // Without a place, the moon takes the sun's path at night and is not shown by day.
  CHECK(at(1741935300).moon == .3f && at(1741935300, {}, true).moon < 0);
  // The full moon is high at 1:55 am in Chicago, and down at 1 pm.
  const weather::Place chicago{41.88, -87.63}, sydney{-33.87, 151.21};
  const face::Sky night = at(1741935300, chicago), noon = at(1741975200, chicago, true);
  CHECK(night.moon > .35f && night.moon < .75f && !night.south);
  CHECK(noon.moon < 0);
  CHECK(at(1741935300, sydney).south);
  // It rises and sets once a day or so: up for about half of the day, and always moving from rising to setting.
  int up = 0, backwards = 0;
  float last = -1;
  for (int64_t t = 1741935300; t < 1741935300 + 86400; t += 600) {
    const float m = at(t, chicago).moon;
    if (m >= 0) up++, backwards += last >= 0 && m < last;
    last = m;
  }
  CHECK(up > 50 && up < 100 && backwards == 0);
}

void conditions() {
  const weather::Limits limits;
  face::Sky s;
  s.temperature = 70;
  const auto c = [&] { return weather::conditions(s, limits); };
  CHECK(c().sky == Condition::sunny && !c().temperature);
  s.clouds = .5f;
  CHECK(c().sky == Condition::cloudy);
  s.day = false;
  CHECK(c().sky == Condition::cloudy);
  s.clouds = 0;
  CHECK(c().sky == Condition::night);
  s.wind = weather::kWindyLevel;
  CHECK(c().sky == Condition::wind);
  s.fog = .5f;
  CHECK(c().sky == Condition::wind);  // the wind clears the fog
  s.wind = .2f;
  CHECK(c().sky == Condition::fog);
  s.rain = .5f;
  CHECK(c().sky == Condition::rain);
  s.snow = .5f;
  CHECK(c().sky == Condition::snow);
  s.storm = true;
  CHECK(c().sky == Condition::storm);
  s.temperature = 85;
  CHECK(c().temperature == Condition::hot);
  s.temperature = 40;
  CHECK(c().temperature == Condition::cold);
  for (const char *name : {"storm", "snow", "rain", "fog", "wind", "sunny", "cloudy", "night"}) {
    const auto typical = weather::typical_sky(name);
    CHECK(typical && kConditionName(weather::conditions(*typical, limits).sky) == std::string(name));
  }
  CHECK(!weather::typical_sky("hot") && !weather::typical_sky(""));
  face::Parts parts;
  CHECK(!weather::has_weather(parts));
  parts.readout = face::Readout::corner;
  CHECK(weather::has_weather(parts));
}

}  // namespace

int main() {
  moon();
  reading();
  skies();
  conditions();
  std::printf("weather: %d failures\n", failures);
  return failures ? 1 : 0;
}
