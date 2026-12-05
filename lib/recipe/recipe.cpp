#include "recipe.h"

#include <algorithm>
#include <cstdio>
#include <string_view>

#include "names.h"

using namespace face;

namespace {

bool read_color(std::string_view text, Color &out) {
  if (text.size() != 7 || text[0] != '#') return false;
  uint32_t value = 0;
  for (const char c : text.substr(1)) {
    const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    if (digit < 0) return false;
    value = value << 4 | static_cast<uint32_t>(digit);
  }
  out = {static_cast<uint8_t>(value >> 16), static_cast<uint8_t>(value >> 8), static_cast<uint8_t>(value)};
  return true;
}

// The numbers of a layout or personality.
template <typename T, size_t N>
bool read_field(const Field<T> (&fields)[N], std::string_view key, JsonVariantConst value, const std::string &path, T &out,
                std::vector<Problem> &problems) {
  for (const auto &f : fields)
    if (key == f.name) {
      double number;
      if (read_number(value, path, static_cast<double>(f.min), static_cast<double>(f.max), number, problems))
        out.*f.field = static_cast<float>(number);
      return true;
    }
  return false;
}

}  // namespace

bool read_number(JsonVariantConst value, const std::string &field, double min, double max, double &out,
                 std::vector<Problem> &problems) {
  if (!value.is<double>()) {
    problems.push_back({field, "must be a number"});
    return false;
  }
  const double number = value.as<double>();
  out = std::clamp(number, min, max);
  if (out != number) {
    char range[64];
    std::snprintf(range, sizeof range, "must be from %g to %g", min, max);
    problems.push_back({field, range});
  }
  return true;
}

void read_recipe(JsonObjectConst in, Character &character, std::vector<Problem> &problems) {
  for (const char *section : {"parts", "layout", "palette", "personality"}) {
    const JsonVariantConst values = in[section];
    if (values.isNull()) continue;
    if (!values.is<JsonObjectConst>()) {
      problems.push_back({section, "must be an object"});
      continue;
    }
    const std::string_view name = section;
    for (const JsonPairConst pair : values.as<JsonObjectConst>()) {
      const std::string key = pair.key().c_str(), path = std::string(section) + "." + key;
      const JsonVariantConst value = pair.value();
      const std::string text = value.is<const char *>() ? value.as<const char *>() : "";
      bool known = false;
      if (name == "parts") {
        known = key == "highlight" || key == "eye" || key == "pupil" || key == "brow" || key == "mouth" || key == "cheeks" || key == "plate" || key == "flair";
        if (known && !set_part(character.parts, key, text)) problems.push_back({path, "is not a part this device has"});
      } else if (name == "layout" && key == "mono") {
        known = true;
        if (value.is<bool>()) character.layout.mono = value.as<bool>();
        else problems.push_back({path, "must be true or false"});
      } else if (name == "layout") {
        known = read_field(kLayoutFields, key, value, path, character.layout, problems);
      } else if (name == "personality") {
        known = read_field(kPersonalityFields, key, value, path, character.personality, problems);
      } else {
        for (const PaletteField &f : kPaletteFields)
          if (key == f.name) {
            known = true;
            if (!read_color(text, character.palette.*f.field)) problems.push_back({path, "must be a color like #3ee6c4"});
          }
      }
      if (!known) problems.push_back({path, "is not a known field", true});
    }
  }
}

void write_recipe(const Character &c, JsonObject out) {
  const JsonObject parts = out["parts"].to<JsonObject>();
  parts["eye"] = kEyeNames[static_cast<int>(c.parts.eye)];
  parts["pupil"] = kPupilNames[static_cast<int>(c.parts.pupil)];
  parts["brow"] = kBrowNames[static_cast<int>(c.parts.brow)];
  parts["mouth"] = kMouthNames[static_cast<int>(c.parts.mouth)];
  parts["cheeks"] = kCheeksNames[static_cast<int>(c.parts.cheeks)];
  parts["plate"] = kPlateNames[static_cast<int>(c.parts.plate)];
  parts["flair"] = kFlairNames[static_cast<int>(c.parts.flair)];
  parts["highlight"] = c.parts.highlight ? "on" : "off";
  const JsonObject layout = out["layout"].to<JsonObject>();
  for (const auto &f : kLayoutFields) layout[f.name] = c.layout.*f.field;
  layout["mono"] = c.layout.mono;
  const JsonObject palette = out["palette"].to<JsonObject>();
  for (const PaletteField &f : kPaletteFields) {
    const Color color = c.palette.*f.field;
    char text[8];
    std::snprintf(text, sizeof text, "#%02x%02x%02x", color.r, color.g, color.b);
    palette[f.name] = text;
  }
  const JsonObject personality = out["personality"].to<JsonObject>();
  for (const auto &f : kPersonalityFields) personality[f.name] = c.personality.*f.field;
}
