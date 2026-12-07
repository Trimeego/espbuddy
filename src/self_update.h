// Finds, downloads and installs new releases by itself (plans/self-update-plan.md). Checks GitHub about once a day,
// sending nothing but its version; installs at night while nobody uses the display, unless automatic updates are off.
// Every image must be signed with the maker's key (docs/decisions/0007-signed-updates.md).
#pragma once
#include <ArduinoJson.h>

#include <string>

#include "device_settings.h"

namespace self_update {

// Call once Wi-Fi and the stage have started.
void start();
// Call whenever the settings change.
void configure(const Settings &settings);
// For GET /api/update.
void write(JsonObject out);
// Checks now, and waits up to `wait_ms` for the answer. Returns whether the check finished in time.
bool check(int wait_ms);
// Starts installing the latest release now. Returns why it can't, or "" once it has started.
std::string install();

}  // namespace self_update
