#include "stage.h"

#include <algorithm>
#include <atomic>
#include <ctime>
#include <mutex>

#include "esp_attr.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "panel.h"
#include "screen.h"

namespace stage {
namespace {

std::mutex lock;
Director *director;
std::vector<std::string> notice;
std::atomic<int> quarter_turns, brightness;
std::atomic<bool> zone_known;
std::atomic<uint32_t> drawn;
DRAM_ATTR face::Canvas canvas;
struct {
  std::optional<weather::Reading> reading;
  bool reactions = true;
  weather::Limits limits;
  float windy = 20;
  std::optional<weather::Place> place;  // for where the moon is
  std::optional<face::Sky> manual;
  double manual_until = 0;
  bool announce = false;  // the manual weather is new, so its gestures play
} outside;

double now() { return static_cast<double>(esp_timer_get_time()) / 1e6; }

constexpr int64_t kStale = 2 * 60 * 60;

// The sky to draw now, and whether characters react to it. Call with the lock held.
std::optional<face::Sky> sky_now(double t, bool &reacts) {
  reacts = true;
  if (outside.manual && t >= outside.manual_until) outside.manual.reset();
  const time_t utc = std::time(nullptr);
  const bool live = outside.reading && utc > 1700000000 && utc - outside.reading->time < kStale;
  const bool clock = utc > 1700000000;  // set from the internet once the device is online
  face::Sky s;
  if (outside.manual) {
    s = *outside.manual;
    if (live) {
      const face::Sky real = weather::sky(*outside.reading, utc, outside.windy);
      if (s.day == real.day) s.sun = real.sun;  // where the sun really is
    }
  } else {
    if (!live) return {};
    reacts = outside.reactions;
    s = weather::sky(*outside.reading, utc, outside.windy);
  }
  if (clock) weather::add_moon(s, utc, outside.place);  // the real moon, in its phase
  return s;
}

void draw(void *) {
  constexpr int kAsleep = 10;
  int light = 0;
  screen::init();
  for (;;) {
    face::Pose pose;
    face::Character character;
    std::string caption;
    std::vector<std::string> lines;
    const double t = now();
    bool asleep, shut;
    std::optional<face::Sky> sky;
    // The local time for buddy mode's day, once the clock and the time zone are known.
    int minute = -1;
    if (const time_t utc = std::time(nullptr); zone_known && utc > 1700000000) {
      tm local;
      localtime_r(&utc, &local);
      minute = local.tm_hour * 60 + local.tm_min;
    }
    {
      const std::lock_guard guard(lock);
      if (!notice.empty()) director->keep_awake(t);  // people need to read it
      bool reacts;
      sky = sky_now(t, reacts);
      director->set_weather(sky && reacts ? std::optional(weather::conditions(*sky, outside.limits)) : std::nullopt, t, outside.announce);
      outside.announce = false;
      director->set_clock(minute);
      pose = director->step(t);
      asleep = director->asleep();
      shut = director->shut();
      character = director->character();
      caption = director->caption();
      lines = notice;
    }
    if (shut && light == 0) {  // nothing to see
      vTaskDelay(pdMS_TO_TICKS(33));
      continue;
    }
    if (lines.empty()) {
      face::draw(canvas, character, pose, t, quarter_turns, sky && !asleep ? &*sky : nullptr);
      face::draw_caption(canvas, character, caption);
    } else {
      face::draw_notice(canvas, character, pose, t, lines, quarter_turns);
    }
    screen::show(canvas);
    const int wanted = shut ? 0 : asleep ? std::min<int>(kAsleep, brightness) : brightness.load();
    if (light != wanted) panel::set_brightness(light += std::clamp(wanted - light, -2, 12));  // fades out slowly and in quickly
    drawn++;
  }
}

}  // namespace

void start(const Characters &characters, std::string_view id) {
  director = new Director(esp_random(), characters, id);
  xTaskCreatePinnedToCore(draw, "draw", 8192, nullptr, 5, nullptr, 1);
}

void set_notice(const std::vector<std::string> &lines) {
  const std::lock_guard guard(lock);
  notice = lines;
}

void set_brightness(int percent) { brightness = percent; }
void set_zone_known(bool known) { zone_known = known; }

void set_orientation(int degrees) { quarter_turns = degrees / 90; }

void touch(std::optional<face::Point> finger, std::optional<face::Point> second) {
  const std::lock_guard guard(lock);
  director->touch(finger, quarter_turns, now(), second);
}

void set_weather(std::optional<weather::Reading> reading) {
  const std::lock_guard guard(lock);
  outside.reading = reading;
}

void set_place(std::optional<weather::Place> place) {
  const std::lock_guard guard(lock);
  outside.place = place;
}

void set_weather_rules(bool reactions, weather::Limits limits, float windy) {
  const std::lock_guard guard(lock);
  outside.reactions = reactions, outside.limits = limits, outside.windy = windy;
}

void set_manual_weather(std::optional<face::Sky> sky, double seconds) {
  const std::lock_guard guard(lock);
  outside.manual = sky;
  outside.manual_until = now() + seconds;
  outside.announce = sky.has_value();
}

void write_weather(JsonObject out) {
  const std::lock_guard guard(lock);
  const double t = now();
  bool reacts;
  const std::optional<face::Sky> now_sky = sky_now(t, reacts);
  out["known"] = now_sky.has_value();
  out["manual_ms"] = outside.manual ? static_cast<int64_t>((outside.manual_until - t) * 1000) : 0;
  if (!now_sky) {
    out["sky"] = nullptr;
    out["conditions"].to<JsonArray>();
    out["reacting"] = false;
    return;
  }
  const face::Sky &s = *now_sky;
  JsonObject sky = out["sky"].to<JsonObject>();
  sky["day"] = s.day;
  sky["sun"] = s.sun;
  sky["clouds"] = s.clouds;
  sky["wind"] = s.wind;
  sky["fog"] = s.fog;
  sky["rain"] = s.rain;
  sky["snow"] = s.snow;
  sky["storm"] = s.storm;
  if (s.phase >= 0) {
    sky["phase"] = s.phase;
    sky["moon"] = s.moon;
    sky["south"] = s.south;
  }
  sky["temperature"] = s.temperature;
  sky["unit"] = std::string(1, s.unit);
  JsonArray conditions = out["conditions"].to<JsonArray>();
  const weather::Conditions c = weather::conditions(s, outside.limits);
  conditions.add(face::kConditionNames[static_cast<int>(c.sky)]);
  if (c.temperature) conditions.add(face::kConditionNames[static_cast<int>(*c.temperature)]);
  out["reacting"] = reacts && director->reacting();
}

uint32_t frames() { return drawn; }

void with_director(const std::function<void(Director &, double now)> &work) {
  const std::lock_guard guard(lock);
  work(*director, now());
}

}  // namespace stage
