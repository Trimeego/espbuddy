// What people chose for this device.
#pragma once
#include <ArduinoJson.h>

#include <optional>
#include <string>

#include "recipe.h"

struct Settings {
  std::string name = "espbuddy";                  // its address is <name>.local
  std::string default_character = "classic_bot";  // shown at startup
  int orientation = 180;                          // degrees; upright in the printed enclosure
  int brightness = 100;                           // percent
  int idle_minutes = 15;                          // before sleep; 0 for never
};

// Changes the settings that `in` names. On a problem, returns it and changes nothing.
std::optional<Problem> read_settings(JsonObjectConst in, Settings &settings);

void write_settings(const Settings &settings, JsonObject out);
