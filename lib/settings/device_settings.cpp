#include "device_settings.h"

#include <algorithm>
#include <string_view>

namespace {

constexpr struct {
  const char *key;
  int Settings::*field;
  int min, max, step;
} kNumbers[] = {
    {"orientation", &Settings::orientation, 0, 270, 90},
    {"brightness", &Settings::brightness, 5, 100, 1},
    {"idle_minutes", &Settings::idle_minutes, 0, 1440, 1},
};

bool valid_name(std::string_view name) {
  return !name.empty() && name.size() <= 32 && name.front() != '-' && name.back() != '-' &&
         std::all_of(name.begin(), name.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'; });
}

}  // namespace

std::optional<Problem> read_settings(JsonObjectConst in, Settings &settings) {
  Settings next = settings;
  for (const JsonPairConst pair : in) {
    const std::string key = pair.key().c_str(), text = pair.value() | "";
    if (key == "name") {
      if (!valid_name(text)) return Problem{key, "must be 1 to 32 lowercase letters, digits or hyphens, with no hyphen at either end"};
      next.name = text;
    } else if (key == "default_character") {
      next.default_character = text;
    } else {
      const auto number = std::find_if(std::begin(kNumbers), std::end(kNumbers), [&](const auto &n) { return key == n.key; });
      if (number == std::end(kNumbers)) return Problem{key, "is not a setting"};
      const int value = pair.value() | -1;
      if (!pair.value().is<int>() || value < number->min || value > number->max || value % number->step != 0)
        return Problem{key, number->step > 1 ? "must be 0, 90, 180 or 270"
                                             : "must be a whole number from " + std::to_string(number->min) + " to " + std::to_string(number->max)};
      next.*number->field = value;
    }
  }
  settings = next;
  return {};
}

void write_settings(const Settings &settings, JsonObject out) {
  out["name"] = settings.name;
  out["default_character"] = settings.default_character;
  for (const auto &n : kNumbers) out[n.key] = settings.*n.field;
}
