#include "settings.h"

#include <cstdlib>
#include <ctime>

#include "game_watch.h"
#include "live_weather.h"
#include "self_update.h"
#include "sky_watch.h"
#include "saved.h"
#include "speaker.h"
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
  speaker::set_volume(settings.volume);
  stage::with_director([&](Director &d, double) {
    d.set_idle(settings.idle_minutes * 60.0);
    d.set_repeats_wake(settings.repeats_wake);
    d.set_sound(settings.sound, settings.sound_quiet);
    d.set_buddy(settings.buddy_mode ? std::optional(Director::Rhythm{settings.wake_time, settings.bedtime}) : std::nullopt);
  });
  stage::set_zone_known(!settings.time_zone.empty());
  stage::set_orientation(settings.orientation);
  wifi::set_name(settings.name);
  live_weather::configure(settings);
  self_update::configure(settings);
  sky_watch::configure(settings);
  game_watch::configure(settings);
  // Local time, for whatever needs it; the clock itself is set from the internet whenever the device is online.
  setenv("TZ", time_zone_rule(settings.time_zone) ?: "UTC0", 1);
  tzset();
}
