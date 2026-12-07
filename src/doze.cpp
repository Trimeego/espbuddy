#include "doze.h"

#include <atomic>

#include "esp_log.h"
#include "esp_pm.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "panel.h"
#include "stage.h"
#include "wifi.h"

namespace doze {
namespace {

constexpr char kTag[] = "doze";
constexpr uint32_t kPixelClock = 16000000;
TaskHandle_t task;
std::atomic<bool> asked, sleeping;
std::atomic<int64_t> started;
std::atomic<int> alarm_s;
std::atomic<uint32_t> sleeps;
std::atomic<int64_t> slept_us;
Report report;

// From the idle task, after each light sleep.
esp_err_t counted(int64_t us, void *) {
  sleeps.fetch_add(1, std::memory_order_relaxed);
  slept_us.fetch_add(us, std::memory_order_relaxed);
  return ESP_OK;
}

void set_power(bool low) {
#if CONFIG_PM_ENABLE
  // Awake, the chip runs flat out as before; dozing, it slows down and sleeps whenever every task waits.
  esp_pm_config_t config = {};
  config.max_freq_mhz = low ? 80 : 240;
  config.min_freq_mhz = low ? 40 : 240;
  config.light_sleep_enable = low;
  if (const esp_err_t err = esp_pm_configure(&config)) ESP_LOGW(kTag, "power settings: %s", esp_err_to_name(err));
#endif
}

void run(void *) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    if (!asked.exchange(false)) continue;
    ESP_LOGI(kTag, "dozing");
    stage::pause();
    panel::stop();
    wifi::pause();
    started = esp_timer_get_time();
    sleeps = 0;
    slept_us = 0;
    sleeping = true;
    set_power(true);
    const int seconds = alarm_s.exchange(0);
    ulTaskNotifyTake(pdTRUE, seconds > 0 ? pdMS_TO_TICKS(seconds * 1000) : portMAX_DELAY);
    set_power(false);
    report = {static_cast<double>(esp_timer_get_time() - started) / 1e6, static_cast<double>(slept_us) / 1e6, sleeps};
    ESP_LOGI(kTag, "awake after %.0f s, %.0f s of it in %lu light sleeps", report.seconds, report.asleep_seconds, static_cast<unsigned long>(report.sleeps));
    sleeping = false;
    started = 0;
    asked = false;  // a request made while it dozed is old
    panel::init(kPixelClock);
    wifi::resume();
    stage::resume();
  }
}

}  // namespace

void start() {
  set_power(false);
#if CONFIG_PM_LIGHT_SLEEP_CALLBACKS
  esp_pm_sleep_cbs_register_config_t callbacks = {};
  callbacks.exit_cb = counted;
  esp_pm_light_sleep_register_cbs(&callbacks);
#endif
  xTaskCreatePinnedToCore(run, "doze", 4096, nullptr, 6, &task, 0);
}

void request() {
  if (sleeping || asked.exchange(true)) return;
  xTaskNotifyGive(task);
}

void wake() {
  if (sleeping) xTaskNotifyGive(task);
}

bool dozing() { return sleeping; }
int64_t since() { return started; }
void set_alarm(int seconds) { alarm_s = seconds; }
Report last() { return report; }

}  // namespace doze
