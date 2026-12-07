// The sky's happenings: a space-station pass as Buddy shows it (plans/sky-plan.md, phase 1).
#pragma once
#include <optional>
#include <utility>
#include <vector>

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

// A made-up pass starting in 10 seconds and lasting a minute, so the whole thing can be seen on demand.
happening::Happening rehearsal(double now, std::optional<double> facing);

}  // namespace sky_show
