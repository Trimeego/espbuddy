// The director, shared safely between the task that draws and the web server.
#pragma once
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "director.h"

namespace stage {

// Starts drawing, with the character called `id`. The display must be ready.
void start(const Characters &characters, std::string_view id);

// Lines to show under the face instead of the caption. None to go back to it.
void set_notice(const std::vector<std::string> &lines);

void set_orientation(int degrees);

// In percent. The backlight is dimmer than this while the face sleeps.
void set_brightness(int percent);

// Where a finger is on the panel, and another if there are two. None once they lift.
void touch(std::optional<face::Point> finger, std::optional<face::Point> second = {});

// Pictures drawn since startup.
uint32_t frames();

// Runs `work` while nothing else uses the director. Keep it short: the picture waits.
void with_director(const std::function<void(Director &, double now)> &work);

}  // namespace stage
