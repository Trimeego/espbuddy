// The sky over a place: the sun, the moon and the space station, compared with Skyfield (test/sky_reference.json, from
// tools/sky_reference.py), plus reading TLEs and naming directions.
#include <ArduinoJson.h>

#include <cmath>
#include <algorithm>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <sstream>
#include <string>

#include "events.h"
#include "sky.h"

namespace {

int failures = 0;

#define CHECK(condition) \
  if (!(condition)) failures++, std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #condition)

JsonDocument reference;

sky::Place place(const char *name) {
  JsonArrayConst p = reference["places"][name];
  return {p[0].as<double>(), p[1].as<double>()};
}

// How far apart two directions are, in degrees across the sky.
double apart(const sky::Direction &d, JsonArrayConst want) {
  const double k = M_PI / 180, a1 = d.altitude * k, a2 = want[0].as<double>() * k, dz = (d.azimuth - want[1].as<double>()) * k;
  return std::acos(std::min(1.0, std::sin(a1) * std::sin(a2) + std::cos(a1) * std::cos(a2) * std::cos(dz))) / k;
}

// Worst error over the cases, printed so a change in accuracy shows.
struct Worst {
  const char *what;
  double limit, worst = 0;
  void add(double error, const std::string &where) {
    if (error > worst) worst = error;
    if (error > limit) failures++, std::printf("FAIL %s off by %.3f at %s\n", what, error, where.c_str());
  }
  ~Worst() { std::printf("  %s: within %.3f (limit %.3f)\n", what, worst, limit); }
};

void sun_and_moon() {
  Worst sun{"sun, degrees", 0.02}, moon{"moon, degrees", 0.3}, age{"moon age, of a cycle", 0.003}, lit{"moon lit fraction", 0.01};
  for (JsonObjectConst c : reference["bodies"].as<JsonArrayConst>()) {
    const sky::Place p = place(c["place"]);
    const double t = c["unix"];
    const std::string where = std::string(c["place"].as<const char *>()) + " " + std::to_string(static_cast<long>(t));
    sun.add(apart(sky::sun(p, t), c["sun"]), where);
    const sky::Moon m = sky::moon(p, t);
    moon.add(apart(m.at, c["moon"]), where);
    age.add(std::abs(std::remainder(m.age - c["moon_age"].as<double>(), 1.0)), where);
    lit.add(std::abs(m.lit - c["moon_lit"].as<double>()), where);
  }
  CHECK(sky::moon_name(0) == "new" && sky::moon_name(0.5) == "full" && sky::moon_name(0.25) == "first quarter");
  CHECK(sky::moon_name(0.98) == "new" && sky::moon_name(0.1) == "waxing crescent" && sky::moon_name(0.8) == "last quarter");
}

void station() {
  const auto orbit = sky::Orbit::parse(reference["tle"].as<std::string>());
  CHECK(orbit);
  if (!orbit) return;
  CHECK(orbit->name() == "ISS (ZARYA)");
  Worst where{"station, degrees", 0.02}, shade{"station sunlit, disagreements", 0};
  int disagree = 0, up = 0;
  for (JsonObjectConst c : reference["station"].as<JsonArrayConst>()) {
    const double t = c["unix"];
    const auto l = sky::look(*orbit, place(c["place"]), t);
    CHECK(l);
    if (!l) continue;
    where.add(apart(l->at, c["at"]), std::string(c["place"].as<const char *>()) + " " + std::to_string(static_cast<long>(t)));
    // The shadow's edge is fuzzy (Skyfield models the penumbra); the cylinder may differ for a few seconds near it.
    if (l->sunlit != c["sunlit"].as<bool>()) disagree++;
    up += l->at.altitude > 0;
  }
  shade.add(disagree > 2 ? disagree : 0, "all");
  CHECK(up > 3);  // the cases include the station above the horizon, where errors matter
}

void finding_passes() {
  const auto orbit = sky::Orbit::parse(reference["tle"].as<std::string>());
  if (!orbit) return;
  Worst timing{"pass rise, peak and set, seconds", 2}, window{"visible part's ends, seconds", 2}, high{"visible height, degrees", 0.1};
  int windows = 0;
  int compared = 0, visible = 0;
  for (JsonPairConst kv : reference["passes"].as<JsonObjectConst>()) {
    const sky::Place p = place(kv.key().c_str());
    const double from = kv.value()["from"];
    const auto found = sky::passes(*orbit, p, from, 48);
    // Skyfield's events: 0 rise, 1 culminate, 2 set. Match each pass that rises in the window.
    JsonArrayConst events = kv.value()["events"];
    size_t i = 0;
    for (const sky::Pass &pass : found) {
      while (i < events.size() && events[i][0].as<int>() != 0 && pass.rise > from + 1) i++;
      if (i + 2 >= events.size() || pass.rise <= from + 1) continue;
      if (events[i][0] != 0 || events[i + 1][0] != 1 || events[i + 2][0] != 2) {
        i++;
        continue;
      }
      const std::string where = std::string(kv.key().c_str()) + " " + std::to_string(static_cast<long>(pass.rise));
      timing.add(std::abs(pass.rise - events[i][1].as<double>()), where);
      timing.add(std::abs(pass.peak - events[i + 1][1].as<double>()), where);
      timing.add(std::abs(pass.set - events[i + 2][1].as<double>()), where);
      CHECK(pass.rise < pass.peak && pass.peak < pass.set && pass.peak_at.altitude > 0);
      for (JsonObjectConst w : kv.value()["windows"].as<JsonArrayConst>()) {
        if (std::abs(w["rise"].as<double>() - pass.rise) > 5) continue;
        windows++;
        CHECK(pass.visible() == w["from"].is<double>());
        if (pass.visible() && w["from"].is<double>()) {
          window.add(std::abs(pass.visible_from - w["from"].as<double>()), where);
          window.add(std::abs(pass.visible_until - w["until"].as<double>()), where);
          high.add(std::abs(pass.visible_height - w["height"].as<double>()), where);
        }
      }
      if (pass.visible()) {
        visible++;
        CHECK(pass.visible_from >= pass.rise && pass.visible_until <= pass.set && pass.visible_height >= sky::kVisibleHeight);
        CHECK(sky::sun(p, pass.visible_from).altitude <= sky::kDarkSun + 0.01);
        CHECK(sky::look(*orbit, p, (pass.visible_from + pass.visible_until) / 2)->sunlit);
      }
      compared++;
      i += 3;
    }
  }
  std::printf("  %d passes compared, %d of them visible; %d visible parts checked\n", compared, visible, windows);
  CHECK(windows == compared);
  CHECK(compared >= 40);
  CHECK(visible >= 1);
}

void reading() {
  const std::string tle = reference["tle"];
  CHECK(sky::Orbit::parse(tle.substr(tle.find("1 25544"))));  // without the name
  std::string bad = tle;
  bad[bad.find("51.6299")] = '6';  // one digit changed: the checksum catches it
  CHECK(!sky::Orbit::parse(bad));
  CHECK(!sky::Orbit::parse(""));
  CHECK(!sky::Orbit::parse("<html>Too many requests</html>"));
  std::string crlf;
  for (char c : tle) crlf += c == '\n' ? std::string("\r\n") : std::string(1, c);
  CHECK(sky::Orbit::parse(crlf));
  const auto orbit = sky::Orbit::parse(tle);
  CHECK(orbit && std::abs(orbit->epoch() - 1796646510) < 1);  // 2026 day 341.51979167
}

void naming() {
  CHECK(sky::compass(0) == "N" && sky::compass(359) == "N" && sky::compass(22.5) == "NNE" && sky::compass(292.5) == "WNW");
  CHECK(sky::compass_words(315) == "northwest" && sky::compass_words(180) == "south");
  CHECK(sky::compass8(337.6) == "N" && sky::compass8(337.4) == "NW" && sky::compass8(-45) == "NW");
}

// Unix seconds for a UTC time.
double utc(int year, int month, int day, int hour, int minute) {
  std::tm t = {};
  t.tm_year = year - 1900, t.tm_mon = month - 1, t.tm_mday = day, t.tm_hour = hour, t.tm_min = minute;
  return static_cast<double>(timegm(&t));
}

void showers() {
  // The IMO's 2027 calendar gives these maxima; the Perseids' is 08h to 10h, the Geminids' "centred around 20h". For
  // the Eta Aquariids it says 09h, but its λ☉ of 45.5° comes at 15h15 by Skyfield, which is the time used here.
  struct {
    int shower, month, day, hour, minute;
  } peaks[] = {{0, 1, 4, 3, 25}, {1, 4, 23, 1, 40}, {2, 5, 6, 15, 15}, {3, 8, 13, 9, 0}, {5, 11, 18, 6, 0}, {6, 12, 14, 20, 0}};
  Worst off{"shower peaks, hours", 1.5};
  for (const auto &p : peaks) {
    const double peak = sky::shower_peak(sky::kShowers[p.shower], utc(2027, 1, 1, 0, 0));
    off.add(std::abs(peak - utc(2027, p.month, p.day, p.hour, p.minute)) / 3600, std::string(sky::kShowers[p.shower].name));
  }
  // The Orionids' maximum is given only to the degree, as October 22.
  const double orionids = sky::shower_peak(sky::kShowers[4], utc(2027, 1, 1, 0, 0));
  CHECK(orionids > utc(2027, 10, 21, 12, 0) && orionids < utc(2027, 10, 23, 0, 0));
  // The night: in Brooklyn the Perseids' peak, at 9 UT on the 13th, is after dawn, so the night before it is the one.
  const sky::Place brooklyn = place("brooklyn");
  const auto august = sky::events(brooklyn, utc(2027, 8, 1, 0, 0), 30);
  const auto perseids = std::find_if(august.begin(), august.end(), [](const sky::Event &e) { return e.name == "Perseids"; });
  CHECK(perseids != august.end());
  if (perseids != august.end()) {
    CHECK(perseids->starts > utc(2027, 8, 13, 0, 0) && perseids->starts < utc(2027, 8, 13, 2, 0));  // dusk, 8 or 9 pm
    CHECK(perseids->ends > utc(2027, 8, 13, 9, 0) && perseids->ends < utc(2027, 8, 13, 10, 0));
    CHECK(perseids->best_at.altitude > 50 && perseids->best > perseids->ends - 3 * 3600);  // highest before dawn
  }
  // The Quadrantids' radiant, at +49°, never climbs 20° over Sydney; the Eta Aquariids' does, before dawn.
  const auto january = sky::events(place("sydney"), utc(2027, 1, 1, 0, 0), 10);
  CHECK(std::none_of(january.begin(), january.end(), [](const sky::Event &e) { return e.name == "Quadrantids"; }));
  const auto may = sky::events(place("sydney"), utc(2027, 5, 1, 0, 0), 10);
  CHECK(std::any_of(may.begin(), may.end(), [](const sky::Event &e) { return e.name == "Eta Aquariids"; }));
}

// Each eclipse as each place sees it, compared with Skyfield (test/sky_events_reference.json, from tools/sky_events.py).
void eclipses() {
  std::ifstream file("test/sky_events_reference.json");
  std::stringstream text;
  text << file.rdbuf();
  JsonDocument ref;
  CHECK(!deserializeJson(ref, text.str()));
  auto here = [&](const char *name) {
    JsonArrayConst p = ref["places"][name];
    return sky::Place{p[0].as<double>(), p[1].as<double>()};
  };
  auto find = [](const std::vector<sky::Event> &all, sky::Event::Kind kind) {
    const auto it = std::find_if(all.begin(), all.end(), [&](const sky::Event &e) { return e.kind == kind; });
    return it == all.end() ? nullptr : &*it;
  };
  Worst magnitude{"eclipse of the sun, magnitude", 0.02}, ends{"eclipse seen, start and end, minutes", 3};
  int seen = 0, total = 0;
  for (JsonObjectConst r : ref["solar"].as<JsonArrayConst>()) {
    const double greatest = r["greatest"], want = r["magnitude"];
    const std::string where = std::string(r["place"].as<const char *>()) + " " + std::to_string(static_cast<long>(greatest));
    const auto all = sky::events(here(r["place"]), greatest - 6 * 3600, 0.5);
    const sky::Event *e = find(all, sky::Event::Kind::solar);
    if (want < sky::kEclipseSeen - .02) {
      CHECK(!e);
      if (e) std::printf("  an eclipse of the sun no one sees, at %s\n", where.c_str());
      continue;
    }
    if (want < sky::kEclipseSeen + .02) continue;  // on the edge either way
    CHECK(e);
    if (!e) {
      std::printf("  missed the eclipse of the sun at %s\n", where.c_str());
      continue;
    }
    seen++;
    magnitude.add(std::abs(e->magnitude - want), where);
    ends.add(std::abs(e->starts - r["starts"].as<double>()) / 60, where);
    ends.add(std::abs(e->ends - r["ends"].as<double>()) / 60, where);
    if (r["total"].as<bool>()) {
      total++;
      CHECK(e->seen == 'T');
    }
    if (!r["central"].as<bool>()) CHECK(e->seen == 'P');
  }
  int moon = 0;
  for (JsonObjectConst r : ref["lunar"].as<JsonArrayConst>()) {
    const double greatest = r["greatest"];
    const std::string where = std::string(r["place"].as<const char *>()) + " " + std::to_string(static_cast<long>(greatest));
    const auto all = sky::events(here(r["place"]), greatest - 6 * 3600, 0.5);
    const sky::Event *e = find(all, sky::Event::Kind::lunar);
    // The moon right on the horizon may go either way; the series is a few tenths of a degree out.
    if (r["seen"].as<bool>() != (e != nullptr)) {
      const double edge = r["seen"].as<bool>() ? r["ends"].as<double>() - r["starts"].as<double>() : 0;
      if (edge > 600 || !r["seen"].as<bool>()) {
        failures++;
        std::printf("FAIL eclipse of the moon %s at %s\n", e ? "seen wrongly" : "missed", where.c_str());
      }
      continue;
    }
    if (!e) continue;
    moon++;
    ends.add(std::abs(e->starts - r["starts"].as<double>()) / 60, where);
    ends.add(std::abs(e->ends - r["ends"].as<double>()) / 60, where);
  }
  std::printf("  %d eclipses of the sun seen (%d total), %d of the moon\n", seen, total, moon);
  CHECK(seen >= 25 && total == 2 && moon >= 40);
}

}  // namespace

int main() {
  std::ifstream file("test/sky_reference.json");
  std::stringstream text;
  text << file.rdbuf();
  if (deserializeJson(reference, text.str())) {
    std::printf("FAIL can't read test/sky_reference.json\nsky: 1 failures\n");
    return 1;
  }
  sun_and_moon();
  station();
  finding_passes();
  reading();
  naming();
  showers();
  eclipses();
  std::printf("sky: %d failures\n", failures);
  return failures ? 1 : 0;
}
