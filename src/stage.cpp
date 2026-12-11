#include "stage.h"

#include <algorithm>
#include <atomic>
#include <ctime>
#include <mutex>

#include "doze.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "panel.h"
#include "qr.h"
#include "saved.h"
#include "screen.h"
#include "speaker.h"

namespace stage {
namespace {

std::mutex lock;
Director *director;
std::vector<std::string> notice;
// The first run (docs/decisions/0005-first-run.md), and what the network is doing for it.
FirstRun *first;
Setup setup;
bool closing_to_doze = false;  // the first run waited long enough, so the eyes are closing
struct {
  double down = -1;  // when one finger went down, for taps
  bool two = false;
} tapping;
// Doze: the draw task stops at the top of its loop while `parking`, and says so with `parked`.
std::atomic<bool> parking;
SemaphoreHandle_t parked, resumed;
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
  bool doze_asked = false;
  std::optional<FirstRun::Card> card;
  std::vector<uint8_t> modules;  // of the card's code
  int module_count = 0;
  screen::init();
  for (;;) {
    if (parking) {
      panel::set_brightness(light = 0);
      xSemaphoreGive(parked);
      xSemaphoreTake(resumed, portMAX_DELAY);
      doze_asked = false;
      continue;
    }
    face::Pose pose;
    face::Character character;
    std::string caption;
    std::vector<std::string> lines;
    const double t = now();
    bool asleep, shut, muted, to_doze = false, finished = false;
    Director::Focus focus;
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
      {  // runs once more after it ends, for its last scene
        first->update(setup, t);
        if (const auto message = first->scene(t)) {
          JsonDocument doc;
          std::vector<Problem> warnings;
          deserializeJson(doc, *message);
          director->express(doc.as<JsonObjectConst>(), t, warnings);
        }
        finished = first->take_finished();
        if (closing_to_doze && !director->shut() && !first->wants_doze(t)) closing_to_doze = false;  // someone came
        if (first->wants_doze(t) && !closing_to_doze) {
          director->close_eyes(true, t);
          closing_to_doze = true;
        }
      }
      const auto wanted_card = first->card();
      if (wanted_card != card) card = wanted_card;
      if (first->active()) notice.clear();  // the duck explains, in place of the setup notice
      else if (!notice.empty()) director->keep_awake(t);  // people need to read it
      bool reacts;
      sky = sky_now(t, reacts);
      director->set_weather(sky && reacts ? std::optional(weather::conditions(*sky, outside.limits)) : std::nullopt, t, outside.announce);
      outside.announce = false;
      director->set_clock(minute);
      director->allow_picker(!first->active() && notice.empty() && !card);
      pose = director->step(t);
      if (const std::optional<Director::Cue> cue = director->take_cue()) {
        const face::Sound &v = director->character().sound;  // the character's own voice
        speaker::play(cue->sound, {v.pitch, v.timbre, v.speed, v.wobble}, cue->loud ? 100 : -1, director->character_id());
      }
      focus = director->focus();
      asleep = director->asleep();
      muted = director->muted();
      shut = director->shut();
      to_doze = shut && (director->shut_by_touch() || closing_to_doze);
      character = director->character();
      caption = director->caption();
      lines = notice;
    }
    if (finished) saved::set("setup", "done");
    if (to_doze && light == 0 && !doze_asked) {  // dark now, so it can doze
      doze_asked = true;
      doze::request();
    }
    if (shut && light == 0) {  // nothing to see
      vTaskDelay(pdMS_TO_TICKS(33));
      continue;
    }
    if (card) {
      if (static std::string encoded; encoded != card->qr) {
        encoded = card->qr;
        if (!qr::encode(encoded, modules, module_count)) module_count = 0;
      }
      face::draw_card(canvas, character, pose, t, card->title, card->lines, module_count, modules.data(), quarter_turns);
    } else if (focus == Director::Focus::picking) {
      face::draw_focus_picker(canvas, character, quarter_turns);
    } else if (lines.empty()) {
      face::draw(canvas, character, pose, t, quarter_turns, sky && !asleep ? &*sky : nullptr);
      face::draw_caption(canvas, character, caption);
      if (focus == Director::Focus::focusing) face::draw_focus_close(canvas, character);
      if (muted && !asleep) face::draw_muted(canvas, character);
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

void start(const Characters &characters, std::string_view id, bool set_up, bool parked_at_start) {
  director = new Director(esp_random(), characters, id);
  first = new FirstRun(set_up, now());
  parked = xSemaphoreCreateBinary();
  resumed = xSemaphoreCreateBinary();
  parking = parked_at_start;
  xTaskCreatePinnedToCore(draw, "draw", 8192, nullptr, 5, nullptr, 1);
}

void set_setup(const Setup &s) {
  const std::lock_guard guard(lock);
  setup = s;
}

bool first_run() {
  const std::lock_guard guard(lock);
  return first->active();
}

void pause() {
  parking = true;
  xSemaphoreTake(parked, portMAX_DELAY);
}

void resume() {
  {
    const std::lock_guard guard(lock);
    const double t = now();  // hours later, perhaps
    director->keep_awake(t);
    if (director->shut()) director->close_eyes(false, t);
    first->woke(t);
    closing_to_doze = false;
    tapping = {};
  }
  screen::reset();
  parking = false;
  xSemaphoreGive(resumed);
}

void set_notice(const std::vector<std::string> &lines) {
  const std::lock_guard guard(lock);
  notice = lines;
}

void set_brightness(int percent) { brightness = percent; }
void set_zone_known(bool known) { zone_known = known; }

void set_orientation(int degrees) { quarter_turns = degrees / 90; }

void touch(std::optional<face::Point> finger, std::optional<face::Point> second) {
  constexpr double kTap = .4;
  const std::lock_guard guard(lock);
  const double t = now();
  director->touch(finger, quarter_turns, t, second);
  if (finger) {
    if (tapping.down < 0) tapping.down = t;
    tapping.two |= second.has_value();
  } else {
    if (tapping.down >= 0 && !tapping.two && t - tapping.down < kTap) first->tap(t);
    tapping = {};
  }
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
