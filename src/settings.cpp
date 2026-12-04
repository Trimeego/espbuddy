#include "settings.h"

#include "nvs_handle.hpp"

namespace {

constexpr char kSpace[] = "espbuddy", kCharacter[] = "character";

}  // namespace

Settings load_settings() {
  Settings settings;
  esp_err_t err;
  const auto nvs = nvs::open_nvs_handle(kSpace, NVS_READONLY, &err);
  char text[33];
  if (err == ESP_OK && nvs->get_string(kCharacter, text, sizeof text) == ESP_OK) settings.default_character = text;
  return settings;
}

bool save_settings(const Settings &settings) {
  esp_err_t err;
  const auto nvs = nvs::open_nvs_handle(kSpace, NVS_READWRITE, &err);
  return err == ESP_OK && nvs->set_string(kCharacter, settings.default_character.c_str()) == ESP_OK && nvs->commit() == ESP_OK;
}
