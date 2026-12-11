#include <cstdio>

#include <sys/time.h>

#include "board.h"
#include "characters.h"
#include "doze.h"
#include "esp_littlefs.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "live_weather.h"
#include "game_watch.h"
#include "sky_watch.h"
#include "speaker.h"
#include "self_update.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "panel.h"
#include "saved.h"
#include "settings.h"
#include "stage.h"
#include "touch.h"
#include "updater.h"
#include "web_server.h"
#include "wifi.h"

namespace {

// "setup" over USB opens the hotspot, for when nothing else works. "doze" dozes until a touch.
void read_commands(void *) {
  std::string line;
  for (;; vTaskDelay(pdMS_TO_TICKS(100))) {
    for (int c; (c = std::getchar()) != EOF;) {
      if (c != '\n' && c != '\r') {
        if (line.size() < 32) line += static_cast<char>(c);
        continue;
      }
      if (line == "setup") wifi::open_hotspot();
      if (line == "doze") doze::request();
      line.clear();
    }
    std::clearerr(stdin);
  }
}

void watch_touch(void *) {
  if (!touch::init()) return vTaskDelete(nullptr);
  constexpr int kMisses = 3;  // the touchscreen sometimes has nothing new while a finger is down
  for (int misses = kMisses;; vTaskDelay(pdMS_TO_TICKS(doze::dozing() ? 100 : 25))) {
    face::Point fingers[2];
    if (doze::dozing()) {
      if (!touch::read(fingers)) continue;
      // The finger that wakes it only wakes it.
      doze::wake();
      for (int gone = 0; gone < kMisses; vTaskDelay(pdMS_TO_TICKS(25))) gone = touch::read(fingers) ? 0 : gone + 1;
      misses = kMisses;
      continue;
    }
    if (const int count = touch::read(fingers)) {
      stage::touch(fingers[0], count > 1 ? std::optional(fingers[1]) : std::nullopt);
      misses = 0;
    } else if (misses < kMisses && ++misses == kMisses) {
      stage::touch({});
    }
  }
}

// The power key, on boards with one: a short press closes the eyes or opens them, a long press turns Buddy off.
void watch_power_key(void *) {
  for (;; vTaskDelay(pdMS_TO_TICKS(150))) {
    const board::Press press = board::read_power_key();
    if (press == board::Press::long_press) {
      ESP_LOGI("main", "power key held: turning off");
      board::power_off();
    } else if (press == board::Press::short_press) {
      if (doze::dozing()) {
        doze::wake();
        continue;
      }
      stage::with_director([](Director &d, double now) {
        // Focus time keeps the eyes open, as it does for the sleep API.
        if (!d.shut() && !d.focus_refusal(now).empty()) return;
        d.close_eyes(!d.shut(), now);
      });
    }
  }
}

}  // namespace

extern "C" void app_main() {
  updater::begin_trial();
  ESP_ERROR_CHECK(nvs_flash_init());
  esp_vfs_littlefs_conf_t storage = {};
  storage.base_path = "/characters";
  storage.partition_label = "characters";
  // Prepares the storage of a new device. Once used, it is never erased here, so that damaged characters can be rescued.
  storage.format_if_mount_failed = saved::get("storage").empty();
  if (const esp_err_t err = esp_vfs_littlefs_register(&storage)) ESP_LOGE("main", "characters cannot be read or saved: %s", esp_err_to_name(err));
  else if (saved::get("storage") != "used") saved::set("storage", "used");

  std::vector<std::string> skipped;
  static Characters characters(storage.base_path, skipped);
  for (const std::string &file : skipped) ESP_LOGW("main", "%s is not a readable character", file.c_str());

  board::start();
  // A board with a clock chip knows the time before the internet answers, or without it.
  if (const std::optional<std::time_t> kept = board::read_clock(); kept && std::time(nullptr) < 1700000000) {
    const timeval tv = {.tv_sec = *kept, .tv_usec = 0};
    settimeofday(&tv, nullptr);
    ESP_LOGI("main", "time from the clock chip");
  }
  speaker::start();
  panel::init();  // its interrupt runs on this core (0); drawing runs on the other
  const Settings settings = load_settings();
  // A device set up before the first run existed has a network, and never sees it.
  if (saved::get("setup") != "done" && !saved::get("network").empty()) saved::set("setup", "done");
  // Packed for shipping: it dozes from the start, and the first touch or power after that starts the first run.
  const bool ship = saved::get("ship") == "yes";
  if (ship) saved::set("ship", "");
  stage::start(characters, settings.default_character, saved::get("setup") == "done", ship);
  stage::with_director([](Director &d, double) { d.set_speaker(board::kBoard.features.sound); });
  wifi::start(settings.name);
  // The clock, from the internet whenever the device is online, for local time and the moon. It keeps trying until it can.
  esp_sntp_config_t sntp = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
  if (board::kBoard.features.clock) sntp.sync_cb = [](timeval *tv) { board::set_clock(tv->tv_sec); };
  esp_netif_sntp_init(&sntp);
  live_weather::start();
  sky_watch::start();
  game_watch::start();
  self_update::start();
  apply_settings(settings);
  start_web_server(characters);
  doze::start();
  if (ship) doze::request();
  updater::started();
  xTaskCreatePinnedToCore(read_commands, "commands", 3072, nullptr, 1, nullptr, 0);
  xTaskCreatePinnedToCore(watch_touch, "touch", 4096, nullptr, 2, nullptr, 0);
  if (board::kBoard.features.power_key) xTaskCreatePinnedToCore(watch_power_key, "power key", 3072, nullptr, 1, nullptr, 0);
}
