#include "sky.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace sky {
namespace {

constexpr double kPi = 3.14159265358979323846, kRad = kPi / 180, kDeg = 180 / kPi;
constexpr double kEarthKm = 6378.137, kFlattening = 1 / 298.257223563, kAuKm = 149597870.7;

struct Vec {
  double x, y, z;
  Vec operator-(const Vec &o) const { return {x - o.x, y - o.y, z - o.z}; }
  Vec operator*(double k) const { return {x * k, y * k, z * k}; }
  double dot(const Vec &o) const { return x * o.x + y * o.y + z * o.z; }
  double norm() const { return std::sqrt(dot(*this)); }
};

double julian(double unix) { return unix / 86400 + 2440587.5; }
double turn(double degrees) { return degrees - 360 * std::floor(degrees / 360); }

// Earth-fixed from Earth-centred inertial (true equator, mean equinox of date, which TEME and the series below share
// closely enough), by the Greenwich sidereal angle.
Vec fixed(const Vec &inertial, double unix) {
  const double theta = SGP4Funcs::gstime_SGP4(julian(unix));
  const double c = std::cos(theta), s = std::sin(theta);
  return {c * inertial.x + s * inertial.y, -s * inertial.x + c * inertial.y, inertial.z};
}

Vec observer(const Place &place) {
  const double lat = place.lat * kRad, lon = place.lon * kRad, e2 = kFlattening * (2 - kFlattening);
  const double n = kEarthKm / std::sqrt(1 - e2 * std::sin(lat) * std::sin(lat)), h = place.height_m / 1000;
  return {(n + h) * std::cos(lat) * std::cos(lon), (n + h) * std::cos(lat) * std::sin(lon), (n * (1 - e2) + h) * std::sin(lat)};
}

// The direction of an Earth-fixed point, from the place.
Direction toward(const Vec &target, const Place &place, double *range = nullptr) {
  const Vec rho = target - observer(place);
  const double lat = place.lat * kRad, lon = place.lon * kRad;
  const double south = std::sin(lat) * std::cos(lon) * rho.x + std::sin(lat) * std::sin(lon) * rho.y - std::cos(lat) * rho.z;
  const double east = -std::sin(lon) * rho.x + std::cos(lon) * rho.y;
  const double up = std::cos(lat) * std::cos(lon) * rho.x + std::cos(lat) * std::sin(lon) * rho.y + std::sin(lat) * rho.z;
  const double r = rho.norm();
  if (range) *range = r;
  return {std::asin(up / r) * kDeg, turn(std::atan2(east, -south) * kDeg)};
}

Vec equatorial(double longitude, double latitude, double distance, double obliquity) {
  const double l = longitude * kRad, b = latitude * kRad, e = obliquity * kRad;
  const double x = std::cos(b) * std::cos(l), y = std::cos(b) * std::sin(l), z = std::sin(b);
  return Vec{x, y * std::cos(e) - z * std::sin(e), y * std::sin(e) + z * std::cos(e)} * distance;
}

// The sun, by the Astronomical Almanac's low-precision formulae: about 0.01° from 1950 to 2050.
struct Ecliptic {
  double longitude, latitude, distance_km, obliquity;
};
Ecliptic sun_ecliptic(double unix) {
  const double n = julian(unix) - 2451545.0;
  const double mean = turn(280.460 + 0.9856474 * n), g = turn(357.528 + 0.9856003 * n) * kRad;
  return {turn(mean + 1.915 * std::sin(g) + 0.020 * std::sin(2 * g)), 0,
          (1.00014 - 0.01671 * std::cos(g) - 0.00014 * std::cos(2 * g)) * kAuKm, 23.439 - 0.0000004 * n};
}

// The moon, by the Almanac's low-precision series: about 0.3° in direction, and its distance from the parallax.
Ecliptic moon_ecliptic(double unix) {
  const double t = (julian(unix) - 2451545.0) / 36525;
  auto s = [](double d) { return std::sin(turn(d) * kRad); };
  auto c = [](double d) { return std::cos(turn(d) * kRad); };
  const double longitude = 218.32 + 481267.881 * t + 6.29 * s(135.0 + 477198.87 * t) - 1.27 * s(259.3 - 413335.36 * t) +
                           0.66 * s(235.7 + 890534.22 * t) + 0.21 * s(269.9 + 954397.74 * t) -
                           0.19 * s(357.5 + 35999.05 * t) - 0.11 * s(186.5 + 966404.03 * t);
  const double latitude = 5.13 * s(93.3 + 483202.02 * t) + 0.28 * s(228.2 + 960400.89 * t) -
                          0.28 * s(318.3 + 6003.15 * t) - 0.17 * s(217.6 - 407332.21 * t);
  const double parallax = 0.9508 + 0.0518 * c(135.0 + 477198.87 * t) + 0.0095 * c(259.3 - 413335.36 * t) +
                          0.0078 * c(235.7 + 890534.22 * t) + 0.0028 * c(269.9 + 954397.74 * t);
  const double n = julian(unix) - 2451545.0;
  return {turn(longitude), latitude, kEarthKm / std::sin(parallax * kRad), 23.439 - 0.0000004 * n};
}

Vec inertial(const Ecliptic &e) { return equatorial(e.longitude, e.latitude, e.distance_km, e.obliquity); }

}  // namespace

Direction sun(const Place &place, double unix) { return toward(fixed(inertial(sun_ecliptic(unix)), unix), place); }

Moon moon(const Place &place, double unix) {
  const Ecliptic m = moon_ecliptic(unix), s = sun_ecliptic(unix);
  Moon out;
  out.at = toward(fixed(inertial(m), unix), place);
  out.age = turn(m.longitude - s.longitude) / 360;
  const double elongation = std::acos(std::cos(m.latitude * kRad) * std::cos((m.longitude - s.longitude) * kRad));
  out.lit = (1 - std::cos(elongation)) / 2;
  return out;
}

Discs discs(const Place &place, double unix, const MoonFix &fix) {
  Ecliptic m = moon_ecliptic(unix);
  const Ecliptic s = sun_ecliptic(unix);
  m.longitude += fix.elongation;
  m.latitude += fix.latitude;
  m.distance_km *= fix.distance;
  Discs d;
  double sun_km = 0, moon_km = 0;
  d.sun = toward(fixed(inertial(s), unix), place, &sun_km);
  d.moon = toward(fixed(inertial(m), unix), place, &moon_km);
  const double a1 = d.sun.altitude * kRad, a2 = d.moon.altitude * kRad, dz = (d.sun.azimuth - d.moon.azimuth) * kRad;
  d.apart = std::acos(std::clamp(std::sin(a1) * std::sin(a2) + std::cos(a1) * std::cos(a2) * std::cos(dz), -1.0, 1.0)) * kDeg;
  d.sun_radius = std::asin(696000 / sun_km) * kDeg;
  d.moon_radius = std::asin(1737.4 / moon_km) * kDeg;
  return d;
}

MoonFix fix_moon(double unix, double elongation, double latitude, double distance_km) {
  const Ecliptic m = moon_ecliptic(unix), s = sun_ecliptic(unix);
  return {std::remainder(elongation - (m.longitude - s.longitude), 360.0), latitude - m.latitude, distance_km / m.distance_km};
}

double sun_longitude(double unix) {
  const double centuries = (julian(unix) - 2451545.0) / 36525;
  return turn(sun_ecliptic(unix).longitude - 1.3972 * centuries);  // precession back to J2000
}

Direction star(const Place &place, double ra, double dec, double unix) {
  const double a = ra * kRad, d = dec * kRad, far = 1e12;
  return toward(fixed(Vec{std::cos(d) * std::cos(a), std::cos(d) * std::sin(a), std::sin(d)} * far, unix), place);
}

std::string_view moon_name(double age) {
  static constexpr std::string_view names[] = {"new", "waxing crescent", "first quarter", "waxing gibbous",
                                               "full", "waning gibbous", "last quarter", "waning crescent"};
  return names[static_cast<int>(std::floor(turn(age * 360) / 45 + 0.5)) % 8];
}

std::optional<Orbit> Orbit::parse(std::string_view tle) {
  std::vector<std::string_view> lines;
  for (size_t at = 0; at < tle.size();) {
    size_t end = tle.find('\n', at);
    if (end == std::string_view::npos) end = tle.size();
    std::string_view line = tle.substr(at, end - at);
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.remove_suffix(1);
    if (!line.empty()) lines.push_back(line);
    at = end + 1;
  }
  for (size_t i = 0; i + 1 < lines.size(); ++i) {
    const std::string_view one = lines[i], two = lines[i + 1];
    if (one.size() < 69 || two.size() < 69 || one.substr(0, 2) != "1 " || two.substr(0, 2) != "2 ") continue;
    if (one.substr(2, 5) != two.substr(2, 5)) return std::nullopt;  // two different satellites
    for (std::string_view line : {one, two}) {
      int sum = 0;
      for (char ch : line.substr(0, 68)) sum += ch == '-' ? 1 : (ch >= '0' && ch <= '9') ? ch - '0' : 0;
      if (line[68] != '0' + sum % 10) return std::nullopt;
    }
    Orbit orbit;
    char a[130] = {}, b[130] = {};
    std::memcpy(a, one.data(), 69);
    std::memcpy(b, two.data(), 69);
    double start, stop, step;
    SGP4Funcs::twoline2rv(a, b, 'c', 'e', 'i', wgs72, start, stop, step, orbit.rec_);
    if (orbit.rec_.error) return std::nullopt;
    orbit.epoch_ = (orbit.rec_.jdsatepoch - 2440587.5) * 86400 + orbit.rec_.jdsatepochF * 86400;
    if (i > 0) {
      std::string_view name = lines[i - 1];
      if (name.substr(0, 2) == "0 ") name.remove_prefix(2);
      orbit.name_ = std::string(name);
    }
    return orbit;
  }
  return std::nullopt;
}

std::optional<Look> look(const Orbit &orbit, const Place &place, double unix) {
  elsetrec rec = orbit.rec_;  // sgp4 writes into it
  double r[3], v[3];
  if (!SGP4Funcs::sgp4(rec, (unix - orbit.epoch_) / 60, r, v)) return std::nullopt;
  const Vec at{r[0], r[1], r[2]};
  Look out;
  out.at = toward(fixed(at, unix), place, &out.range_km);
  // In sunlight unless behind the Earth, in its cylindrical shadow.
  const Vec sun = inertial(sun_ecliptic(unix)), toward_sun = sun * (1 / sun.norm());
  const double along = at.dot(toward_sun);
  out.sunlit = along > 0 || (at - toward_sun * along).norm() > kEarthKm;
  return out;
}

std::vector<Pass> passes(const Orbit &orbit, const Place &place, double from, double hours) {
  auto height = [&](double t) {
    const auto l = look(orbit, place, t);
    return l ? l->at.altitude : -90.0;
  };
  // The time between a and b (where the height's sign differs) that it crosses the horizon, to a second.
  auto crossing = [&](double a, double b) {
    const bool rising = height(a) < 0;
    while (b - a > 1) {
      const double m = (a + b) / 2;
      ((height(m) < 0) == rising ? a : b) = m;
    }
    return (a + b) / 2;
  };
  auto at = [&](double t) { return look(orbit, place, t).value_or(Look{}).at; };
  auto seen = [&](double t, double *up = nullptr) {
    const auto l = look(orbit, place, t);
    if (up && l) *up = l->at.altitude;
    return l && l->sunlit && l->at.altitude >= kVisibleHeight && sun(place, t).altitude <= kDarkSun;
  };

  std::vector<Pass> out;
  constexpr double kStep = 30;  // the station is above the horizon for at least a few minutes, so 30 s finds every pass
  const double until = from + hours * 3600;
  double t = from, h = height(t);
  std::optional<double> rose = h >= 0 ? std::optional(from) : std::nullopt;
  while (t < until || (rose && t < until + 86400)) {  // a pass that started in time is followed to its end
    const double next = t + kStep, hn = height(next);
    if (!rose && h < 0 && hn >= 0) rose = crossing(t, next);
    if (rose && hn < 0) {
      Pass p;
      p.rise = *rose;
      p.set = crossing(t, next);
      // The peak, by golden-section search: the height has one maximum in a pass.
      double a = p.rise, b = p.set;
      constexpr double kG = 0.6180339887498949;
      while (b - a > 1) {
        const double c = b - kG * (b - a), d = a + kG * (b - a);
        if (height(c) > height(d))
          b = d;
        else
          a = c;
      }
      p.peak = (a + b) / 2;
      p.rise_at = at(p.rise);
      p.peak_at = at(p.peak);
      p.set_at = at(p.set);
      // The visible part, sampled every 10 s, then sharpened to a second at each end.
      std::optional<double> first, last;
      for (double s = p.rise; s <= p.set; s += 10) {
        double up = 0;
        if (seen(s, &up)) {
          if (!first) first = s;
          last = s;
          p.visible_height = std::max(p.visible_height, up);
        }
      }
      if (first) {
        double a0 = std::max(p.rise, *first - 10), b0 = *first;
        while (b0 - a0 > 1) ((seen((a0 + b0) / 2) ? b0 : a0) = (a0 + b0) / 2);
        double a1 = *last, b1 = std::min(p.set, *last + 10);
        while (b1 - a1 > 1) ((seen((a1 + b1) / 2) ? a1 : b1) = (a1 + b1) / 2);
        p.visible_from = b0;
        p.visible_until = a1;
        double up = 0;
        if (p.visible_from <= p.peak && p.peak <= p.visible_until && seen(p.peak, &up)) p.visible_height = std::max(p.visible_height, up);
        p.visible_start_at = at(p.visible_from);
      }
      out.push_back(p);
      rose.reset();
      if (next >= until) break;
    }
    t = next;
    h = hn;
  }
  return out;
}

std::string_view compass(double azimuth) {
  static constexpr std::string_view points[] = {"N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE",
                                                "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW"};
  return points[static_cast<int>(std::floor(turn(azimuth) / 22.5 + 0.5)) % 16];
}

std::string_view compass_words(double azimuth) {
  static constexpr std::string_view points[] = {
      "north", "north-northeast", "northeast", "east-northeast", "east", "east-southeast", "southeast", "south-southeast",
      "south", "south-southwest", "southwest", "west-southwest", "west", "west-northwest", "northwest", "north-northwest"};
  return points[static_cast<int>(std::floor(turn(azimuth) / 22.5 + 0.5)) % 16];
}

std::string_view compass8(double azimuth) {
  static constexpr std::string_view points[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
  return points[static_cast<int>(std::floor(turn(azimuth) / 45 + 0.5)) % 8];
}

}  // namespace sky
