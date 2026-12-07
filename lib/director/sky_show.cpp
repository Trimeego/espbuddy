#include "sky_show.h"

#include <algorithm>
#include <cmath>

namespace sky_show {

namespace {
constexpr double kRad = 3.14159265358979323846 / 180;
}

happening::Point gaze_for(sky::Direction at, std::optional<double> facing) {
  const double height = std::clamp(at.altitude, 0.0, 90.0);
  happening::Point p;
  p.y = static_cast<float>(-(0.15 + 0.85 * height / 90));
  // Someone looking at the screen faces the opposite way to it; what is to their right shows on the screen's right.
  if (facing) p.x = static_cast<float>(std::sin((at.azimuth - (*facing + 180)) * kRad) * std::cos(height * kRad));
  p.words = where_words(at);
  return p;
}

std::string where_words(sky::Direction at) {
  if (at.altitude >= 80) return "overhead";
  const char *height = at.altitude < 25 ? "low" : at.altitude < 55 ? "halfway up" : "high";
  return std::string(sky::compass_words(at.azimuth)) + ", " + height;
}

std::vector<std::pair<double, sky::Direction>> track_of(const sky::Orbit &orbit, const sky::Place &place, const sky::Pass &pass) {
  std::vector<std::pair<double, sky::Direction>> out;
  for (double t = pass.visible_from; t < pass.visible_until + kTrackStep; t += kTrackStep) {
    const double at = std::min(t, pass.visible_until);
    if (const auto l = sky::look(orbit, place, at)) out.push_back({at, l->at});
  }
  return out;
}

happening::Happening pass(const sky::Pass &pass, const std::vector<std::pair<double, sky::Direction>> &track,
                          std::optional<double> facing, bool cloudy, bool wakes) {
  happening::Happening h;
  h.id = "sky:iss";
  h.caller = "Sky";
  h.priority = kPriority;
  h.starts = pass.visible_from;
  h.ends = pass.visible_until;
  h.lead = kLead;
  h.wakes = wakes;
  h.over_programs = true;  // a few minutes, a few times a week: agents' faces wait (never help or error)
  h.catch_up = false;      // "Did you see it?" means nothing to someone who missed it
  for (const auto &[at, direction] : track) {
    happening::Point p = gaze_for(direction, facing);
    p.at = at;
    h.track.push_back(std::move(p));
  }
  if (cloudy) {
    h.before = {"disappointed", .5f, std::nullopt, "Space station in {until}, but it's cloudy"};
    h.during = {"disappointed", .5f, face::Gesture::sigh, "Space station up there, behind the clouds"};
    h.linger = 0;
    return h;
  }
  h.before = {"eager", .6f, face::Gesture::glance_left, "Space station in {until}"};
  h.during = {"curious", .85f, face::Gesture::startle, "Space station! {where} · {left}"};
  h.after = {"happy", .6f, face::Gesture::nod, "Did you see it?"};
  h.linger = kLinger;
  return h;
}

happening::Happening rehearsal(double now, std::optional<double> facing) {
  sky::Pass p;
  p.visible_from = now + 10;
  p.visible_until = now + 70;
  std::vector<std::pair<double, sky::Direction>> track;
  for (double t = 0; t <= 60; t += kTrackStep)  // from the west-northwest, high in the south-southwest, to the southeast
    track.push_back({p.visible_from + t, {12 + 53 * std::sin(t / 60 * 3.14159265358979323846), 292 - 157 * t / 60}});
  happening::Happening h = pass(p, track, facing, false, true);
  h.id = "sky:rehearsal";
  h.lead = 10;
  h.before.caption = "Rehearsal: space station in {until}";
  return h;
}

}  // namespace sky_show
