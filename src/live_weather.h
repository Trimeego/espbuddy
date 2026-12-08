// Fetches the weather from Open-Meteo every 15 minutes for the place in the settings, and keeps the clock right while it does.
// With live weather off, the device reaches nothing on the internet.
#pragma once
#include <ArduinoJson.h>

#include <optional>

#include "device_settings.h"

namespace live_weather {

// Call once Wi-Fi has started.
void start();

// Call whenever the settings change. A new place or new units fetch again at once.
void configure(const Settings &settings);

// The sky's cloud cover, 0 to 1, from a reading less than an hour old; none without one.
std::optional<float> clouds();

// For GET /api/weather: seconds since the last reading, a few words about it, and the last problem.
void write(JsonObject out);

}  // namespace live_weather
