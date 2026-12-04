// What people chose for this device. Kept through restarts and firmware updates.
#pragma once
#include <string>

struct Settings {
  std::string default_character = "classic_bot";  // shown at startup
};

Settings load_settings();
bool save_settings(const Settings &settings);
