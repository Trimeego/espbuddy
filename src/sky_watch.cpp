#include "sky_watch.h"

#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "esp_app_desc.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"
#include "live_weather.h"
#include "events.h"
#include "saved.h"
#include "sky.h"
#include "sky_show.h"
#include "stage.h"
#include "wifi.h"

namespace sky_watch {
namespace {

constexpr char kUrl[] = "https://celestrak.org/NORAD/elements/gp.php?CATNR=25544&FORMAT=TLE";
constexpr int kDay = 24 * 3600, kHour = 3600;
constexpr double kStale = 3 * kDay;      // an orbit older than this is not trusted (durable decision 8)
constexpr double kSearchHours = 48;
constexpr int kFirstFetch = 120;         // after starting: a restart loop must not hammer CelesTrak
constexpr double kResearch = 12 * kHour;  // the search looks 48 hours ahead; search again well before it runs out
constexpr float kCloudy = .8f;
constexpr size_t kMaxReply = 2048;
constexpr double kEventDays = 45;   // how far ahead to look for events,
constexpr size_t kEventsKept = 4;   // and how many to keep
constexpr double kLookUp = 300;     // how often the resting gaze follows the sun or the moon

std::mutex lock;
struct Wanted {
  bool on = false;
  sky::Place place;
  bool has_place = false;
  int min_height = 25;
  std::optional<double> facing;
  bool wakes = false;
  bool operator==(const Wanted &o) const {
    return on == o.on && place.lat == o.place.lat && place.lon == o.place.lon && has_place == o.has_place &&
           min_height == o.min_height && facing == o.facing && wakes == o.wakes;
  }
} wanted;
uint32_t generation = 0;
uint32_t searched_for = 0;  // the generation whose settings the passes found were searched with
std::optional<sky::Orbit> orbit;
double fetched = 0;           // when the orbit was fetched, Unix seconds
double next_fetch = 0;        // when to fetch again
std::vector<sky::Pass> found;  // the visible passes worth announcing, from the last search
double searched = 0;
int search_ms = -1;
std::string problem;
TaskHandle_t task;
std::string kept;  // "<when fetched>\n<TLE>" from before the restart, until the task decodes it
std::vector<sky::Event> coming;  // the next events seen from the place
sky::Place events_for;           // the place they were found for: other settings don't change them
double events_found = 0;

bool same(const sky::Place &a, const sky::Place &b) { return a.lat == b.lat && a.lon == b.lon; }

bool clock_set() { return std::time(nullptr) > 1700000000; }

esp_err_t collect(esp_http_client_event_t *event) {
  auto &body = *static_cast<std::string *>(event->user_data);
  if (event->event_id == HTTP_EVENT_ON_DATA && body.size() + event->data_len <= kMaxReply)
    body.append(static_cast<const char *>(event->data), event->data_len);
  return ESP_OK;
}

std::optional<sky::Orbit> fetch(std::string &error, std::string &text) {
  std::string body;
  const std::string agent = std::string("ESPBuddy/") + esp_app_get_description()->version;
  esp_http_client_config_t config = {};
  config.url = kUrl;
  config.crt_bundle_attach = esp_crt_bundle_attach;
  config.timeout_ms = 15000;
  config.event_handler = collect;
  config.user_data = &body;
  config.user_agent = agent.c_str();
  const std::lock_guard turn(wifi::download_turn());
  esp_http_client_handle_t client = esp_http_client_init(&config);
  if (!client) {
    error = "there was no memory to ask CelesTrak";
    return {};
  }
  const esp_err_t err = esp_http_client_perform(client);
  const int status = esp_http_client_get_status_code(client);
  esp_http_client_cleanup(client);
  if (err != ESP_OK) {
    error = std::string("CelesTrak could not be reached (") + esp_err_to_name(err) + ")";
    return {};
  }
  if (status != 200) {
    error = "CelesTrak answered " + std::to_string(status) + (status == 403 ? ", which it does to clients that ask too often" : "");
    return {};
  }
  auto parsed = sky::Orbit::parse(body);
  if (!parsed) error = "CelesTrak's answer wasn't an orbit";
  else text = body;
  return parsed;
}

// Keeps the orbit and when it came, so a restart doesn't ask CelesTrak again. This task's stack is in PSRAM, which
// can't be used while flash is written, so a short task with an internal stack writes it.
void keep(std::string text) {
  auto *copy = new std::string(std::move(text));
  const auto write = [](void *arg) {
    auto *t = static_cast<std::string *>(arg);
    saved::set("sky_orbit", *t);
    delete t;
    vTaskDelete(nullptr);
  };
  if (xTaskCreatePinnedToCore(write, "sky_keep", 3072, copy, 1, nullptr, 0) != pdPASS) delete copy;
}

bool cloudy() {
  const std::optional<float> clouds = live_weather::clouds();
  return clouds && *clouds > kCloudy;
}

// Hands a happening to the director, in its time, which is not the clock's.
void give(happening::Happening h) {
  stage::with_director([&](Director &d, double now) {
    const double shift = now - static_cast<double>(std::time(nullptr));
    h.starts += shift;
    if (h.ends) *h.ends += shift;
    for (happening::Point &p : h.track) p.at += shift;
    d.happen(std::move(h), now);
  });
}

void hand_over(const Wanted &w, const sky::Orbit &o, const sky::Pass &pass) {
  give(sky_show::pass(pass, sky_show::track_of(o, w.place, pass), w.facing, cloudy(), w.wakes));
}

void forget() {
  stage::with_director([](Director &d, double) { d.forget_happening("sky:iss"); });
}

void forget_event() {
  stage::with_director([](Director &d, double) { d.forget_happening(sky_show::kEventId); });
}

// The resting gaze toward the sun or the moon, and the full moon's evening (under a clear sky).
void look_up(const Wanted &w, double now) {
  const sky::Direction sun = sky::sun(w.place, now);
  const sky::Moon moon = sky::moon(w.place, now);
  const std::optional<face::Point> lean = sky_show::lean(sun, moon, w.facing);
  const bool struck = sky_show::moonstruck(sun, moon) && !cloudy();
  stage::with_director([&](Director &d, double) { d.set_sky(lean, struck); });
}

// Hands over the note or the event due now, if any; returns the seconds until the next one is due.
double hand_event(const Wanted &w, double now, const std::vector<sky::Event> &events, std::string &handed) {
  double next = kDay;
  for (const sky::Event &e : events) {
    const sky_show::Note note = sky_show::note_for(e, w.place);
    const double event_from = e.starts - sky_show::kEventLead - 60;
    if (now >= note.at - 60 && now < note.at + sky_show::kEventNote) {
      handed = std::to_string(static_cast<int64_t>(e.starts)) + "n";
      give(sky_show::event_note(e, note));
      return std::max(30.0, std::min(kLookUp, note.at + sky_show::kEventNote - now + 5));
    }
    const double event_until = e.kind == sky::Event::Kind::meteors ? e.starts + sky_show::kMeteorEvening : e.ends;
    if (now >= event_from && now < event_until) {
      handed = std::to_string(static_cast<int64_t>(e.starts)) + "e";
      give(sky_show::event(e, sky_show::event_track(e, w.place, w.facing), w.facing, cloudy(), w.wakes));
      return kLookUp;  // again in a while, so the clouds stay current
    }
    if (note.at - 60 > now) next = std::min(next, note.at - 60 - now);
    if (event_from > now) next = std::min(next, event_from - now);
  }
  if (!handed.empty()) forget_event(), handed.clear();
  return next;
}

void run(void *) {
  const double started = esp_timer_get_time() / 1e6;
  if (const size_t cut = kept.find('\n'); cut != std::string::npos) {
    std::optional<sky::Orbit> o = sky::Orbit::parse(std::string_view(kept).substr(cut + 1));
    const std::lock_guard guard(lock);
    if (o) {
      orbit = std::move(o);
      fetched = std::strtod(kept.c_str(), nullptr);
      next_fetch = fetched + kDay + static_cast<double>(esp_random() % kHour);
    }
  }
  kept = std::string();
  double handed = -1;       // the visible start of the pass last handed over
  std::string event_handed;  // which event's note or showing was last handed over, or ""
  bool looking = false;      // whether the director has a lean or the full moon from here
  int retry = kHour;
  for (;;) {
    Wanted w;
    uint32_t asked;
    {
      const std::lock_guard guard(lock);
      w = wanted;
      asked = generation;
    }
    if (!w.on || !w.has_place) {
      if (handed >= 0) forget(), handed = -1;
      if (!event_handed.empty()) forget_event(), event_handed.clear();
      if (looking) stage::with_director([](Director &d, double) { d.set_sky(std::nullopt, false); }), looking = false;
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      continue;
    }
    if (wifi::address().empty() || !clock_set()) {
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(10000));
      continue;
    }
    const double now = static_cast<double>(std::time(nullptr));
    // The sun, the moon and events need only the place and the clock.
    look_up(w, now);
    looking = true;
    std::vector<sky::Event> events;
    bool find_events;
    {
      const std::lock_guard guard(lock);
      find_events = !same(events_for, w.place) || events_found == 0 || now - events_found >= kResearch;
      if (!find_events) events = coming;
    }
    if (find_events) {
      vTaskPrioritySet(nullptr, tskIDLE_PRIORITY);  // like the pass search
      events = sky::events(w.place, now, kEventDays);
      vTaskPrioritySet(nullptr, 1);
      if (events.size() > kEventsKept) events.resize(kEventsKept);
      const std::lock_guard guard(lock);
      if (!same(wanted.place, w.place)) continue;  // the place changed meanwhile
      coming = events;
      events_for = w.place;
      events_found = now;
    }
    const double event_in = std::min(kLookUp, hand_event(w, now, events, event_handed));
    const bool may_fetch = esp_timer_get_time() / 1e6 - started >= kFirstFetch;  // a kept orbit needs no waiting
    bool fresh_orbit = false;
    if (now >= next_fetch && may_fetch) {
      std::string error, text;
      std::optional<sky::Orbit> got = fetch(error, text);
      const std::lock_guard guard(lock);
      if (got) {
        orbit = std::move(got);
        fetched = now;
        keep(std::to_string(static_cast<int64_t>(now)) + "\n" + text);
        // Once a day, at a random minute of a random hour after it, so Buddies don't all ask at once.
        next_fetch = now + kDay + static_cast<double>(esp_random() % kHour);
        retry = kHour;
        fresh_orbit = true;
        problem.clear();
      } else {
        problem = error;
        next_fetch = now + retry;
        retry = std::min(retry * 2, kDay);
        ESP_LOGW("sky", "%s", error.c_str());
      }
    }
    std::optional<sky::Orbit> o;
    {
      const std::lock_guard guard(lock);
      o = orbit;
    }
    if (o && now - o->epoch() > kStale) {
      const std::lock_guard guard(lock);
      problem = "The orbit is " + std::to_string(static_cast<int>((now - o->epoch()) / kDay)) + " days old, too old to trust";
      found.clear();
      o.reset();
    }
    if (!o) {
      if (handed >= 0) forget(), handed = -1;
      const double until_fetch = may_fetch ? std::max(60.0, next_fetch - now) : 10.0;
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(static_cast<uint32_t>(std::max(10.0, std::min(until_fetch, event_in))) * 1000));
      continue;
    }
    // Search again after a new orbit or new settings, once the pass found has gone by, and before the search runs out.
    std::vector<sky::Pass> passes;
    {
      const std::lock_guard guard(lock);
      passes = found;
    }
    if (fresh_orbit || searched_for != asked || now - searched > kResearch || (!passes.empty() && passes.front().visible_until < now)) {
      // About 9 seconds of arithmetic: at the idle task's priority, so it gets its turns and the watchdog stays quiet.
      const int64_t begin = esp_timer_get_time();
      vTaskPrioritySet(nullptr, tskIDLE_PRIORITY);
      std::vector<sky::Pass> all = sky::passes(*o, w.place, now, kSearchHours);
      vTaskPrioritySet(nullptr, 1);
      const int ms = static_cast<int>((esp_timer_get_time() - begin) / 1000);
      std::erase_if(all, [&](const sky::Pass &p) { return !p.visible() || p.visible_height < w.min_height || p.visible_until < now; });
      const std::lock_guard guard(lock);
      if (asked != generation) continue;  // the settings changed meanwhile
      found = all;
      passes = all;
      searched = now;
      search_ms = ms;
      searched_for = asked;
      ESP_LOGI("sky", "%d passes worth seeing in %g hours, found in %d ms", static_cast<int>(all.size()), kSearchHours, ms);
    }
    // Hand the next pass to the director once its anticipation is near, and again every few minutes so the clouds
    // and the settings stay current. Replacing it keeps where it is.
    double wake_in = kHour;
    if (!passes.empty()) {
      const sky::Pass &next = passes.front();
      const double lead_at = next.visible_from - sky_show::kLead;
      if (now >= lead_at - 600) {
        hand_over(w, *o, next);
        handed = next.visible_from;
        wake_in = std::clamp(next.visible_until - now + 30, 30.0, 300.0);
      } else {
        if (handed >= 0 && handed != next.visible_from) forget(), handed = -1;  // the settings moved it away
        wake_in = std::min<double>(kHour, lead_at - 600 - now);
      }
    } else if (handed >= 0) {
      forget();
      handed = -1;
    }
    wake_in = std::min({wake_in, std::max(30.0, next_fetch - now), event_in});
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(static_cast<uint32_t>(std::max(30.0, wake_in)) * 1000));
  }
}

const char *kPoints[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};

}  // namespace

void start() {
  // An orbit kept from before the restart, read here (this task may use flash) and decoded in the sky task, whose
  // stack has room for it: an Orbit is too big for the main task's.
  kept = saved::get("sky_orbit");
  // TLS and the pass search need a deep stack; PSRAM has room, and this task never writes to flash.
  xTaskCreatePinnedToCoreWithCaps(run, "sky", 16384, nullptr, 1, &task, 0, MALLOC_CAP_SPIRAM);
}

void configure(const Settings &s) {
  Wanted w;
  w.on = s.sky;
  w.has_place = s.weather_lat != 0 || s.weather_lon != 0;
  w.place = {s.weather_lat, s.weather_lon};
  w.min_height = s.sky_min_height;
  for (int i = 0; i < 8; i++)
    if (s.sky_facing == kPoints[i]) w.facing = 45.0 * i;
  w.wakes = s.sky_wake;
  {
    const std::lock_guard guard(lock);
    if (w == wanted) return;
    wanted = w;
    generation++;
    found.clear();  // searched with the old settings
  }
  if (task) xTaskNotifyGive(task);
}

bool pass_soon(double seconds) {
  const std::lock_guard guard(lock);
  if (!wanted.on || found.empty()) return false;
  const double now = static_cast<double>(std::time(nullptr));
  const sky::Pass &p = found.front();
  return p.visible_until > now && p.visible_from - sky_show::kLead - now < seconds;
}

void write(JsonObject out) {
  const std::lock_guard guard(lock);
  const double now = static_cast<double>(std::time(nullptr));
  out["enabled"] = wanted.on;
  std::string why = problem;
  if (!wanted.has_place) why = "No place is chosen; the sky uses the weather place";
  else if (!wanted.on) why = "The sky is off";
  else if (wifi::address().empty()) why = "Not connected to Wi-Fi";
  else if (!clock_set()) why = "Waiting for the time from the internet";
  else if (!orbit && why.empty()) why = "Waiting for the space station's orbit";
  else if (searched_for != generation && why.empty()) why = "Working out the passes";
  out["problem"] = why;
  if (!wanted.has_place || !clock_set()) return;
  const sky::Direction sun = sky::sun(wanted.place, now);
  JsonObject s = out["sun"].to<JsonObject>();
  s["altitude"] = std::round(sun.altitude * 10) / 10;
  s["azimuth"] = std::round(sun.azimuth * 10) / 10;
  const sky::Moon moon = sky::moon(wanted.place, now);
  JsonObject m = out["moon"].to<JsonObject>();
  m["altitude"] = std::round(moon.at.altitude * 10) / 10;
  m["azimuth"] = std::round(moon.at.azimuth * 10) / 10;
  m["age"] = std::round(moon.age * 1000) / 1000;
  m["lit"] = std::round(moon.lit * 100) / 100;
  m["name"] = sky::moon_name(moon.age);
  if (orbit) {
    JsonObject o = out["orbit"].to<JsonObject>();
    o["age_hours"] = static_cast<int>((now - orbit->epoch()) / kHour);
    o["fetched_minutes"] = static_cast<int>((now - fetched) / 60);
    o["search_ms"] = search_ms;
  } else {
    out["orbit"] = nullptr;
  }
  JsonArray happenings = out["events"].to<JsonArray>();
  for (const sky::Event &e : coming) {
    if (!same(events_for, wanted.place) || events_found == 0 || e.ends <= now) continue;
    JsonObject j = happenings.add<JsonObject>();
    j["kind"] = e.kind == sky::Event::Kind::meteors ? "meteors" : e.kind == sky::Event::Kind::solar ? "sun" : "moon";
    j["name"] = e.name;
    j["starts_s"] = static_cast<int64_t>(e.starts - now);
    j["ends_s"] = static_cast<int64_t>(e.ends - now);
    j["best_s"] = static_cast<int64_t>(e.best - now);
    j["where"] = sky_show::where_words(e.best_at);
    if (e.kind == sky::Event::Kind::meteors) {
      j["per_hour"] = e.zhr;
      j["moon_lit"] = std::round(e.moon_lit * 100) / 100;
    } else {
      j["seen"] = e.seen == 'T' ? "total" : e.seen == 'A' ? "annular" : "partial";
      if (e.kind == sky::Event::Kind::solar) j["magnitude"] = std::round(e.magnitude * 100) / 100;
    }
  }
  const std::optional<float> clouds = live_weather::clouds();
  JsonArray list = out["passes"].to<JsonArray>();
  for (const sky::Pass &p : found) {
    if (p.visible_until < now) continue;
    JsonObject j = list.add<JsonObject>();
    j["starts_s"] = static_cast<int64_t>(p.visible_from - now);
    j["seconds"] = static_cast<int>(p.visible_until - p.visible_from);
    j["highest"] = static_cast<int>(std::round(p.visible_height));
    j["from"] = sky::compass(p.visible_start_at.azimuth);
    j["to"] = sky::compass(p.set_at.azimuth);
    j["cloudy"] = clouds && *clouds > kCloudy;
  }
}

}  // namespace sky_watch
