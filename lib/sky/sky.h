// Where the sun, the moon and the space station are in the sky over a place, worked out here so the place never has to
// leave the device (plans/sky-plan.md). Times are Unix seconds, UTC. Angles are degrees: altitude above the horizon,
// azimuth clockwise from north. No refraction: things near the horizon are about half a degree lower than they look.
#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "SGP4.h"

namespace sky {

struct Place {
  double lat = 0, lon = 0;  // degrees, north and east positive
  double height_m = 0;      // above sea level
};

struct Direction {
  double altitude = 0, azimuth = 0;
};

Direction sun(const Place &place, double unix);

struct Moon {
  Direction at;
  double age = 0;      // through the cycle: 0 new, 0.25 first quarter, 0.5 full, 0.75 last quarter
  double lit = 0;      // fraction of the disc lit, 0 to 1
};
Moon moon(const Place &place, double unix);

// The sun's and the moon's discs as seen from the place, for eclipses. `fix` corrects the moon's series, which is good to
// about 0.3°: the moon's longitude from the sun's and its latitude are moved by degrees, its distance scaled.
struct MoonFix {
  double elongation = 0, latitude = 0, distance = 1;
};
struct Discs {
  Direction sun, moon;
  double apart = 0;                         // degrees between their centres
  double sun_radius = 0, moon_radius = 0;  // degrees
  // How much of the sun's diameter the moon covers, 0 when they don't touch; 1 or more is total.
  double magnitude() const { return (sun_radius + moon_radius - apart) / (2 * sun_radius); }
};
Discs discs(const Place &place, double unix, const MoonFix &fix = {});
// The fix that puts the series' moon where a better ephemeris has it at `unix`, from the Earth's centre: its longitude
// from the sun's and its latitude (degrees, ecliptic of date), and its distance in km.
MoonFix fix_moon(double unix, double elongation, double latitude, double distance_km);

// The sun's longitude on the ecliptic, in degrees, referred to the equinox of J2000 as meteor showers' peaks are.
double sun_longitude(double unix);

// Where a star (or a meteor shower's radiant) is, from its right ascension and declination in degrees.
Direction star(const Place &place, double ra, double dec, double unix);

// "new", "waxing crescent", "first quarter", "waxing gibbous", "full", "waning gibbous", "last quarter", "waning crescent".
std::string_view moon_name(double age);

struct Look;

// A satellite's orbit, from a two-line element set (TLE).
class Orbit {
 public:
  // Lines 1 and 2 of a TLE, with or without the name line before them. None if they don't read as a TLE.
  static std::optional<Orbit> parse(std::string_view tle);
  double epoch() const { return epoch_; }  // when the elements were measured
  std::string_view name() const { return name_; }

 private:
  friend std::optional<Look> look(const Orbit &, const Place &, double);
  elsetrec rec_{};
  double epoch_ = 0;
  std::string name_;
};

struct Look {
  Direction at;
  double range_km = 0;
  bool sunlit = false;  // the satellite itself is in sunlight, not in the Earth's shadow
};
// Where the satellite is from the place, or none if the orbit can't be worked out for that time.
std::optional<Look> look(const Orbit &orbit, const Place &place, double unix);

struct Pass {
  double rise = 0, peak = 0, set = 0;  // above the horizon from rise to set, highest at peak
  Direction rise_at, peak_at, set_at;
  // The part someone can see: the satellite at least 10° up and sunlit, and the sky dark (the sun 6° or more below the
  // horizon). Zero-length (visible_from == visible_until == 0) if there's none.
  double visible_from = 0, visible_until = 0;
  double visible_height = 0;  // the highest it gets while visible
  Direction visible_start_at;  // where to look first
  bool visible() const { return visible_until > visible_from; }
};
// Passes rising between `from` and `from + hours` hours (a pass already up at `from` is included from then).
std::vector<Pass> passes(const Orbit &orbit, const Place &place, double from, double hours);

// The darkest the sky must be, and the lowest the satellite may be, for a pass to be seen.
constexpr double kDarkSun = -6, kVisibleHeight = 10;

// "N", "NNE", ... for an azimuth, in 16 points; words: "north", "north-northeast", ... ; eight: "N", "NE", ... .
std::string_view compass(double azimuth);
std::string_view compass_words(double azimuth);
std::string_view compass8(double azimuth);

}  // namespace sky
