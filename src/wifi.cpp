#include "wifi.h"

#include <cstring>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "mdns.h"
#include "nvs_flash.h"
#if __has_include("secrets.h")
#include "secrets.h"  // defines WIFI_NAME and WIFI_PASSWORD; Git ignores it
#else
#define WIFI_NAME ""
#define WIFI_PASSWORD ""
#endif

namespace wifi {
namespace {

constexpr char kTag[] = "wifi";
esp_netif_t *station;

void on_event(void *, esp_event_base_t base, int32_t id, void *data) {
  if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
    ESP_LOGI(kTag, "address " IPSTR, IP2STR(&static_cast<ip_event_got_ip_t *>(data)->ip_info.ip));
  } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
    esp_wifi_connect();
  } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_CONNECTED) {
    // Computers ask for both kinds of address, and wait 5 seconds if only one is answered.
    esp_netif_create_ip6_linklocal(station);
  } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
    ESP_LOGW(kTag, "disconnected, reason %d", static_cast<wifi_event_sta_disconnected_t *>(data)->reason);
    esp_wifi_connect();
  }
}

}  // namespace

void start() {
  ESP_ERROR_CHECK(nvs_flash_init());
  ESP_ERROR_CHECK(esp_netif_init());
  ESP_ERROR_CHECK(esp_event_loop_create_default());
  station = esp_netif_create_default_wifi_sta();
  const wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
  ESP_ERROR_CHECK(esp_wifi_init(&init));
  ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, nullptr));
  ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, nullptr));

  ESP_ERROR_CHECK(mdns_init());
  ESP_ERROR_CHECK(mdns_hostname_set("espbuddy"));
  ESP_ERROR_CHECK(mdns_instance_name_set("ESPBuddy"));
  mdns_txt_item_t about[] = {{"api", "1"}};
  ESP_ERROR_CHECK(mdns_service_add(nullptr, "_espbuddy", "_tcp", 80, about, 1));

  if (WIFI_NAME[0] == '\0') {
    ESP_LOGW(kTag, "off: src/secrets.h has no network");
    return;
  }
  wifi_config_t config = {};
  std::strncpy(reinterpret_cast<char *>(config.sta.ssid), WIFI_NAME, sizeof config.sta.ssid);
  std::strncpy(reinterpret_cast<char *>(config.sta.password), WIFI_PASSWORD, sizeof config.sta.password);
  ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
  ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
  ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &config));
  ESP_ERROR_CHECK(esp_wifi_start());
  ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));  // answers faster
}

std::string address() {
  esp_netif_ip_info_t ip;
  if (esp_netif_get_ip_info(station, &ip) != ESP_OK || ip.ip.addr == 0) return "";
  char text[16];
  return esp_ip4addr_ntoa(&ip.ip, text, sizeof text);
}

std::string hostname() {
  char name[MDNS_NAME_BUF_LEN] = "";
  mdns_hostname_get(name);
  return name;
}

}  // namespace wifi
