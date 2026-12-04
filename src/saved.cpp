#include "saved.h"

#include "nvs_flash.h"
#include "nvs_handle.hpp"

namespace saved {
namespace {

constexpr char kSpace[] = "espbuddy";

}  // namespace

std::string get(const char *key) {
  esp_err_t err;
  const auto nvs = nvs::open_nvs_handle(kSpace, NVS_READONLY, &err);
  size_t size = 0;
  if (err != ESP_OK || nvs->get_item_size(nvs::ItemType::SZ, key, size) != ESP_OK || size == 0) return "";
  std::string text(size, '\0');
  if (nvs->get_string(key, text.data(), size) != ESP_OK) return "";
  text.resize(size - 1);  // without the terminator
  return text;
}

bool set(const char *key, const std::string &text) {
  esp_err_t err;
  const auto nvs = nvs::open_nvs_handle(kSpace, NVS_READWRITE, &err);
  return err == ESP_OK && nvs->set_string(key, text.c_str()) == ESP_OK && nvs->commit() == ESP_OK;
}

void erase_all() {
  nvs_flash_deinit();
  nvs_flash_erase();
}

}  // namespace saved
