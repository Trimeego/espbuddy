#include "live_weather.h"

#include <algorithm>
#include <ctime>
#include <mutex>
#include <optional>
#include <string>

#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"
#include "stage.h"
#include "weather.h"
#include "wifi.h"

namespace live_weather {
namespace {

constexpr int kEvery = 15 * 60, kFirstRetry = 60;
constexpr size_t kMaxReply = 16384;

std::mutex lock;
struct Place {
  bool on = false;
  double lat = 0, lon = 0;
  char unit = 'F';
  bool operator==(const Place &) const = default;
} wanted;
bool chosen = false;  // whether a place was chosen at all
uint32_t generation = 0;  // changes with the place, so an answer for the old one is dropped
std::optional<weather::Reading> last;
std::string problem;
TaskHandle_t task;

bool clock_set() { return std::time(nullptr) > 1700000000; }

esp_err_t collect(esp_http_client_event_t *event) {
  auto &body = *static_cast<std::string *>(event->user_data);
  if (event->event_id == HTTP_EVENT_ON_DATA && body.size() + event->data_len <= kMaxReply)
    body.append(static_cast<const char *>(event->data), event->data_len);
  return ESP_OK;
}

std::optional<weather::Reading> fetch(const Place &place, std::string &error) {
  const std::string url = weather::address(place.lat, place.lon, place.unit);
  std::string body;
  esp_http_client_config_t config = {};
  config.url = url.c_str();
  config.crt_bundle_attach = esp_crt_bundle_attach;
  config.timeout_ms = 15000;
  config.event_handler = collect;
  config.user_data = &body;
  const std::lock_guard turn(wifi::download_turn());
  esp_http_client_handle_t client = esp_http_client_init(&config);
  if (!client) {
    error = "there was no memory to ask Open-Meteo";
    return {};
  }
  const esp_err_t err = esp_http_client_perform(client);
  const int status = esp_http_client_get_status_code(client);
  esp_http_client_cleanup(client);
  if (err != ESP_OK) {
    error = std::string("Open-Meteo could not be reached (") + esp_err_to_name(err) + ")";
    return {};
  }
  std::optional<weather::Reading> reading = weather::read_reply(body, place.unit, error);
  if (status != 200 && error.find("Open-Meteo said") == std::string::npos) error = "Open-Meteo answered " + std::to_string(status);
  return status == 200 ? reading : std::nullopt;
}

void run(void *) {
  int retry = kFirstRetry;
  for (;;) {
    Place place;
    uint32_t asked;
    {
      const std::lock_guard guard(lock);
      place = wanted;
      asked = generation;
    }
    if (!place.on || wifi::address().empty() || !clock_set()) {
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(5000));
      continue;
    }
    std::string error;
    const std::optional<weather::Reading> reading = fetch(place, error);
    {
      const std::lock_guard guard(lock);
      if (asked != generation) continue;  // the place changed meanwhile
      if (reading) last = reading, problem.clear();
      else problem = error;
    }
    if (reading) {
      stage::set_weather(reading);
      retry = kFirstRetry;
    } else {
      ESP_LOGW("weather", "%s", error.c_str());
    }
    const int wait = reading ? kEvery : retry;
    if (!reading) retry = std::min(retry * 2, kEvery);
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(wait * 1000));  // configure() wakes it sooner
  }
}

}  // namespace

void start() {
  // TLS needs a deep stack; PSRAM has room, and this task never writes to flash.
  xTaskCreatePinnedToCoreWithCaps(run, "weather", 16384, nullptr, 1, &task, 0, MALLOC_CAP_SPIRAM);
}

void configure(const Settings &s) {
  const char unit = s.weather_units == 'c' ? 'C' : 'F';
  stage::set_weather_rules(s.weather_reactions, {static_cast<float>(s.weather_hot), static_cast<float>(s.weather_cold)},
                           static_cast<float>(s.weather_windy));
  const bool has_place = s.weather_lat != 0 || s.weather_lon != 0;
  stage::set_place(has_place ? std::optional(weather::Place{s.weather_lat, s.weather_lon}) : std::nullopt);
  const Place place = {s.weather && has_place, s.weather_lat, s.weather_lon, unit};
  {
    const std::lock_guard guard(lock);
    chosen = has_place;
    if (place == wanted) return;
    wanted = place;
    generation++;
    last.reset();
    problem.clear();
  }
  stage::set_weather(std::nullopt);
  if (task) xTaskNotifyGive(task);
}

std::optional<float> clouds() {
  const std::lock_guard guard(lock);
  if (!last || std::time(nullptr) - last->time > 3600) return std::nullopt;
  return last->clouds;
}

void write(JsonObject out) {
  const std::lock_guard guard(lock);
  out["age_s"] = last ? static_cast<int64_t>(std::time(nullptr) - last->time) : -1;
  out["summary"] = last ? weather::summary(*last) : "";
  std::string why;
  if (!chosen) why = "No place is chosen";
  else if (!wanted.on) why = "Live weather is off";
  else if (wifi::address().empty()) why = "Not connected to Wi-Fi";
  else if (!clock_set()) why = "Waiting for the time from the internet";
  else if (!problem.empty()) why = problem;
  else if (!last) why = "Waiting for the first reading";
  out["error"] = why;
  if (!last) return;
  JsonObject r = out["reading"].to<JsonObject>();
  r["time"] = last->time;
  r["temperature"] = last->temperature;
  r["code"] = last->code;
  r["clouds"] = last->clouds;
  r["wind"] = last->wind;
  r["unit"] = std::string(1, last->unit);
}

}  // namespace live_weather
