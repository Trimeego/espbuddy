// Joins Wi-Fi and serves a large download, and takes uploads, at /data, as traffic for the phase 1 rendering test.
#include <cstring>

#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "nvs_flash.h"
#if __has_include("secrets.h")
#include "secrets.h"  // defines WIFI_NAME and WIFI_PASSWORD; Git ignores it
#else
#define WIFI_NAME ""
#define WIFI_PASSWORD ""
#endif

namespace {

constexpr char kTag[] = "wifi";

void on_event(void *, esp_event_base_t base, int32_t id, void *data) {
  if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
    ESP_LOGI(kTag, "address " IPSTR, IP2STR(&static_cast<ip_event_got_ip_t *>(data)->ip_info.ip));
  } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
    esp_wifi_connect();
  } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
    ESP_LOGW(kTag, "disconnected, reason %d", static_cast<wifi_event_sta_disconnected_t *>(data)->reason);
    esp_wifi_connect();
  }
}

esp_err_t send_data(httpd_req_t *request) {
  static const char block[4096] = {};
  for (int i = 0; i < 1024; i++)
    if (httpd_resp_send_chunk(request, block, sizeof block) != ESP_OK) return ESP_FAIL;
  return httpd_resp_send_chunk(request, nullptr, 0);
}

esp_err_t take_data(httpd_req_t *request) {
  static char block[4096];
  for (size_t left = request->content_len; left > 0;) {
    const int got = httpd_req_recv(request, block, sizeof block);
    if (got <= 0) return ESP_FAIL;
    left -= got;
  }
  return httpd_resp_sendstr(request, "ok");
}

}  // namespace

void start_wifi_load() {
  if (WIFI_NAME[0] == '\0' || std::strcmp(WIFI_NAME, "your network name") == 0) {
    ESP_LOGW(kTag, "off: put your network in src/secrets.h");
    return;
  }
  ESP_ERROR_CHECK(nvs_flash_init());
  ESP_ERROR_CHECK(esp_netif_init());
  ESP_ERROR_CHECK(esp_event_loop_create_default());
  esp_netif_create_default_wifi_sta();
  const wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
  ESP_ERROR_CHECK(esp_wifi_init(&init));
  ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, nullptr));
  ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, nullptr));
  wifi_config_t config = {};
  std::strncpy(reinterpret_cast<char *>(config.sta.ssid), WIFI_NAME, sizeof config.sta.ssid);
  std::strncpy(reinterpret_cast<char *>(config.sta.password), WIFI_PASSWORD, sizeof config.sta.password);
  ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
  ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
  ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &config));
  ESP_ERROR_CHECK(esp_wifi_start());
  ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));

  httpd_handle_t server;
  httpd_config_t http = HTTPD_DEFAULT_CONFIG();
  http.core_id = 0;
  ESP_ERROR_CHECK(httpd_start(&server, &http));
  httpd_uri_t data = {};
  data.uri = "/data";
  data.method = HTTP_GET;
  data.handler = send_data;
  ESP_ERROR_CHECK(httpd_register_uri_handler(server, &data));
  data.method = HTTP_POST;
  data.handler = take_data;
  ESP_ERROR_CHECK(httpd_register_uri_handler(server, &data));
}
