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

std::optional<face::Point> lean(sky::Direction sun, const sky::Moon &moon, std::optional<double> facing) {
  const sky::Direction *toward = sun.altitude > 0 ? &sun : moon.at.altitude > 0 ? &moon.at : nullptr;
  if (!toward) return std::nullopt;
  const happening::Point p = gaze_for(*toward, facing);
  return face::Point{p.x / 3, p.y / 3};
}

bool moonstruck(sky::Direction sun, const sky::Moon &moon) {
  constexpr double kHalfDay = .5 / 29.53;
  return std::abs(moon.age - .5) < kHalfDay && moon.at.altitude > 0 && sun.altitude < 0;
}

Note note_for(const sky::Event &e, const sky::Place &place) {
  constexpr double kDay = 86400;
  if (e.kind == sky::Event::Kind::lunar && sky::sun(place, e.starts).altitude < sky::kDarkSun) {
    // Dusk before it, if that is well before it: the note says "tonight" while people are still up.
    double dusk = e.starts;
    while (dusk > e.starts - kDay / 2 && sky::sun(place, dusk - 600).altitude < sky::kDarkSun) dusk -= 600;
    if (e.starts - dusk >= 2 * 3600) return {dusk, true};
  }
  return {e.starts - kDay, false};
}

namespace {

std::string event_words(const sky::Event &e) {
  switch (e.kind) {
    case sky::Event::Kind::meteors: return "the " + std::string(e.meteors) + " meteor shower";
    case sky::Event::Kind::solar: return e.seen == 'T' ? "a total eclipse of the sun" : e.seen == 'A' ? "a ring eclipse of the sun" : "an eclipse of the sun";
    case sky::Event::Kind::lunar: return e.seen == 'T' ? "a total eclipse of the moon" : "an eclipse of the moon";
  }
  return "";
}

std::string capital(std::string s) {
  if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = static_cast<char>(s[0] - 'a' + 'A');
  return s;
}

// "Total eclipse of the moon", for a caption of its own.
std::string headline(const sky::Event &e) {
  std::string s = event_words(e);
  if (s.rfind("a ", 0) == 0) s.erase(0, 2);
  else if (s.rfind("an ", 0) == 0) s.erase(0, 3);
  return capital(s);
}

happening::Happening event_base(const sky::Event &e) {
  happening::Happening h;
  h.id = kEventId;
  h.caller = "Sky";
  h.priority = kEventPriority;
  h.catch_up = false;  // a sky event is now or never
  h.over_programs = true;  // rare: agents' faces wait, as for a pass (never help or error); decided 2026-12-08
  h.starts = e.starts;
  h.ends = e.ends;
  return h;
}

}  // namespace

happening::Happening event_note(const sky::Event &e, const Note &note) {
  happening::Happening h = event_base(e);
  h.starts = note.at;
  h.ends = note.at + kEventNote;
  const std::string what = event_words(e);
  std::string caption;
  if (e.kind == sky::Event::Kind::meteors) caption = "Tomorrow night: " + what;
  else if (e.kind == sky::Event::Kind::solar) caption = headline(e) + " this time tomorrow. Get eclipse glasses";  // 64 at most
  else if (note.tonight) caption = "Tonight, later: " + what;
  else caption = "This time tomorrow: " + what;
  h.during = {"curious", .55f, face::Gesture::glance_left, caption};
  return h;
}

std::vector<happening::Point> event_track(const sky::Event &e, const sky::Place &place, std::optional<double> facing) {
  std::vector<happening::Point> out;
  if (e.kind == sky::Event::Kind::meteors) return out;
  constexpr double kStep = 600;
  for (double t = e.starts; t < e.ends + kStep; t += kStep) {
    const double at = std::min(t, e.ends);
    const sky::Direction d = e.kind == sky::Event::Kind::solar ? sky::sun(place, at) : sky::moon(place, at).at;
    happening::Point p = gaze_for(d, facing);
    p.at = at;
    out.push_back(std::move(p));
  }
  return out;
}

happening::Happening event(const sky::Event &e, const std::vector<happening::Point> &track, std::optional<double> facing,
                           bool cloudy, bool wakes) {
  happening::Happening h = event_base(e);
  h.wakes = wakes;
  h.track = track;
  if (e.kind == sky::Event::Kind::meteors) {
    h.ends = e.starts + kMeteorEvening;
    happening::Point up = gaze_for(e.best_at, facing);  // where the radiant will be at its highest
    up.at = e.starts;
    up.words.clear();
    h.track = {up};
    if (cloudy) {
      h.during = {"disappointed", .5f, face::Gesture::sigh, capital(std::string(e.meteors)) + " meteors tonight, but it's cloudy"};
    } else {
      h.during = {"happy", .6f, face::Gesture::bounce,
                  capital(std::string(e.meteors)) + " meteors tonight" + (e.moon_lit > .5 ? ", though the moon is bright" : ", best before dawn")};
    }
    return h;
  }
  h.lead = kEventLead;
  const bool sun = e.kind == sky::Event::Kind::solar;
  const std::string title = headline(e);
  if (cloudy) {  // thin or broken cloud is just when people look at the sun: the warning stays
    h.before = {"disappointed", .5f, std::nullopt,
                sun ? "Eclipse of the sun in {until}, but cloudy. Glasses ready?" : title + " in {until}, but it's cloudy"};
    h.during = {"disappointed", .5f, face::Gesture::sigh,
                sun ? "Eclipse of the sun, behind clouds: look only through glasses" : title + ", behind the clouds"};
    return h;
  }
  // Never send anyone to look at the sun without protection.
  h.before = {"eager", .6f, face::Gesture::glance_left,
              sun ? "Eclipse of the sun in {until}. Eclipse glasses ready?" : title + " in {until}"};
  h.during = {"curious", .85f, face::Gesture::startle,
              sun ? "Eclipse of the sun: look only through eclipse glasses" : title + ": {where}"};
  h.after = {"happy", .6f, face::Gesture::nod, "Did you see it?"};
  h.linger = kLinger;
  return h;
}

Due due(const std::vector<sky::Event> &events, const sky::Place &place, double now) {
  Due d;
  d.next = 86400;
  for (const sky::Event &e : events) {
    const Note note = note_for(e, place);
    const double event_from = e.starts - kEventLead - 60;
    // An eclipse keeps its id through "Did you see it?".
    const double event_until = e.kind == sky::Event::Kind::meteors ? e.starts + kMeteorEvening : e.ends + kLinger + 5;
    if (now >= note.at - 60 && now < note.at + kEventNote) {
      d.event = &e, d.note = true, d.when = note;
      d.next = std::max(30.0, note.at + kEventNote - now + 5);
      return d;
    }
    if (now >= event_from && now < event_until) {
      d.event = &e;
      d.next = std::max(30.0, event_until - now + 5);
      return d;
    }
    if (note.at - 60 > now) d.next = std::min(d.next, note.at - 60 - now);
    if (event_from > now) d.next = std::min(d.next, event_from - now);
  }
  return d;
}

std::optional<happening::Happening> rehearse_event(std::string_view what, double now, std::optional<double> facing) {
  sky::Event e;
  e.starts = now + 10;
  e.ends = now + 70;
  if (what == "meteors") {
    e.kind = sky::Event::Kind::meteors;
    e.name = "Perseids";
    e.meteors = "Perseid";
    e.best_at = {60, 30};
  } else if (what == "moon" || what == "sun") {
    e.kind = what == "sun" ? sky::Event::Kind::solar : sky::Event::Kind::lunar;
    e.seen = 'T';
  } else {
    return std::nullopt;
  }
  std::vector<happening::Point> track;
  for (double t = 0; t <= 60; t += 30) {  // rising in the east-southeast
    happening::Point p = gaze_for({20 + t / 3, 110 + t}, facing);
    p.at = e.starts + t;
    track.push_back(std::move(p));
  }
  happening::Happening h = event(e, track, facing, false, true);
  h.id = "sky:rehearsal:event";
  h.ends = e.ends;
  h.over_programs = true;  // asked for, so it shows now, like a rehearsed pass
  if (h.lead > 0) h.lead = 10;
  if (!h.before.caption.empty()) h.before.caption = "Rehearsal: " + h.before.caption;
  else h.during.caption = "Rehearsal: " + h.during.caption;
  return h;
}

}  // namespace sky_show
