#include "characters.h"
#include "esp_littlefs.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "panel.h"
#include "settings.h"
#include "stage.h"
#include "web_server.h"
#include "wifi.h"

extern "C" void app_main() {
  ESP_ERROR_CHECK(nvs_flash_init());
  esp_vfs_littlefs_conf_t storage = {};
  storage.base_path = "/characters";
  storage.partition_label = "characters";
  storage.format_if_mount_failed = true;  // it is empty on a new device
  if (const esp_err_t err = esp_vfs_littlefs_register(&storage)) ESP_LOGE("main", "no storage: %s", esp_err_to_name(err));

  std::vector<std::string> skipped;
  static Characters characters(storage.base_path, skipped);
  for (const std::string &file : skipped) ESP_LOGW("main", "%s is not a readable character", file.c_str());

  panel::init(16000000);  // its interrupt runs on this core (0); drawing runs on the other
  stage::start(characters, load_settings().default_character);
  wifi::start();
  start_web_server(characters);
}
