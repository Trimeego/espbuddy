// The sky's happenings: a space-station pass as Buddy shows it (plans/sky-plan.md, phase 1).
#pragma once
#include <optional>
#include <utility>
#include <vector>

#include "events.h"
#include "happening.h"
#include "sky.h"

namespace sky_show {

constexpr double kLead = 300, kLinger = 20, kTrackStep = 10;
constexpr int kPriority = 50;  // above games: a pass is short and rare

// Where Buddy's eyes go for something in the sky: up by its height, and left or right only if `facing`, the compass
// direction the screen faces, is known. For someone looking at the screen, its right is their right.
happening::Point gaze_for(sky::Direction at, std::optional<double> facing);

// "northwest, low", "south, halfway up", "overhead".
std::string where_words(sky::Direction at);

// The pass's visible part, every kTrackStep seconds.
std::vector<std::pair<double, sky::Direction>> track_of(const sky::Orbit &orbit, const sky::Place &place, const sky::Pass &pass);

// The happening for a visible pass: anticipation for kLead seconds, then looking where it is with directions in the
// caption, then "Did you see it?". Under a cloudy sky it is a short disappointment instead.
happening::Happening pass(const sky::Pass &pass, const std::vector<std::pair<double, sky::Direction>> &track,
                          std::optional<double> facing, bool cloudy, bool wakes);

// Where the resting eyes lean (plans/sky-plan.md, phase 4): a third of the way toward the sun while it is up, or the
// moon while it is up at night. None while neither is up.
std::optional<face::Point> lean(sky::Direction sun, const sky::Moon &moon, std::optional<double> facing);

// The evening of a full moon: the moon within half a day of full, up, and the sun down.
bool moonstruck(sky::Direction sun, const sky::Moon &moon);

// Sky events (sky::Event). Each shows twice under one id, kEventId: a short note the day before, at the same time of
// day, or at dusk the evening of an eclipse of the moon that comes later in the night; then the event itself: half an
// hour at dusk for a meteor shower, the whole eclipse for an eclipse, its gaze following the sun or the moon.
constexpr std::string_view kEventId = "sky:event";
constexpr int kEventPriority = 40;  // under a pass
constexpr double kEventLead = 600, kEventNote = 600, kMeteorEvening = 1800;
// When the note the day before shows, and whether it says "tonight" rather than "tomorrow".
struct Note {
  double at;
  bool tonight;
};
Note note_for(const sky::Event &event, const sky::Place &place);
happening::Happening event_note(const sky::Event &event, const Note &note);
// The track is where the eclipsed sun or moon is, from event_track; empty for a shower.
happening::Happening event(const sky::Event &event, const std::vector<happening::Point> &track, std::optional<double> facing,
                           bool cloudy, bool wakes);
std::vector<happening::Point> event_track(const sky::Event &event, const sky::Place &place, std::optional<double> facing);

// What is due at `now` among the events: a note, the event itself, or nothing; and the seconds until that changes.
struct Due {
  const sky::Event *event = nullptr;
  bool note = false;
  Note when{};
  double next = 0;
};
Due due(const std::vector<sky::Event> &events, const sky::Place &place, double now);

// A made-up event starting in 10 seconds and lasting a minute: "meteors", "moon" or "sun", with the id
// "sky:rehearsal:event". None for another word.
std::optional<happening::Happening> rehearse_event(std::string_view what, double now, std::optional<double> facing);

// A made-up pass starting in 10 seconds and lasting a minute, so the whole thing can be seen on demand.
happening::Happening rehearsal(double now, std::optional<double> facing);

}  // namespace sky_show
