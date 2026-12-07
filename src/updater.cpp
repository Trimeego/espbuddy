#include "updater.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <vector>

#include "esp_app_desc.h"
#include "esp_app_format.h"
#include "esp_littlefs.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_timer.h"
#include "saved.h"
#include "stage.h"

namespace updater {
namespace {

constexpr char kTag[] = "updater";
std::atomic<bool> trial, everything_started;

std::string build_of(const esp_app_desc_t &app) {
  char text[9];
  std::snprintf(text, sizeof text, "%02x%02x%02x%02x", app.app_elf_sha256[0], app.app_elf_sha256[1], app.app_elf_sha256[2], app.app_elf_sha256[3]);
  return text;
}

void end_trial(void *) {
  // Storage that was already damaged before the update is not the new firmware's fault.
  const bool storage = esp_littlefs_mounted("characters") || saved::get("storage") == "damaged";
  if (everything_started && storage && stage::frames() > 30) {
    ESP_ERROR_CHECK(esp_ota_mark_app_valid_cancel_rollback());
    ESP_LOGI(kTag, "the new firmware works");
    trial = false;
  } else {
    ESP_LOGE(kTag, "the new firmware failed: going back");
    esp_ota_mark_app_invalid_rollback_and_reboot();
  }
}

}  // namespace

void begin_trial() {
  esp_ota_img_states_t state;
  if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) != ESP_OK || state != ESP_OTA_IMG_PENDING_VERIFY) return;
  trial = true;
  esp_timer_create_args_t args = {};
  args.callback = end_trial;
  args.name = "trial";
  esp_timer_handle_t timer;
  ESP_ERROR_CHECK(esp_timer_create(&args, &timer));
  ESP_ERROR_CHECK(esp_timer_start_once(timer, 20 * 1000000));
}

void started() { everything_started = true; }

bool on_trial() { return trial; }

std::string build() { return build_of(*esp_app_get_description()); }

std::string version() { return esp_app_get_description()->version; }

std::string failed_version() {
  const esp_partition_t *failed = esp_ota_get_last_invalid_partition();
  esp_app_desc_t app;
  if (!failed || esp_ota_get_partition_description(failed, &app) != ESP_OK) return "";
  return std::string(app.version, strnlen(app.version, sizeof app.version));
}

Result install(size_t size, const std::function<int(char *, size_t)> &read, const Checks &checks) {
  if (trial) return {Problem::busy, "The last update is still being checked. Try again in half a minute"};
  const Result wrong = {Problem::invalid, "This is not ESPBuddy firmware for this device"};
  const Result unwritable = {Problem::storage, "The firmware could not be stored"};

  constexpr size_t kAppAt = sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t);
  std::vector<char> data(4096);
  const esp_partition_t *target = esp_ota_get_next_update_partition(nullptr);
  esp_ota_handle_t handle = 0;
  esp_app_desc_t app;
  for (size_t at = 0; at < size;) {
    const size_t part = std::min(data.size(), size - at);
    for (size_t have = 0; have < part;) {
      const int got = read(data.data() + have, part - have);
      if (got <= 0) {
        if (handle) esp_ota_abort(handle);
        return {Problem::lost};
      }
      have += got;
    }
    if (at == 0) {
      esp_image_header_t image;
      if (part < kAppAt + sizeof app) return wrong;
      std::memcpy(&image, data.data(), sizeof image);
      std::memcpy(&app, data.data() + kAppAt, sizeof app);
      if (image.magic != ESP_IMAGE_HEADER_MAGIC || image.chip_id != CONFIG_IDF_FIRMWARE_CHIP_ID || app.magic_word != ESP_APP_DESC_MAGIC_WORD ||
          std::strncmp(app.project_name, esp_app_get_description()->project_name, sizeof app.project_name) != 0)
        return wrong;
      if (checks.version)
        if (const std::string why = checks.version(std::string(app.version, strnlen(app.version, sizeof app.version))); !why.empty())
          return {Problem::invalid, why};
      // Erases as it goes. Erasing everything first would take seconds.
      if (!target || esp_ota_begin(target, OTA_WITH_SEQUENTIAL_WRITES, &handle) != ESP_OK) return unwritable;
    }
    if (esp_ota_write(handle, data.data(), part) != ESP_OK) {
      esp_ota_abort(handle);
      return unwritable;
    }
    at += part;
  }
  if (!handle) return wrong;
  if (checks.finished)
    if (const std::string why = checks.finished(); !why.empty()) {
      esp_ota_abort(handle);
      return {Problem::invalid, why};
    }
  // Checks the image, and its signature against the maker's key in this firmware (CONFIG_SECURE_SIGNED_ON_UPDATE_NO_SECURE_BOOT).
  if (esp_ota_end(handle) != ESP_OK) return {Problem::invalid, "The file is damaged, or not signed with the maker's key"};
  if (!esp_littlefs_mounted("characters")) saved::set("storage", "damaged");
  if (esp_ota_set_boot_partition(target) != ESP_OK) return unwritable;
  return {Problem::none, "", build_of(app)};
}

}  // namespace updater
