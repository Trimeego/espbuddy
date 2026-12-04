#include "settings.h"

#include "saved.h"
#include "stage.h"
#include "wifi.h"

namespace {

constexpr char kKey[] = "settings";

}  // namespace

Settings load_settings() {
  Settings settings;
  JsonDocument doc;
  if (!deserializeJson(doc, saved::get(kKey))) read_settings(doc.as<JsonObjectConst>(), settings);
  return settings;
}

bool save_settings(const Settings &settings) {
  JsonDocument doc;
  write_settings(settings, doc.to<JsonObject>());
  std::string text;
  serializeJson(doc, text);
  return saved::set(kKey, text);
}

void apply_settings(const Settings &settings) {
  stage::set_brightness(settings.brightness);
  stage::with_director([&](Director &d, double) { d.set_idle(settings.idle_minutes * 60.0); });
  stage::set_orientation(settings.orientation);
  wifi::set_name(settings.name);
}
