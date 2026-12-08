// Sky events worth marking (plans/sky-plan.md, phase 4): meteor showers' peaks and eclipses, each as seen from a place.
// Only events the place can see are given: a shower whose radiant climbs at least kRadiantHeight up in a dark sky, an
// eclipse of the sun with the sun up, an eclipse of the moon with the moon up during its partial phase.
#pragma once
#include <string_view>
#include <vector>

#include "sky.h"

namespace sky {

// A meteor shower, from the International Meteor Organization's 2027 calendar (Rendtel, table 5): the sun's longitude
// at its peak (J2000), so its peak can be found in any year, and its radiant.
struct Shower {
  std::string_view name, meteors;  // "Perseids", "Perseid"
  double longitude, ra, dec;
  int zhr;  // meteors an hour at the peak, under a perfect sky with the radiant overhead
};
extern const Shower kShowers[7];

// The first peak of the shower at or after `after`.
double shower_peak(const Shower &shower, double after);

constexpr double kRadiantHeight = 20;
constexpr double kEclipseSeen = .05;  // of the sun's diameter covered: less isn't noticed

struct Event {
  enum class Kind { meteors, solar, lunar };
  Kind kind = Kind::meteors;
  std::string_view name;  // the shower's ("Perseids"), "eclipse of the sun" or "eclipse of the moon"
  std::string_view meteors;  // for a shower: "Perseid"
  // What the place sees: for a shower the dark night around its peak, for an eclipse the part with the sun or moon up.
  double starts = 0, ends = 0;
  double best = 0;     // the shower's radiant highest in that night, or the most eclipse seen
  Direction best_at;   // the radiant, sun or moon then
  char seen = 'P';     // for an eclipse: 'T' total, 'A' annular, 'P' partial, as seen from the place
  double magnitude = 0;  // for an eclipse of the sun: how much of its diameter the moon covers at best
  double moon_lit = 0;   // for a shower: how lit the moon is if it is up at best, else 0
  int zhr = 0;
};

// The events seen from the place that end after `from` and start before `from + days` days, in order of starting.
// Eclipses are known from 2027 through 2031.
std::vector<Event> events(const Place &place, double from, double days);

}  // namespace sky
