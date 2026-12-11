#include "self_update.h"

#include <atomic>
#include <ctime>
#include <mutex>
#include <optional>

#include "board.h"
#include "doze.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "saved.h"
#include "game_watch.h"
#include "sky_watch.h"
#include "stage.h"
#include "updater.h"
#include "updates.h"
#include "wifi.h"

namespace self_update {
namespace {

constexpr char kTag[] = "self_update";
constexpr size_t kMaxManifest = 4096;

std::mutex lock;
TaskHandle_t task;
// Guarded by `lock`.
struct State {
  bool automatic = true;
  std::string manifest;  // "" for GitHub's latest
  std::string status = "idle";  // idle, checking, available, downloading, installing, error
  std::string error, failed_version;
  std::optional<updates::Release> latest;
  std::optional<double> checked_at;  // seconds since startup
  bool last_failed = false;
  int progress = 0;
  JsonDocument last_update;  // the update that brought this firmware: version, notes
  uint32_t checks = 0;       // finished checks, for check() to wait on
} s;
std::atomic<bool> check_asked, install_asked;
double spread = 0;

double now_s() { return esp_timer_get_time() / 1e6; }

std::string manifest_url() {
  const std::lock_guard guard(lock);
  return s.manifest.empty() ? updates::manifest_for(board::kBoard.id) : s.manifest;
}

// Shows how the update is going, as the internal caller Buddy, so a program's message still wins.
void say(const char *state, const std::string &caption, double seconds = 0) {
  JsonDocument m;
  if (state) m["state"] = state;
  m["caption"] = caption;
  m["caller"] = "Buddy";
  if (state) m["stay_awake"] = true;
  if (seconds > 0) m["duration_ms"] = static_cast<int>(seconds * 1000);
  std::vector<Problem> warnings;
  stage::with_director([&](Director &d, double now) { d.express(m.as<JsonObjectConst>(), now, warnings); });
}

// Opens `url`, following redirects (GitHub sends two), and returns the client ready to read the body, or null.
esp_http_client_handle_t open(const std::string &url, int64_t &length, std::string &problem) {
  esp_http_client_config_t config = {};
  config.url = url.c_str();
  config.crt_bundle_attach = esp_crt_bundle_attach;
  config.timeout_ms = 20000;
  config.buffer_size = 4096;     // GitHub's headers are long
  config.buffer_size_tx = 1024;  // and so are its signed download addresses
  config.user_agent = "ESPBuddy";
  esp_http_client_handle_t client = esp_http_client_init(&config);
  if (!client) {
    problem = "There was no memory to reach the release";
    return nullptr;
  }
  esp_http_client_set_header(client, "User-Agent", ("ESPBuddy/" + updater::version()).c_str());
  for (int hops = 0; hops < 5; hops++) {
    if (const esp_err_t err = esp_http_client_open(client, 0); err != ESP_OK) {
      problem = std::string("The release could not be reached (") + esp_err_to_name(err) + ")";
      break;
    }
    length = esp_http_client_fetch_headers(client);
    const int status = esp_http_client_get_status_code(client);
    if (status == 200) return client;
    if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
      esp_http_client_flush_response(client, nullptr);
      esp_http_client_set_redirection(client);
      esp_http_client_close(client);
      continue;
    }
    problem = status == 404 ? "There is no release yet" : "The release's server answered " + std::to_string(status);
    break;
  }
  if (problem.empty()) problem = "The release's address redirects too often";
  esp_http_client_cleanup(client);
  return nullptr;
}

void finish_check(std::optional<updates::Release> release, const std::string &problem) {
  const std::lock_guard guard(lock);
  s.checked_at = now_s();
  s.last_failed = !problem.empty();
  s.error = problem;
  if (release) s.latest = release;
  const bool waiting = s.latest && updates::wanted(*s.latest, updater::version(), s.failed_version);
  if (s.status == "checking") s.status = problem.empty() ? (waiting ? "available" : "idle") : "error";
  s.checks++;
}

void run_check() {
  const std::lock_guard turn(wifi::download_turn());
  {
    const std::lock_guard guard(lock);
    s.status = "checking";
  }
  std::string problem, body;
  int64_t length = 0;
  std::optional<updates::Release> release;
  if (esp_http_client_handle_t client = open(manifest_url(), length, problem)) {
    char part[512];
    for (int got; (got = esp_http_client_read(client, part, sizeof part)) > 0 && body.size() < kMaxManifest;) body.append(part, got);
    esp_http_client_cleanup(client);
    release = updates::read_manifest(body, updater::kMaxSize, board::kBoard.id, problem);
  }
  if (!problem.empty()) ESP_LOGW(kTag, "check: %s", problem.c_str());
  finish_check(release, problem);
}

void fail_install(const std::string &problem, bool on_face) {
  ESP_LOGW(kTag, "install: %s", problem.c_str());
  {
    const std::lock_guard guard(lock);
    s.status = "error";
    s.error = problem;
    s.progress = 0;
  }
  if (on_face) say("neutral", "", 0);
}

void run_install() {
  const std::lock_guard turn(wifi::download_turn());
  updates::Release release;
  {
    const std::lock_guard guard(lock);
    if (!s.latest) return;
    release = *s.latest;
    s.status = "downloading";
    s.progress = 0;
    s.error.clear();
  }
  int64_t length = 0;
  std::string problem;
  esp_http_client_handle_t client = open(release.url, length, problem);
  if (!client) return fail_install(problem, false);
  if (length != static_cast<int64_t>(release.size)) {
    esp_http_client_cleanup(client);
    return fail_install("The download isn't the size the release says", false);
  }
  say("focused", "Updating… 0%");
  size_t done = 0;
  int shown = 0;
  updater::Checks checks;
  checks.version = [&](const std::string &version) -> std::string {
    if (version != release.version) return "The firmware's version isn't the one the release names";
    return updates::wanted(release, updater::version(), "") ? "" : "The firmware isn't newer than this one";
  };
  // No separate checksum: esp_ota_end checks the image's own SHA-256 and the maker's signature, and a running
  // SHA-256 here would share the hardware engine with those checks (it crashed the device).
  checks.finished = [&]() -> std::string {
    const std::lock_guard guard(lock);
    s.status = "installing";
    return "";
  };
  const updater::Result result = updater::install(release.size, [&](char *data, size_t size) {
    const int got = esp_http_client_read(client, data, size);
    if (got > 0) {
      done += got;
      const int percent = static_cast<int>(100 * done / release.size);
      {
        const std::lock_guard guard(lock);
        s.progress = percent;
      }
      if (percent >= shown + 10) {
        shown = percent / 10 * 10;
        say(nullptr, "Updating… " + std::to_string(shown) + "%");
      }
    }
    return got;
  }, checks);
  esp_http_client_cleanup(client);
  if (result.problem != updater::Problem::none)
    return fail_install(result.problem == updater::Problem::lost ? "The download stopped part way" : result.message, true);

  JsonDocument pending;
  pending["version"] = release.version;
  pending["notes"] = release.notes;
  std::string text;
  serializeJson(pending, text);
  saved::set("update_pending", text);
  say("happy", "Restarting…");
  ESP_LOGI(kTag, "installed %s; restarting", release.version.c_str());
  vTaskDelay(pdMS_TO_TICKS(1500));
  esp_restart();
}

// What the stage and the director are doing, for whether an automatic install may start.
updates::Moment moment() {
  updates::Moment m;
  {
    const std::lock_guard guard(lock);
    m.automatic = s.automatic;
    // Without a time zone the local time is UTC: a guess, but a night there is better than never updating.
    m.clock_known = std::time(nullptr) > 1700000000;
  }
  const std::time_t t = std::time(nullptr);
  std::tm local;
  localtime_r(&t, &local);
  m.local_minute = local.tm_hour * 60 + local.tm_min;
  JsonDocument st;
  stage::with_director([&](Director &d, double now) { d.write_state(st.to<JsonObject>(), now); });
  const std::string source = st["source"] | "";
  m.buddy_night = st["buddy"] == "night";
  m.idle_seconds = (st["last_message_ms"] | 0.0) / 1000;
  m.busy = stage::first_run() || doze::dozing() || !st["held_by"].isNull() || st["demo"] == true || st["playing"] == true ||
           source == "message" || source == "show" || source == "happening" || !st["focus"].isNull() ||
           sky_watch::pass_soon(20 * 60) ||  // installing restarts Buddy, which would lose the pass,
           game_watch::game_soon(20 * 60);   // or the game, even one shown to nobody at night
  return m;
}

// After a restart: did the update that was just installed work, or did it go back?
void after_restart() {
  JsonDocument pending, last;
  const bool was_pending = !deserializeJson(pending, saved::get("update_pending"));
  std::string failed = saved::get("update_failed");
  if (was_pending) {
    saved::set("update_pending", "");
    if (pending["version"] == updater::version()) {
      // Recorded and shown only once the trial is over: a failed trial goes back before getting here, and the old
      // firmware then finds this version among the failed ones (updater::failed_version).
      while (updater::on_trial()) vTaskDelay(pdMS_TO_TICKS(1000));
      std::string text;
      serializeJson(pending, text);
      saved::set("update_last", text);
      saved::set("update_failed", "");
      failed.clear();
      {
        const std::lock_guard guard(lock);
        s.last_update.set(pending);
      }
      vTaskDelay(pdMS_TO_TICKS(2000));
      say("happy", "Updated to " + updater::version(), 10);
    } else {
      failed = pending["version"] | "";
      saved::set("update_failed", failed);
    }
  }
  if (const std::string gone = updater::failed_version(); !gone.empty() && failed.empty()) {
    failed = gone;
    saved::set("update_failed", failed);  // kept even after the failed copy is overwritten
  }
  deserializeJson(last, saved::get("update_last"));
  const std::lock_guard guard(lock);
  s.failed_version = failed;
  s.last_update.set(last);
}

void run(void *) {
  after_restart();
  for (;;) {
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(30000));
    if (doze::dozing() || wifi::address().empty()) continue;
    if (install_asked.exchange(false)) {
      run_install();
      continue;
    }
    std::optional<double> last;
    bool failed;
    {
      const std::lock_guard guard(lock);
      last = s.checked_at;
      failed = s.last_failed;
    }
    if (check_asked.exchange(false) || now_s() >= updates::next_check(now_s(), last, failed, spread)) {
      run_check();
      continue;
    }
    bool waiting;
    {
      const std::lock_guard guard(lock);
      waiting = s.latest && s.status == "available" && updates::wanted(*s.latest, updater::version(), s.failed_version);
    }
    if (waiting && updates::may_install_automatically(moment())) run_install();
  }
}

}  // namespace

void start() {
  spread = esp_random() / 4294967296.0;
  // Internal memory for the stack: this task writes to flash, when PSRAM may be out of reach.
  xTaskCreatePinnedToCore(run, "update", 12288, nullptr, 1, &task, 0);
}

void configure(const Settings &settings) {
  const std::lock_guard guard(lock);
  const bool moved = settings.update_manifest != s.manifest;
  s.automatic = settings.auto_update;
  s.manifest = settings.update_manifest;
  if (moved) {  // another manifest: forget what the old one said, and check it now if one was checked before
    s.latest.reset();
    if (s.status == "available" || s.status == "error") s.status = "idle";
    s.error.clear();
    check_asked = s.checked_at.has_value();
    s.checked_at.reset();
    s.last_failed = false;
    if (task) xTaskNotifyGive(task);
  }
}

void write(JsonObject out) {
  const std::lock_guard guard(lock);
  out["running"] = updater::version();
  out["build"] = updater::build();
  if (s.latest) {
    out["latest"]["version"] = s.latest->version;
    out["latest"]["notes"] = s.latest->notes;
    out["latest"]["size"] = s.latest->size;
    out["available"] = updates::wanted(*s.latest, updater::version(), s.failed_version);
  } else {
    out["latest"] = nullptr;
    out["available"] = false;
  }
  out["checked_s"] = s.checked_at ? static_cast<int64_t>(now_s() - *s.checked_at) : -1;
  out["state"] = s.status;
  out["progress"] = s.progress;
  out["error"] = s.error;
  out["automatic"] = s.automatic;
  if (!s.manifest.empty()) out["manifest_url"] = s.manifest;
  out["failed_version"] = s.failed_version;
  out["last_update"] = s.last_update.isNull() ? JsonVariantConst() : s.last_update.as<JsonVariantConst>();
}

bool check(int wait_ms) {
  uint32_t before;
  {
    const std::lock_guard guard(lock);
    before = s.checks;
  }
  check_asked = true;
  if (task) xTaskNotifyGive(task);
  for (int waited = 0; waited < wait_ms; waited += 200) {
    vTaskDelay(pdMS_TO_TICKS(200));
    const std::lock_guard guard(lock);
    if (s.checks != before) return true;
  }
  return false;
}

std::string install() {
  {
    const std::lock_guard guard(lock);
    if (s.status == "downloading" || s.status == "installing") return "An update is already being installed";
    if (!s.latest) return s.checked_at ? "There is no release to install" : "Buddy hasn't checked for updates yet";
    if (!updates::wanted(*s.latest, updater::version(), s.failed_version))
      return s.latest->version == s.failed_version ? "Version " + s.latest->version + " failed on this Buddy before, so it waits for the next one"
                                                     : "Buddy is up to date";
  }
  if (updater::on_trial()) return "The last update is still being checked. Try again in half a minute";
  if (stage::first_run()) return "Buddy is being set up. Try again once setup is finished";
  JsonDocument st;
  stage::with_director([&](Director &d, double now) { d.write_state(st.to<JsonObject>(), now); });
  if (!st["held_by"].isNull()) return std::string("Someone is holding the display (") + (st["held_by"] | "") + "). Try again once they let go";
  if (!st["focus"].isNull()) return "Buddy is in focus time. Try again once it ends";
  install_asked = true;
  xTaskNotifyGive(task);
  return "";
}

}  // namespace self_update
