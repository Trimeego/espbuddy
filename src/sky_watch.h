// Watches the sky over the weather place (plans/sky-plan.md, phase 2): fetches the space station's orbit from CelesTrak
// about once a day, finds its passes, and hands the next one worth seeing to the director as a happening. The place never
// leaves the device. Off, it reaches nothing on the internet.
#pragma once
#include <ArduinoJson.h>

#include "device_settings.h"

namespace sky_watch {

// Call once Wi-Fi has started.
void start();

// Call whenever the settings change.
void configure(const Settings &settings);

// For GET /api/sky and the MCP tool get_sky: the sun, the moon, the orbit's age, the next passes, and any problem.
void write(JsonObject out);

// Whether a pass Buddy will announce starts within `seconds`, so a night install can wait for it.
bool pass_soon(double seconds);

}  // namespace sky_watch
