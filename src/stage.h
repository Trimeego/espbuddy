// The director, shared safely between the task that draws and the web server.
#pragma once
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "director.h"
#include "first_run.h"
#include "weather.h"

namespace stage {

// Starts drawing, with the character called `id`. The display must be ready. Unless `set_up`, the first run walks
// the owner through setup. `parked`: dozing from the start, as a device packed for shipping, so nothing shows.
void start(const Characters &characters, std::string_view id, bool set_up, bool parked);

// What the network is doing, for the first run.
void set_setup(const Setup &setup);
// Whether the first run is in progress.
bool first_run();

// For a doze: stops drawing, with the backlight off, and returns once nothing draws.
void pause();
// After the panel starts again: draws whole pictures again, opens the eyes, and picks up the first run where it was.
void resume();

// Lines to show under the face instead of the caption. None to go back to it.
void set_notice(const std::vector<std::string> &lines);

void set_orientation(int degrees);

// In percent. The backlight is dimmer than this while the face sleeps.
void set_brightness(int percent);
// Whether a time zone is set, so the local time means something to buddy mode.
void set_zone_known(bool known);

// Where a finger is on the panel, and another if there are two. None once they lift.
void touch(std::optional<face::Point> finger, std::optional<face::Point> second = {});

// The latest live weather, or none to forget it. A reading over 2 hours old is not shown.
void set_weather(std::optional<weather::Reading> reading);
// Whether characters react to live weather, and at what temperatures and wind. In the reading's units.
void set_weather_rules(bool reactions, weather::Limits limits, float windy);
// Where the device is, for where the moon is; none without a place.
void set_place(std::optional<weather::Place> place);
// Weather from a caller for `seconds`, in place of the live weather. Characters react to it even if reactions are off.
// None goes back to the live weather.
void set_manual_weather(std::optional<face::Sky> sky, double seconds = 0);
// For GET /api/weather: whether the sky is known, the sky, its conditions, and whether a reaction shows.
void write_weather(JsonObject out);

// Pictures drawn since startup.
uint32_t frames();

// Runs `work` while nothing else uses the director. Keep it short: the picture waits.
void with_director(const std::function<void(Director &, double now)> &work);

}  // namespace stage
