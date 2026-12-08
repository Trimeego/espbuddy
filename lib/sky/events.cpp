#include "events.h"

#include <algorithm>
#include <cmath>

#include "eclipses.h"

namespace sky {

// IMO Meteor Shower Calendar 2027, table 5: maximum (λ☉, J2000), radiant α and δ, ZHR. The Orionids' maximum is given
// to the degree only.
const Shower kShowers[7] = {
    {"Quadrantids", "Quadrantid", 283.15, 230, 49, 80},  {"Lyrids", "Lyrid", 32.32, 271, 34, 18},
    {"Eta Aquariids", "Eta Aquariid", 45.5, 338, -1, 50}, {"Perseids", "Perseid", 140.0, 48, 58, 110},
    {"Orionids", "Orionid", 208, 95, 16, 20},             {"Leonids", "Leonid", 235.27, 152, 22, 15},
    {"Geminids", "Geminid", 262.2, 112, 33, 150},
};

namespace {

constexpr double kDay = 86400, kDark = -6;
constexpr double kSunPerDay = 360 / 365.2422;

// The dark stretches (the sun kDark or more below the horizon) wholly inside [from, until], every `step` seconds.
std::vector<std::pair<double, double>> nights(const Place &place, double from, double until, double step) {
  std::vector<std::pair<double, double>> out;
  bool was = sun(place, from).altitude < kDark;
  double began = was ? -1 : 0;
  for (double t = from + step; t <= until; t += step) {
    const bool dark = sun(place, t).altitude < kDark;
    if (dark && !was) began = t;
    if (!dark && was && began > 0) out.push_back({began, t});
    was = dark;
  }
  return out;
}

void add_shower(const Shower &s, const Place &place, double peak, std::vector<Event> &out) {
  // The night whose middle is nearest the peak.
  const auto all = nights(place, peak - 1.5 * kDay, peak + 1.5 * kDay, 600);
  const std::pair<double, double> *night = nullptr;
  for (const auto &n : all)
    if (!night || std::abs((n.first + n.second) / 2 - peak) < std::abs((night->first + night->second) / 2 - peak)) night = &n;
  if (!night) return;  // no dark sky then, as near the poles in summer
  Event e;
  e.kind = Event::Kind::meteors;
  e.name = s.name;
  e.meteors = s.meteors;
  e.zhr = s.zhr;
  e.starts = night->first;
  e.ends = night->second;
  e.best_at.altitude = -90;
  for (double t = e.starts; t <= e.ends; t += 600) {
    const Direction d = star(place, s.ra, s.dec, t);
    if (d.altitude > e.best_at.altitude) e.best = t, e.best_at = d;
  }
  if (e.best_at.altitude < kRadiantHeight) return;
  const Moon m = moon(place, e.best);
  e.moon_lit = m.at.altitude > 0 ? m.lit : 0;
  out.push_back(e);
}

void add_solar(const EclipseRow &row, const Place &place, std::vector<Event> &out) {
  const MoonFix fix = fix_moon(row.greatest, row.elongation, row.latitude, row.distance_km);
  Event e;
  e.kind = Event::Kind::solar;
  e.name = "eclipse of the sun";
  bool seen = false;
  constexpr double kStep = 120;
  for (double t = row.greatest - 4 * 3600; t <= row.greatest + 4 * 3600; t += kStep) {
    const Discs d = discs(place, t, fix);
    if (d.sun.altitude <= 0 || d.magnitude() <= 0) continue;
    if (!seen) e.starts = t;
    seen = true;
    e.ends = t;
    if (d.magnitude() > e.magnitude) {
      e.magnitude = d.magnitude();
      e.best = t;
      e.best_at = d.sun;
      e.seen = d.apart < d.moon_radius - d.sun_radius ? 'T' : d.apart < d.sun_radius - d.moon_radius ? 'A' : 'P';
    }
  }
  if (seen && e.magnitude >= kEclipseSeen) out.push_back(e);
}

void add_lunar(const EclipseRow &row, const Place &place, std::vector<Event> &out) {
  Event e;
  e.kind = Event::Kind::lunar;
  e.name = "eclipse of the moon";
  bool seen = false, total = false;
  const double half = row.partial_minutes * 30.0, whole = row.total_minutes * 30.0;
  for (double t = row.greatest - half; t <= row.greatest + half + 1; t += 60) {
    const Direction at = moon(place, t).at;
    if (at.altitude <= 0) continue;
    if (!seen) e.starts = t;
    seen = true;
    e.ends = t;
    if (std::abs(t - row.greatest) <= whole) total = true;
  }
  if (!seen || e.ends - e.starts < 600) return;  // ten minutes at least: the moon on the horizon is hard to see
  e.best = std::clamp(row.greatest, e.starts, e.ends);
  e.best_at = moon(place, e.best).at;
  e.seen = total ? 'T' : 'P';
  out.push_back(e);
}

}  // namespace

double shower_peak(const Shower &shower, double after) {
  double t = after + std::fmod(shower.longitude - sun_longitude(after) + 720, 360) / kSunPerDay * kDay;
  for (int i = 0; i < 4; i++) t += std::remainder(shower.longitude - sun_longitude(t), 360.0) / kSunPerDay * kDay;
  return t;
}

std::vector<Event> events(const Place &place, double from, double days) {
  const double until = from + days * kDay;
  std::vector<Event> out;
  out.reserve(48);  // room for every shower in two years and every eclipse; on the device, a block this big goes to PSRAM
  for (const Shower &s : kShowers)
    for (double peak = shower_peak(s, from - 2 * kDay); peak < until + 2 * kDay; peak = shower_peak(s, peak + 300 * kDay))
      add_shower(s, place, peak, out);
  for (const EclipseRow &row : kEclipses) {
    if (row.greatest < from - kDay || row.greatest > until + kDay) continue;
    if (row.solar) add_solar(row, place, out);
    else add_lunar(row, place, out);
  }
  std::erase_if(out, [&](const Event &e) { return e.ends <= from || e.starts >= until; });
  std::sort(out.begin(), out.end(), [](const Event &a, const Event &b) { return a.starts < b.starts; });
  return out;
}

}  // namespace sky
