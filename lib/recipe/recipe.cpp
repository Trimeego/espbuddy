#include "recipe.h"

#include <algorithm>
#include <cstdio>
#include <optional>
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

// The numbers of a layout, personality or sound.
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

// One weather reaction. Anything it leaves out is not set; null or {} sets nothing.
void read_reaction(JsonVariantConst value, const std::string &path, Reaction &out, std::vector<Problem> &problems) {
  Reaction r;
  if (!value.isNull() && !value.is<JsonObjectConst>()) {
    problems.push_back({path, "must be an object or null"});
    return;
  }
  const StateWord *word = nullptr;
  std::optional<double> intensity;
  for (const JsonPairConst pair : value.as<JsonObjectConst>()) {
    const std::string key = pair.key().c_str(), at = path + "." + key;
    const JsonVariantConst v = pair.value();
    const std::string_view text = v.is<const char *>() ? v.as<const char *>() : "";
    if (key == "state") {
      if (!(word = find_state(text))) problems.push_back({at, "is not a state or alias"});
    } else if (key == "intensity") {
      double number;
      if (read_number(v, at, 0, 1, number, problems)) intensity = number;
    } else if (key == "fx") {
      if (!pick(kFxNames, text, r.fx)) problems.push_back({at, "is not an effect"});
    } else if (key == "motion" || key == "gesture") {
      int8_t &field = key == "motion" ? r.motion : r.gesture;
      const bool found = text == "none" ? (field = -1, true) : key == "motion" ? pick(kMotionNames, text, field) : pick(kGestureNames, text, field);
      if (!found) problems.push_back({at, key == "motion" ? "is not a motion" : "is not a gesture"});
    } else if (key == "gaze") {
      double x, y;
      if (!v.is<JsonObjectConst>() || !read_number(v["x"], at + ".x", -1, 1, x, problems) || !read_number(v["y"], at + ".y", -1, 1, y, problems)) {
        if (!v.is<JsonObjectConst>()) problems.push_back({at, "must be like {\"x\": 0, \"y\": -0.8}"});
      } else {
        r.gazes = true;
        r.gaze_x = static_cast<float>(x), r.gaze_y = static_cast<float>(y);
      }
    } else {
      problems.push_back({at, "is not a known field", true});
    }
  }
  if (word) {
    r.state = static_cast<int8_t>(word->state);
    r.intensity = static_cast<float>(intensity.value_or(word->intensity >= 0 ? static_cast<double>(word->intensity) : .7));
  }
  out = r;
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
  for (const char *section : {"parts", "layout", "palette", "personality", "sound", "weather"}) {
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
        known = std::find(std::begin(kPartNames), std::end(kPartNames), key) != std::end(kPartNames);
        if (known && !set_part(character.parts, key, text)) problems.push_back({path, "is not a part this device has"});
      } else if (name == "layout" && key == "mono") {
        known = true;
        if (value.is<bool>()) character.layout.mono = value.as<bool>();
        else problems.push_back({path, "must be true or false"});
      } else if (name == "layout") {
        known = read_field(kLayoutFields, key, value, path, character.layout, problems);
      } else if (name == "weather") {
        Condition condition;
        known = pick(kConditionNames, key, condition);
        if (known) read_reaction(value, path, character.weather.reactions[static_cast<int>(condition)], problems);
      } else if (name == "personality") {
        known = read_field(kPersonalityFields, key, value, path, character.personality, problems);
      } else if (name == "sound") {
        known = read_field(kSoundFields, key, value, path, character.sound, problems);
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
  parts["beard"] = kBeardNames[static_cast<int>(c.parts.beard)];
  parts["nose"] = kNoseNames[static_cast<int>(c.parts.nose)];
  parts["sun"] = kSunNames[static_cast<int>(c.parts.sun)];
  parts["moon"] = kMoonNames[static_cast<int>(c.parts.moon)];
  parts["cloud"] = kCloudNames[static_cast<int>(c.parts.cloud)];
  parts["fog"] = kFogNames[static_cast<int>(c.parts.fog)];
  parts["wind"] = kWindNames[static_cast<int>(c.parts.wind)];
  parts["rain"] = kRainNames[static_cast<int>(c.parts.rain)];
  parts["snow"] = kSnowNames[static_cast<int>(c.parts.snow)];
  parts["lightning"] = kLightningNames[static_cast<int>(c.parts.lightning)];
  parts["readout"] = kReadoutNames[static_cast<int>(c.parts.readout)];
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
  const JsonObject voice = out["sound"].to<JsonObject>();
  for (const auto &f : kSoundFields) voice[f.name] = c.sound.*f.field;
  const JsonObject weather = out["weather"].to<JsonObject>();
  for (int i = 0; i < kConditions; i++) {
    const Reaction &r = c.weather.reactions[i];
    const JsonObject reaction = weather[kConditionNames[i]].to<JsonObject>();
    if (r.state >= 0) {
      reaction["state"] = kStateNames[r.state];
      reaction["intensity"] = r.intensity;
    }
    if (r.fx != Fx::none) reaction["fx"] = kFxNames[static_cast<int>(r.fx)];
    if (r.motion >= 0) reaction["motion"] = kMotionNames[r.motion];
    if (r.gesture >= 0) reaction["gesture"] = kGestureNames[r.gesture];
    if (r.gazes) {
      const JsonObject gaze = reaction["gaze"].to<JsonObject>();
      gaze["x"] = r.gaze_x;
      gaze["y"] = r.gaze_y;
    }
  }
}
