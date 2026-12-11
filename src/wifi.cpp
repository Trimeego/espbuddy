#include "wifi.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>

#include "ArduinoJson.h"
#include "dns.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "mdns.h"
#include "saved.h"
#include "stage.h"

namespace wifi {
namespace {

constexpr char kTag[] = "wifi", kKey[] = "network";
// Not the usual 192.168.4.1, which home routers use too.
constexpr uint8_t kHotspot[4] = {172, 29, 83, 1};

esp_netif_t *station, *access_point;
std::mutex lock;  // for `connection`
Connection *connection;
std::atomic<bool> up, hotspot_on, paused, page_opened, app_opened;
std::atomic<int> phones;  // on the hotspot
std::atomic<const char *> failure;
std::string hotspot_name, hotspot_password;

double now() { return static_cast<double>(esp_timer_get_time()) / 1e6; }

const char *reason_text(int reason) {
  switch (reason) {
    case WIFI_REASON_AUTH_EXPIRE:
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_MIC_FAILURE: return "wrong password";
    case WIFI_REASON_NO_AP_FOUND:
    case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY:
    case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD:
    case WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD: return "not found";
    default: return "refused";
  }
}

void on_event(void *, esp_event_base_t base, int32_t id, void *data) {
  if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
    ESP_LOGI(kTag, "address " IPSTR, IP2STR(&static_cast<ip_event_got_ip_t *>(data)->ip_info.ip));
    up = true;
  } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STACONNECTED) {
    phones++;
  } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STADISCONNECTED) {
    if (phones > 0 && --phones == 0) page_opened = false;
  } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_CONNECTED) {
    // Computers ask for both kinds of address, and wait 5 seconds if only one is answered.
    esp_netif_create_ip6_linklocal(station);
  } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
    const int reason = static_cast<wifi_event_sta_disconnected_t *>(data)->reason;
    if (reason == WIFI_REASON_ASSOC_LEAVE) return;  // we left
    ESP_LOGW(kTag, "disconnected, reason %d", reason);
    up = false;
    failure = reason_text(reason);
  }
}

void connect(const Network &network) {
  up = false;
  failure = nullptr;
  esp_wifi_disconnect();
  wifi_config_t config = {};
  std::memcpy(config.sta.ssid, network.name.data(), std::min(network.name.size(), sizeof config.sta.ssid));
  std::memcpy(config.sta.password, network.password.data(), std::min(network.password.size(), sizeof config.sta.password));
  config.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
  config.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
  if (esp_wifi_set_config(WIFI_IF_STA, &config) != ESP_OK || esp_wifi_connect() != ESP_OK) failure = "no answer";
}

void set_hotspot(bool on) {
  if (on == hotspot_on) return;
  if (on) {
    // Without letters and digits that look alike.
    constexpr char kLetters[] = "abcdefghjkmnpqrstuvwxyz23456789";
    hotspot_password.clear();
    for (int i = 0; i < 8; i++) hotspot_password += kLetters[esp_random() % (sizeof kLetters - 1)];
    wifi_config_t config = {};
    std::memcpy(config.ap.ssid, hotspot_name.data(), hotspot_name.size());
    config.ap.ssid_len = hotspot_name.size();
    std::memcpy(config.ap.password, hotspot_password.data(), hotspot_password.size());
    config.ap.authmode = WIFI_AUTH_WPA2_PSK;
    config.ap.pairwise_cipher = WIFI_CIPHER_TYPE_CCMP;  // the default also offers TKIP, which is outdated
    config.ap.pmf_cfg.capable = true;
    config.ap.max_connection = 4;
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_bandwidth(WIFI_IF_AP, WIFI_BW20));  // like most 2.4 GHz networks; the default is 40 MHz
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &config));
  } else {
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
  }
  ESP_LOGI(kTag, "hotspot %s", on ? "on" : "off");
  hotspot_on = on;
  phones = 0;
  page_opened = false;
}

// What to show instead of the caption.
std::vector<std::string> notice(const Connection &c) {
  if (c.just_joined()) return {"Connected. Open", "http://" + hostname() + ".local", "or http://" + address()};
  if (!hotspot_on) return {};
  std::vector<std::string> lines = {"To set up, join this Wi-Fi:", hotspot_name, "Password: " + hotspot_password};
  if (c.trying()) lines = {"Joining " + c.trying()->name + "…"};
  else if (!c.problem().empty()) lines.insert(lines.begin(), c.problem());
  return lines;
}

void run(void *) {
  for (;; vTaskDelay(pdMS_TO_TICKS(250))) {
    if (paused) continue;
    Connection::Action action;
    std::vector<std::string> lines;
    Setup setup;
    bool hotspot;
    {
      const std::lock_guard guard(lock);
      action = connection->step(now(), up, failure.exchange(nullptr));
      hotspot = connection->hotspot();
      if (action.save) {
        JsonDocument doc;
        doc["name"] = connection->saved()->name;
        doc["password"] = connection->saved()->password;
        std::string text;
        serializeJson(doc, text);
        saved::set(kKey, text);
      }
    }
    set_hotspot(hotspot);
    if (action.connect) connect(*action.connect);
    {
      const std::lock_guard guard(lock);
      lines = notice(*connection);
      setup.hotspot = hotspot_on;
      setup.hotspot_name = hotspot_name;
      setup.hotspot_password = hotspot_password;
      setup.phones = phones;
      setup.page_opened = page_opened;
      if (connection->trying()) setup.trying = connection->trying()->name;
      setup.problem = connection->problem();
      setup.joined = connection->just_joined();
      setup.app_opened = app_opened;
    }
    setup.hostname = hostname();
    setup.hotspot_address = hotspot_address();
    stage::set_notice(lines);
    stage::set_setup(setup);
  }
}

void answer_names(void *) {
  const int s = socket(AF_INET, SOCK_DGRAM, 0);
  sockaddr_in here = {};
  here.sin_family = AF_INET;
  here.sin_port = htons(53);
  here.sin_addr.s_addr = htonl(INADDR_ANY);
  if (s < 0 || bind(s, reinterpret_cast<sockaddr *>(&here), sizeof here) != 0) {
    ESP_LOGE(kTag, "no name lookups for the hotspot");
    return vTaskDelete(nullptr);
  }
  for (;;) {
    uint8_t packet[512];
    sockaddr_in from;
    socklen_t length = sizeof from;
    const int got = recvfrom(s, packet, sizeof packet, 0, reinterpret_cast<sockaddr *>(&from), &length);
    if (got <= 0) {
      vTaskDelay(pdMS_TO_TICKS(100));
      continue;
    }
    // Only for people on the hotspot.
    if (!hotspot_on || std::memcmp(&from.sin_addr.s_addr, kHotspot, 3) != 0) continue;
    const size_t size = answer_dns(packet, got, sizeof packet, kHotspot);
    if (size) sendto(s, packet, size, 0, reinterpret_cast<sockaddr *>(&from), length);
  }
}

}  // namespace

void start(const std::string &name) {
  ESP_ERROR_CHECK(esp_netif_init());
  ESP_ERROR_CHECK(esp_event_loop_create_default());
  station = esp_netif_create_default_wifi_sta();
  access_point = esp_netif_create_default_wifi_ap();
  esp_netif_ip_info_t range = {};
  std::memcpy(&range.ip.addr, kHotspot, 4);
  range.gw = range.ip;
  range.netmask.addr = ESP_IP4TOADDR(255, 255, 255, 0);
  ESP_ERROR_CHECK(esp_netif_dhcps_stop(access_point));
  ESP_ERROR_CHECK(esp_netif_set_ip_info(access_point, &range));
  esp_netif_dns_info_t dns = {};
  dns.ip.u_addr.ip4 = range.ip;
  dns.ip.type = ESP_IPADDR_TYPE_V4;
  uint8_t offer_dns = 2;
  ESP_ERROR_CHECK(esp_netif_dhcps_option(access_point, ESP_NETIF_OP_SET, ESP_NETIF_DOMAIN_NAME_SERVER, &offer_dns, sizeof offer_dns));
  ESP_ERROR_CHECK(esp_netif_set_dns_info(access_point, ESP_NETIF_DNS_MAIN, &dns));
  ESP_ERROR_CHECK(esp_netif_dhcps_start(access_point));

  const wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
  ESP_ERROR_CHECK(esp_wifi_init(&init));
  ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, nullptr));
  ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, nullptr));

  ESP_ERROR_CHECK(mdns_init());
  set_name(name);
  ESP_ERROR_CHECK(mdns_instance_name_set("ESPBuddy"));
  mdns_txt_item_t about[] = {{"api", "1"}};
  ESP_ERROR_CHECK(mdns_service_add(nullptr, "_espbuddy", "_tcp", 80, about, 1));

  uint8_t mac[6];
  ESP_ERROR_CHECK(esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP));
  char text[16];
  std::snprintf(text, sizeof text, "ESPBuddy-%02X%02X", mac[4], mac[5]);
  hotspot_name = text;

  std::optional<Network> network;
  JsonDocument doc;
  if (!deserializeJson(doc, saved::get(kKey)) && doc["name"].is<const char *>()) network = Network{doc["name"], doc["password"] | ""};
  connection = new Connection(network);

  ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
  ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
  ESP_ERROR_CHECK(esp_wifi_start());
  ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));  // answers faster
  xTaskCreatePinnedToCore(run, "wifi_rules", 5120, nullptr, 3, nullptr, 0);
  xTaskCreatePinnedToCore(answer_names, "names", 3072, nullptr, 3, nullptr, 0);
}

std::vector<Peer> peers(bool fresh) {
  static std::mutex guard;
  static std::vector<Peer> known;
  static int64_t asked_us = 0;
  const std::lock_guard hold(guard);
  const int64_t now = esp_timer_get_time(), since = now - asked_us;
  if (asked_us && (since < 10'000'000 || (!fresh && since < 60'000'000))) return known;
  if (!up) return known;
  asked_us = now;
  mdns_result_t *results = nullptr;
  if (mdns_query_ptr("_espbuddy", "_tcp", 1500, 8, &results) != ESP_OK) return known;
  known.clear();
  const std::string me = hostname();
  for (const mdns_result_t *r = results; r; r = r->next) {
    if (!r->hostname || strcasecmp(r->hostname, me.c_str()) == 0) continue;
    if (std::any_of(known.begin(), known.end(), [&](const Peer &p) { return strcasecmp(p.name.c_str(), r->hostname) == 0; })) continue;
    Peer peer{r->hostname, ""};
    for (const mdns_ip_addr_t *a = r->addr; a; a = a->next)
      if (a->addr.type == ESP_IPADDR_TYPE_V4) {
        char text[16];
        esp_ip4addr_ntoa(&a->addr.u_addr.ip4, text, sizeof text);
        peer.address = text;
        break;
      }
    known.push_back(std::move(peer));
  }
  mdns_query_results_free(results);
  return known;
}

void set_name(const std::string &name) {
  esp_netif_set_hostname(station, name.c_str());
  mdns_hostname_set(name.c_str());
}

void pause() {
  paused = true;
  const std::lock_guard guard(lock);  // the rules are not halfway through a step
  esp_wifi_stop();
  up = false;
  phones = 0;  // the hotspot comes back with Wi-Fi, with the same name and password
  page_opened = false;
}

void resume() {
  esp_wifi_start();
  esp_wifi_set_ps(WIFI_PS_NONE);
  {
    const std::lock_guard guard(lock);
    connection->resume(now());
    failure = nullptr;
  }
  paused = false;
}

void opened_setup_page() { page_opened = true; }
void opened_app() { app_opened = true; }

void join(const Network &network) {
  const std::lock_guard guard(lock);
  connection->join(network, now());
}

void open_hotspot() {
  const std::lock_guard guard(lock);
  connection->open_hotspot();
}

Status status() {
  const std::lock_guard guard(lock);
  return {up && connection->saved() ? connection->saved()->name : "", connection->trying() ? connection->trying()->name : "", connection->problem()};
}

bool scan(std::vector<Nearby> &out) {
  if (esp_wifi_scan_start(nullptr, true) != ESP_OK) return false;  // such as while joining
  uint16_t count = 0;
  esp_wifi_scan_get_ap_num(&count);
  std::vector<wifi_ap_record_t> found(count);
  if (esp_wifi_scan_get_ap_records(&count, found.data()) != ESP_OK) return false;
  for (const wifi_ap_record_t &ap : found) {  // strongest first
    const std::string name = reinterpret_cast<const char *>(ap.ssid);
    if (!name.empty() && std::none_of(out.begin(), out.end(), [&](const Nearby &n) { return n.name == name; }))
      out.push_back({name, ap.rssi, ap.authmode == WIFI_AUTH_OPEN});
  }
  return true;
}

std::string address() {
  esp_netif_ip_info_t ip;
  if (esp_netif_get_ip_info(station, &ip) != ESP_OK || ip.ip.addr == 0) return "";
  char text[16];
  return esp_ip4addr_ntoa(&ip.ip, text, sizeof text);
}

std::string hotspot_address() {
  char text[16];
  std::snprintf(text, sizeof text, "%d.%d.%d.%d", kHotspot[0], kHotspot[1], kHotspot[2], kHotspot[3]);
  return text;
}

std::mutex &download_turn() {
  static std::mutex turn;
  return turn;
}

std::string hostname() {
  char name[MDNS_NAME_BUF_LEN] = "";
  mdns_hostname_get(name);
  return name;
}

// The address a request was sent to proves nothing, because the device accepts all of its addresses on both networks.
// Replies to this range only ever leave through the hotspot, unless the other network uses the same range.
bool from_hotspot(int socket) {
  sockaddr_storage from;
  socklen_t length = sizeof from;
  if (!hotspot_on || getpeername(socket, reinterpret_cast<sockaddr *>(&from), &length) != 0) return false;
  const uint8_t *ip = nullptr;
  if (from.ss_family == AF_INET) {
    ip = reinterpret_cast<const uint8_t *>(&reinterpret_cast<const sockaddr_in &>(from).sin_addr);
  } else {
    const auto &wide = reinterpret_cast<const sockaddr_in6 &>(from).sin6_addr;
    if (IN6_IS_ADDR_V4MAPPED(&wide)) ip = reinterpret_cast<const uint8_t *>(&wide) + 12;
  }
  esp_netif_ip_info_t home = {};
  esp_netif_get_ip_info(station, &home);
  uint32_t hotspot;
  std::memcpy(&hotspot, kHotspot, sizeof hotspot);
  const bool same_range = home.ip.addr != 0 && ((home.ip.addr ^ hotspot) & home.netmask.addr) == 0;
  return ip && std::memcmp(ip, kHotspot, 3) == 0 && !same_range;
}

}  // namespace wifi
