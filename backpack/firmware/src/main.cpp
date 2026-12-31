// The Power Loader backpack's controller (plans/backpack-plan.md). Phase 1: calibrate the four servos and play poses
// and gestures from a console over USB; type help. Phase 2: the same over Wi-Fi, at http://powerloader.local/api.
// Phase 3: the arms act out Buddy's feelings, read from its /api/state twice a second. Phase 4: agents move the arms
// as MCP tools, at http://powerloader.local/mcp.
//
// Safety: no servo gets a pulse at power-on. A servo can't say where it is, so its first pulse moves it there at full
// speed: the first move starts from the rest pose, and the arms go back to rest before the servos are let go, so that
// is where they are. An uncalibrated servo is only ever driven in its own calibration.
#include <Arduino.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <esp_http_server.h>

#include <mutex>
#include <HTTPClient.h>
#include <WiFi.h>

#include <string>

#include "api.h"
#include "arm.h"
#include "follow.h"
#include "mcp.h"

using namespace arm;

namespace {

// From enclosure/backpack-wiring.png. XIAO ESP32-S3: D0 = GPIO1, D1 = GPIO2, D8 = GPIO7, D9 = GPIO8.
constexpr int kGpio[kJoints] = {2, 1, 8, 7};               // right shoulder D1, right elbow D0, left shoulder D9, left elbow D8
constexpr const char *kPin[kJoints] = {"D1", "D0", "D9", "D8"};
constexpr int kHz = 50, kBits = 14;
constexpr uint32_t kFrameMs = 20;
constexpr uint32_t kLetGoMs = 1500;      // at rest this long, the servos are let go
constexpr uint32_t kBackToRestMs = 60000;  // holding any other pose this long, the arms go back to rest

Preferences store;
Calibration cal[kJoints];
bool attached[kJoints];
int last_us[kJoints];

Arms now;                                // where the arms are, or were last sent
float speed = 90;                        // degrees a second, any servo
float play_speed = 90;                   // the speed of what is playing now: a request may give its own
std::vector<Step> queue;                 // steps still to play
Move move;
bool moving = false;
uint32_t move_start = 0, still_since = 0;

int calibrating = -1;                    // the joint being calibrated, or -1
int cal_us = 1500;

void drive(int j, int us) {
  if (!attached[j]) {
    ledcAttach(kGpio[j], kHz, kBits);
    attached[j] = true;
  }
  ledcWrite(kGpio[j], static_cast<uint32_t>(us) * ((1u << kBits) - 1) / (1000000 / kHz));
  last_us[j] = us;
}

void let_go(int j) {
  if (!attached[j]) return;
  ledcDetach(kGpio[j]);
  pinMode(kGpio[j], OUTPUT);
  digitalWrite(kGpio[j], LOW);
  attached[j] = false;
}

void let_go_all() {
  for (int j = 0; j < kJoints; j++) let_go(j);
}

bool calibrated() {
  for (const auto &c : cal)
    if (!c.set()) return false;
  return true;
}

void stop_all();

void send(const Arms &a) {
  const auto ang = angles(a);
  if (!ang) {  // never happens for a planned move: stop rather than guess
    Serial.printf("Stopped: no safe pulses for %.1f / %.1f, %.1f / %.1f. The servos are let go\n", a.right.upper,
                  a.right.fore, a.left.upper, a.left.fore);
    stop_all();
    return;
  }
  for (int j = 0; j < kJoints; j++) drive(j, pulse_us(ang->a[j], cal[j]));
  now = a;
}

void load() {
  store.begin("backpack", false);  // read-write, so a first boot makes the namespace instead of logging an error
  for (int j = 0; j < kJoints; j++) {
    const std::string k = kJointKeys[j];
    cal[j].neutral_us = store.getInt((k + "_us").c_str(), 0);
    cal[j].dir = store.getChar((k + "_dir").c_str(), 1) < 0 ? -1 : 1;
  }
  speed = store.isKey("speed") ? store.getFloat("speed", 90) : 90;  // getFloat logs an error for a missing key
  store.end();
}

void save(int j) {
  store.begin("backpack", false);
  const std::string k = kJointKeys[j];
  store.putInt((k + "_us").c_str(), cal[j].neutral_us);
  store.putChar((k + "_dir").c_str(), cal[j].dir);
  store.end();
}

// Starts playing steps, from wherever the arms are. Returns why not, or "" once started.
std::string start(std::vector<Step> steps, float sp = 0) {
  if (!calibrated()) return "Calibrate all four servos first: type cal rs on the USB console (help explains)";
  if (calibrating >= 0) return "Finish calibrating first: type done on the USB console";
  if (sp <= 0) sp = speed;
  // every frame of every step must fit each servo's pulses: clamping one servo and not its partner would put the arm
  // in a pose off the table
  Arms from = now;
  for (const auto &st : steps) {
    if (auto j = Move(from, st.arms, sp, st.hold_ms).clamps(cal))
      return std::string("Refused: the ") + kJointNames[*j] + " would need a pulse outside " + std::to_string(kMinUs) +
             ".." + std::to_string(kMaxUs) + " us. Its horn may be a tooth or two off: refit it near the middle of "
             "its travel and calibrate it again";
    from = st.arms;
  }
  queue = std::move(steps);
  play_speed = sp;
  moving = false;  // the next frame starts the first step from where the arms are now
  return "";
}

void play(std::vector<Step> steps) {
  const std::string why = start(std::move(steps));
  if (!why.empty()) Serial.println(why.c_str());
}

uint32_t direct_ms = 0;  // when a pose was last sent to the backpack itself: Buddy's feelings wait a while after

void play_direct(std::vector<Step> steps) {
  direct_ms = millis() | 1;
  play(std::move(steps));
}

void following(JsonObject out);

void stop_all() {
  queue.clear();
  moving = false;
  calibrating = -1;
  let_go_all();
  now = Arms{};
}

bool at_rest() {
  const Arms r;
  return std::fabs(now.right.upper - r.right.upper) < 0.5f && std::fabs(now.right.fore - r.right.fore) < 0.5f &&
         std::fabs(now.left.upper - r.left.upper) < 0.5f && std::fabs(now.left.fore - r.left.fore) < 0.5f;
}

void frame(uint32_t ms) {
  if (calibrating >= 0) return;
  if (!moving && !queue.empty()) {
    move = Move(now, queue.front().arms, play_speed, queue.front().hold_ms);
    queue.erase(queue.begin());
    move_start = ms;
    moving = true;
  }
  if (moving) {
    const uint32_t t = ms - move_start;
    send(move.at(t));
    if (t >= move.length_ms()) {
      moving = false;
      still_since = ms;
    }
    return;
  }
  bool any = false;
  for (bool a : attached) any |= a;
  if (!any) return;
  if (at_rest() && ms - still_since > kLetGoMs) {
    let_go_all();
    Serial.println("At rest: servos let go");
  } else if (!at_rest() && ms - still_since > kBackToRestMs) {
    Serial.println("Held a minute: back to rest");
    play({{Arms{}, 0}});
  }
}

// ---- Wi-Fi and the HTTP API ----

httpd_handle_t server = nullptr;
// The web server answers on its own task: this lock keeps it and the loop from changing the arms at the same time.
std::recursive_mutex arms_lock;
int last_reason = 0;  // why Wi-Fi last dropped or failed, as the driver gives it

const char *reason_text(int r) {
  switch (r) {
    case 0: return "no attempt yet";
    case WIFI_REASON_NO_AP_FOUND: return "network not found (the backpack only sees 2.4 GHz networks)";
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT: return "wrong password";
    case WIFI_REASON_ASSOC_FAIL:
    case WIFI_REASON_AUTH_EXPIRE: return "the router refused it";
    case WIFI_REASON_BEACON_TIMEOUT: return "signal lost";
    default: return WiFi.disconnectReasonName(static_cast<wifi_err_reason_t>(r));
  }
}

void join() {
  store.begin("backpack", false);
  const String name = store.isKey("wifi_name") ? store.getString("wifi_name") : "";
  const String pass = store.isKey("wifi_pass") ? store.getString("wifi_pass") : "";
  store.end();
  if (name.isEmpty()) return;
  static bool hooked = false;
  if (!hooked) {
    WiFi.onEvent([](arduino_event_id_t, arduino_event_info_t info) { last_reason = info.wifi_sta_disconnected.reason; },
                 ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
    hooked = true;
  }
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(api::kHostname);
  WiFi.setAutoReconnect(true);
  WiFi.setSleep(false);  // power saving lets some routers drop it as inactive (reason 4)
  // A mesh network has several nodes under one name: scan every channel and join the strongest, as Buddy does, not
  // the first heard, which may be a far node that drops it while it joins.
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
  WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
  // A Mac asks for the name's IPv6 address too, and waits 5 s for an answer that never comes unless the backpack has
  // one: with IPv6 on, it has a link-local address and mDNS gives both. The web server listens on both already.
  WiFi.enableIPv6();
  WiFi.begin(name.c_str(), pass.c_str());
  Serial.printf("Joining %s\n", name.c_str());
}

const char *restart_reason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power on";
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_PANIC: return "crash";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_SW: return "restarted by software";
    case ESP_RST_USB: return "usb";
    default: return "other";
  }
}

std::string header(httpd_req_t *r, const char *name) {
  const size_t n = httpd_req_get_hdr_value_len(r, name);
  if (n == 0 || n > 200) return "";
  std::string v(n + 1, '\0');
  httpd_req_get_hdr_value_str(r, name, v.data(), v.size());
  v.resize(n);
  return v;
}

esp_err_t reply(httpd_req_t *r, int status, JsonDocument &doc) {
  std::string body;
  serializeJson(doc, body);
  static const char *const kStatus[] = {"200 OK", "400 Bad Request", "403 Forbidden", "404 Not Found", "409 Conflict"};
  const int i = status == 200 ? 0 : status == 400 ? 1 : status == 403 ? 2 : status == 404 ? 3 : 4;
  httpd_resp_set_status(r, kStatus[i]);
  httpd_resp_set_type(r, "application/json");
  return httpd_resp_send(r, body.data(), body.size());
}

esp_err_t fail(httpd_req_t *r, int status, const std::string &why) {
  JsonDocument doc;
  doc["error"] = why;
  return reply(r, status, doc);
}

bool check(httpd_req_t *r) {
  const std::string address = WiFi.localIP().toString().c_str();
  return api::allowed(r->method == HTTP_GET ? "GET" : "POST", header(r, "Host"), header(r, "Origin"), address);
}

bool driven() {
  for (bool a : attached)
    if (a) return true;
  return false;
}

esp_err_t state_reply(httpd_req_t *r) {
  JsonDocument doc;
  {
    std::lock_guard<std::recursive_mutex> hold(arms_lock);
    api::state(doc.to<JsonObject>(), now, moving || !queue.empty(), driven());
    following(doc["following"].to<JsonObject>());
  }
  return reply(r, 200, doc);
}

constexpr const char *kForbidden = "only from this backpack's own name or address";

esp_err_t on_info(httpd_req_t *r) {
  if (!check(r)) return fail(r, 403, kForbidden);
  JsonDocument doc;
  api::info(doc.to<JsonObject>(), BACKPACK_VERSION, calibrated(), speed);
  doc["uptime_s"] = millis() / 1000;
  doc["last_restart"] = restart_reason();  // "brownout" means the servos pulled the supply down
  doc["least_free_memory"] = ESP.getMinFreeHeap();
  doc["signal_dbm"] = WiFi.RSSI();
  return reply(r, 200, doc);
}

esp_err_t on_state(httpd_req_t *r) {
  if (!check(r)) return fail(r, 403, kForbidden);
  return state_reply(r);
}

// Reads the request's body, up to 2 KB. Returns false if it couldn't.
bool read_body(httpd_req_t *r, std::string &body) {
  if (r->content_len > 2048) return false;
  body.assign(r->content_len, '\0');
  for (size_t got = 0; got < body.size();) {
    const int n = httpd_req_recv(r, body.data() + got, body.size() - got);
    if (n == HTTPD_SOCK_ERR_TIMEOUT) continue;
    if (n <= 0) return false;
    got += n;
  }
  return true;
}

// Plays what a POST /api/pose body asks for, from the HTTP API or an agent's tool call. Returns why not, with the
// status for HTTP (400 a bad request, 409 the arms can't move now), or "" once started.
std::string pose_request(const std::string &body, int &status) {
  std::lock_guard<std::recursive_mutex> hold(arms_lock);
  const api::Parsed p = api::parse_pose(body, queue.empty() ? (moving ? move.target() : now) : queue.back().arms);
  if (!p.request) {
    status = 400;
    return p.error;
  }
  const std::string why = start(p.request->steps, p.request->speed.value_or(0));
  if (!why.empty()) {
    status = 409;
    return why;
  }
  direct_ms = millis() | 1;
  status = 200;
  return "";
}

esp_err_t on_pose(httpd_req_t *r) {
  if (!check(r)) return fail(r, 403, kForbidden);
  std::string body;
  if (!read_body(r, body)) return fail(r, 400, "the body didn't arrive, or is too long");
  int status = 200;
  const std::string why = pose_request(body, status);
  if (!why.empty()) return fail(r, status, why);
  return state_reply(r);
}

esp_err_t on_mcp(httpd_req_t *r) {
  if (!check(r)) return fail(r, 403, kForbidden);
  std::string body;
  if (!read_body(r, body)) return fail(r, 400, "the body didn't arrive, or is too long");
  mcp::Tools tools;
  tools.pose = [](const std::string &b) {
    int status = 0;
    return pose_request(b, status);
  };
  tools.state = [](JsonObject out) {
    std::lock_guard<std::recursive_mutex> hold(arms_lock);
    api::state(out, now, moving || !queue.empty(), driven());
    following(out["following"].to<JsonObject>());
  };
  tools.version = BACKPACK_VERSION;
  const mcp::Reply m = mcp::handle(body, tools);
  if (m.status == 202) {
    httpd_resp_set_status(r, "202 Accepted");
    return httpd_resp_send(r, nullptr, 0);
  }
  httpd_resp_set_status(r, m.status == 400 ? "400 Bad Request" : "200 OK");
  httpd_resp_set_type(r, "application/json");
  return httpd_resp_send(r, m.body.data(), m.body.size());
}

esp_err_t on_mcp_get(httpd_req_t *r) {  // no event stream
  httpd_resp_set_status(r, "405 Method Not Allowed");
  httpd_resp_set_hdr(r, "Allow", "POST");
  return httpd_resp_send(r, nullptr, 0);
}

esp_err_t on_missing(httpd_req_t *r, httpd_err_code_t) {
  return fail(r, 404, "try GET /api/info, GET /api/state, POST /api/pose or POST /mcp");
}

void serve() {
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.lru_purge_enable = true;
  if (httpd_start(&server, &config) != ESP_OK) {
    Serial.println("The web server didn't start");
    return;
  }
  const httpd_uri_t routes[] = {{"/api/info", HTTP_GET, on_info, nullptr},
                                {"/api/state", HTTP_GET, on_state, nullptr},
                                {"/api/pose", HTTP_POST, on_pose, nullptr},
                                {"/mcp", HTTP_POST, on_mcp, nullptr},
                                {"/mcp", HTTP_GET, on_mcp_get, nullptr}};
  for (const auto &u : routes) httpd_register_uri_handler(server, &u);
  httpd_register_err_handler(server, HTTPD_404_NOT_FOUND, on_missing);
  MDNS.begin(api::kHostname);
  MDNS.addService("powerloader", "tcp", 80);
}

// ---- following Buddy ----
// A task of its own reads Buddy's state, so a slow answer never stalls the servos' frames. The loop decides what to do.

std::mutex seen_lock;
std::string buddy_name;            // the buddy to follow, as named on the console; "" for the one found
bool follow_on = true;
std::string buddy_host, buddy_ip;  // the one being read
std::optional<follow::Seen> seen;  // its state from the last poll, or nothing if that poll failed
uint32_t seen_count = 0;           // polls so far
follow::Follower follower;

void find_buddy() {
  std::string want;
  {
    std::lock_guard<std::mutex> hold(seen_lock);
    want = buddy_name;
  }
  const int n = MDNS.queryService("espbuddy", "tcp");
  std::string host, ip;
  for (int i = 0; i < n; i++) {
    const std::string h = MDNS.hostname(i).c_str();
    if (want.empty() || strcasecmp(h.c_str(), want.c_str()) == 0) {
      host = h;
      ip = MDNS.address(i).toString().c_str();
      break;
    }
  }
  std::lock_guard<std::mutex> hold(seen_lock);
  if (host != buddy_host) {
    if (!host.empty()) Serial.printf("Following %s (%s)\n", host.c_str(), ip.c_str());
    std::string others;  // a buddy may answer more than once: name each other one once
    for (int i = 0; i < n; i++) {
      const std::string h = MDNS.hostname(i).c_str();
      if (h != host && (" " + others + " ").find(" " + h + " ") == std::string::npos) others += (others.empty() ? "" : " ") + h;
    }
    if (!host.empty() && want.empty() && !others.empty())
      Serial.printf("  Other buddies here: %s. To follow one, type buddy <name>\n", others.c_str());
    else if (!want.empty()) Serial.printf("No buddy called %s found\n", want.c_str());
  }
  buddy_host = host;
  buddy_ip = ip;
}

void watch(void *) {
  int fails = 0;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(500));
    if (!follow_on || WiFi.status() != WL_CONNECTED) continue;
    std::string ip;
    {
      std::lock_guard<std::mutex> hold(seen_lock);
      ip = buddy_ip;
    }
    if (ip.empty() || fails >= 6) {  // not found yet, or gone quiet: look again, every few seconds
      find_buddy();
      fails = 0;
      std::lock_guard<std::mutex> hold(seen_lock);
      if (buddy_ip.empty()) {
        seen.reset();
        seen_count++;
        continue;  // mDNS took its own time over the query
      }
      ip = buddy_ip;
    }
    HTTPClient http;
    http.setTimeout(1500);
    http.setConnectTimeout(1500);
    std::optional<follow::Seen> got;
    if (http.begin(("http://" + ip + "/api/state").c_str()) && http.GET() == 200)
      got = follow::parse_state(http.getString().c_str());
    http.end();
    fails = got ? 0 : fails + 1;
    std::lock_guard<std::mutex> hold(seen_lock);
    seen = got;
    seen_count++;
  }
}

void follow_step(uint32_t ms) {
  static uint32_t done = 0;
  std::optional<follow::Seen> s;
  {
    std::lock_guard<std::mutex> hold(seen_lock);
    if (seen_count == done) return;
    done = seen_count;
    s = seen;
  }
  if (!follow_on || calibrating >= 0 || !calibrated()) return;
  const auto r = follower.update(s, ms, direct_ms);
  if (!r) return;
  std::vector<Step> steps;
  if (r->gesture) steps = arm::find_gesture(r->gesture)->steps;
  if (r->pose) steps = {{arm::find_pose(r->pose)->arms, 0}};
  const std::string why = start(steps, r->speed);
  Serial.printf("Buddy: %s%s -> %s%s%s\n", follower.away() ? "away" : follower.state().c_str(),
                s && s->asleep ? " (asleep)" : "", r->gesture ? r->gesture : r->pose, why.empty() ? "" : ": ",
                why.c_str());
}

void following(JsonObject out) {
  std::lock_guard<std::mutex> hold(seen_lock);
  out["on"] = follow_on;
  if (buddy_host.empty()) out["buddy"] = nullptr; else out["buddy"] = buddy_host;
  if (follower.state().empty()) out["state"] = nullptr; else out["state"] = follower.state();
  out["away"] = follower.away();
}

void buddy_command(const std::vector<std::string> &w) {
  if (w.size() > 1) {
    store.begin("backpack", false);
    std::lock_guard<std::mutex> hold(seen_lock);
    if (w[1] == "off" || w[1] == "on") {
      follow_on = w[1] == "on";
      store.putBool("follow", follow_on);
    } else {
      buddy_name = w[1] == "any" ? "" : w[1];
      store.putString("buddy", buddy_name.c_str());
      buddy_ip.clear();  // look again
      buddy_host.clear();
    }
    store.end();
  }
  std::lock_guard<std::mutex> hold(seen_lock);
  Serial.printf("Following Buddy: %s. Buddy: %s%s. Its feeling: %s%s\n", follow_on ? "on" : "off",
                buddy_host.empty() ? "not found yet" : buddy_host.c_str(), buddy_name.empty() ? " (the first found)" : "",
                follower.state().empty() ? "not seen yet" : follower.state().c_str(), follower.away() ? ", away" : "");
}

void network() {
  static bool was = false;
  const bool up = WiFi.status() == WL_CONNECTED;
  if (up && !was) {
    Serial.printf("On Wi-Fi: http://%s.local or http://%s\n", api::kHostname, WiFi.localIP().toString().c_str());
    if (!server) serve();
  }
  if (!up && was) Serial.println("Wi-Fi lost: trying again");
  was = up;
}

void wifi_command(const std::vector<std::string> &w) {
  if (w.size() == 1) {
    if (WiFi.status() == WL_CONNECTED)
      Serial.printf("On %s: http://%s.local or http://%s, signal %d dBm\n", WiFi.SSID().c_str(), api::kHostname,
                    WiFi.localIP().toString().c_str(), WiFi.RSSI());
    else {
      store.begin("backpack", false);
      const String name = store.isKey("wifi_name") ? store.getString("wifi_name") : "";
      store.end();
      if (name.isEmpty())
        Serial.println("Not on Wi-Fi, and no network saved. Type wifi \"<name>\" <password>");
      else
        Serial.printf("Not on Wi-Fi. Saved network: \"%s\" (%u characters). Last try: %s (reason %d). Type wifi scan "
                      "to see the networks it can find\n", name.c_str(), name.length(), reason_text(last_reason),
                      last_reason);
    }
    return;
  }
  if (w[1] == "scan") {
    Serial.println("Scanning...");
    const bool joining = WiFi.status() != WL_CONNECTED;
    if (joining) {  // a scan fails while it is still trying to join
      WiFi.setAutoReconnect(false);
      WiFi.disconnect();
      for (int i = 0; i < 30 && WiFi.status() == WL_IDLE_STATUS; i++) delay(100);
      delay(300);
    }
    const int n = WiFi.scanNetworks();
    for (int i = 0; i < n; i++)
      Serial.printf("  %-32s %4d dBm  channel %2d%s\n", WiFi.SSID(i).c_str(), static_cast<int>(WiFi.RSSI(i)), static_cast<int>(WiFi.channel(i)),
                    WiFi.encryptionType(i) == WIFI_AUTH_WPA3_PSK ? "  WPA3 only" : "");
    if (n == 0) Serial.println("  none found");
    if (n < 0) Serial.printf("  the scan failed (%d)\n", n);
    WiFi.scanDelete();
    if (joining) join();
    return;
  }
  store.begin("backpack", false);
  if (w[1] == "forget") {
    store.remove("wifi_name");
    store.remove("wifi_pass");
    store.end();
    WiFi.disconnect(true);
    Serial.println("Wi-Fi forgotten");
    return;
  }
  store.putString("wifi_name", w[1].c_str());
  store.putString("wifi_pass", w.size() > 2 ? w[2].c_str() : "");
  store.end();
  WiFi.disconnect();
  join();
}

// ---- the console ----

void help() {
  Serial.print(R"(Power Loader backpack
  poses                list the poses and gestures
  <name>               play a pose or a gesture: rest, raise, wave, ...
  go <side> <u> <f>    move right, left or both arms: upper arm and forearm, degrees above straight forward
  speed <deg/s>        how fast any servo may turn (now )");
  Serial.print(speed, 0);
  Serial.print(R"()
  show                 calibration, pose and pulses
  off                  let all servos go at once (they go limp where they are)
  wifi "<name>" <password>   join a Wi-Fi network, saved; quotes if the name has spaces
  buddy                which buddy it follows and what it feels;  buddy <name>  follow that one (its host name,
                       such as espbuddy);  buddy any  the first found;  buddy off / on  stop or start following
  wifi                 the network and address now;  wifi forget  to leave it
Calibrating, one servo at a time, shoulders first (rs, ls, then re, le):
  cal <rs|re|ls|le>    drive that servo alone, from its saved pulse or 1500 us. The first pulse moves it there fast,
                       so stand clear. For an elbow, its shoulder holds neutral if it is calibrated.
  + / -  or  +N / -N   nudge it 10 us, or N us
  set                  save this as neutral: upper arm 25 degrees below level, forearm level with the ground
  test                 raise the upper arm 10 degrees, or the forearm 8, and back: if it went down, type flip
  flip                 reverse its direction, and save
  done                 let it go and stop calibrating
)");
}

void show() {
  for (int j = 0; j < kJoints; j++)
    Serial.printf("  %-2s %-15s pin %s  neutral %s us  dir %+d  %s\n", kJointKeys[j], kJointNames[j], kPin[j],
                  cal[j].set() ? String(cal[j].neutral_us).c_str() : "unset", cal[j].dir,
                  attached[j] ? (String("driven at ") + last_us[j] + " us").c_str() : "let go");
  Serial.printf("  right arm %.0f / %.0f, left arm %.0f / %.0f degrees; speed %.0f deg/s%s\n", now.right.upper,
                now.right.fore, now.left.upper, now.left.fore, speed, calibrated() ? "" : "; not calibrated yet");
}

void list() {
  Serial.println("Poses:");
  for (const auto &p : kPoses) Serial.printf("  %-8s %s\n", p.name, p.about);
  Serial.println("Gestures:");
  for (const auto &g : kGestures) Serial.printf("  %-8s %s\n", g.name, g.about);
}

int joint_named(const std::string &s) {
  for (int j = 0; j < kJoints; j++)
    if (s == kJointKeys[j]) return j;
  return -1;
}

void calibrate_command(const std::string &cmd, const std::string &arg) {
  const int j = calibrating;
  if (cmd == "+" || cmd == "-" || ((cmd[0] == '+' || cmd[0] == '-') && isdigit(static_cast<unsigned char>(cmd[1])))) {
    int n = cmd.size() > 1 ? atoi(cmd.c_str() + 1) : (arg.empty() ? 10 : atoi(arg.c_str()));
    if (n > 50) {
      Serial.println("  At most 50 us at a time, so the servo never jumps far");
      n = 50;
    }
    cal_us = std::clamp(cal_us + (cmd[0] == '-' ? -n : n), kMinUs, kMaxUs);
    drive(j, cal_us);
    Serial.printf("  %s at %d us\n", kJointNames[j], cal_us);
  } else if (cmd == "set") {
    cal[j].neutral_us = cal_us;
    save(j);
    const Needs n = needs();
    const Calibration c{cal_us, cal[j].dir};
    const int lo = pulse_us(n.lo[j], c), hi = pulse_us(n.hi[j], c);
    const float want_lo = cal_us + c.dir * n.lo[j] * kUsPerDegree, want_hi = cal_us + c.dir * n.hi[j] * kUsPerDegree;
    Serial.printf("  saved: %s neutral at %d us. The poses take it from %.0f to %.0f degrees: %d to %d us\n",
                  kJointNames[j], cal_us, n.lo[j], n.hi[j], std::min(lo, hi), std::max(lo, hi));
    if (std::min(want_lo, want_hi) < kMinUs || std::max(want_lo, want_hi) > kMaxUs)
      Serial.println("  That is past the servo's safe pulses: some poses will be refused. Refit the horn a tooth or two "
                     "toward the middle of its travel, then calibrate again");
    Serial.println("  Now type test");
  } else if (cmd == "test") {
    const Calibration c{cal_us, cal[j].dir};
    drive(j, pulse_us(test_angle(j), c));
    delay(700);
    drive(j, cal_us);
    Serial.printf("  Did the %s go up? If it went down, type flip\n", j == kRightShoulder || j == kLeftShoulder
                                                                         ? "upper arm" : "forearm");
  } else if (cmd == "flip") {
    cal[j].dir = -cal[j].dir;
    save(j);
    Serial.printf("  %s: direction %+d, saved\n", kJointNames[j], cal[j].dir);
  } else if (cmd == "done") {
    let_go_all();
    calibrating = -1;
    now = Arms{};
    Serial.println("  Done. The servos are let go; put the arms back near rest before the next move");
  } else {
    Serial.printf("  Calibrating the %s: + - +N -N set test flip done, or cal <rs|re|ls|le> for another\n",
                  kJointNames[j]);
  }
}

void command(std::string line) {
  while (!line.empty() && isspace(static_cast<unsigned char>(line.back()))) line.pop_back();
  if (line.empty()) return;
  std::vector<std::string> w;
  for (size_t i = 0; i < line.size();) {  // words, or "words in quotes" (a Wi-Fi name may have spaces)
    while (i < line.size() && isspace(static_cast<unsigned char>(line[i]))) i++;
    if (i >= line.size()) break;
    if (line[i] == '"') {
      const size_t k = line.find('"', i + 1);
      w.push_back(line.substr(i + 1, (k == std::string::npos ? line.size() : k) - i - 1));
      i = k == std::string::npos ? line.size() : k + 1;
      continue;
    }
    size_t k = i;
    while (k < line.size() && !isspace(static_cast<unsigned char>(line[k]))) k++;
    w.push_back(line.substr(i, k - i));
    i = k;
  }
  if (w.empty()) return;
  const std::string &cmd = w[0], arg = w.size() > 1 ? w[1] : "";
  // while calibrating, everything is a calibration command except these; cal switches to another servo
  if (calibrating >= 0 && cmd != "show" && cmd != "help" && cmd != "off" && cmd != "cal")
    return calibrate_command(cmd, arg);

  if (cmd == "help" || cmd == "?") {
    help();
  } else if (cmd == "show") {
    show();
  } else if (cmd == "poses") {
    list();
  } else if (cmd == "off") {
    stop_all();
    Serial.println("All servos let go. Put the arms back near rest before the next move");
  } else if (cmd == "speed") {
    speed = std::clamp(static_cast<float>(atof(arg.c_str())), 10.0f, 240.0f);
    store.begin("backpack", false);
    store.putFloat("speed", speed);
    store.end();
    Serial.printf("Speed %.0f degrees a second\n", speed);
  } else if (cmd == "buddy") {
    buddy_command(w);
  } else if (cmd == "wifi") {
    wifi_command(w);
  } else if (cmd == "cal") {
    const int j = joint_named(arg);
    if (j < 0) return (void)Serial.println("cal rs, re, ls or le");
    if (calibrating >= 0 && calibrating != j && cal_us != cal[calibrating].neutral_us)
      Serial.printf("  (%s not saved: type cal %s again, then set, to keep it)\n", kJointNames[calibrating],
                    kJointKeys[calibrating]);
    queue.clear();
    moving = false;
    let_go_all();
    calibrating = j;
    cal_us = cal[j].set() ? cal[j].neutral_us : 1500;
    const int shoulder = j == kRightElbow ? kRightShoulder : j == kLeftElbow ? kLeftShoulder : -1;
    if (shoulder >= 0 && cal[shoulder].set()) drive(shoulder, cal[shoulder].neutral_us);
    drive(j, cal_us);
    Serial.printf("Calibrating %s (pin %s) at %d us. Nudge with + and - until the %s, then type set\n",
                  kJointNames[j], kPin[j], cal_us,
                  shoulder < 0 ? "upper arm is 25 degrees below level" : "forearm is level with the ground");
  } else if (cmd == "go") {
    if (w.size() < 4) return (void)Serial.println("go right|left|both <upper> <fore>");
    const Pose p{static_cast<float>(atof(w[2].c_str())), static_cast<float>(atof(w[3].c_str()))};
    Arms a = queue.empty() ? (moving ? move.target() : now) : queue.back().arms;
    if (arg == "right" || arg == "both") a.right = p;
    if (arg == "left" || arg == "both") a.left = p;
    if (arg != "right" && arg != "left" && arg != "both") return (void)Serial.println("go right|left|both <upper> <fore>");
    if (!reachable(a)) return (void)Serial.printf("The arm can't go to %.0f / %.0f safely\n", p.upper, p.fore);
    play_direct({{a, 0}});
  } else if (cmd == "set" || cmd == "test" || cmd == "flip" || cmd == "done" || cmd[0] == '+' || cmd[0] == '-') {
    Serial.println("That is for calibrating: start with cal rs, cal ls, cal re or cal le");
  } else if (const Named *p = find_pose(cmd)) {
    play_direct({{p->arms, 0}});
  } else if (const Gesture *g = find_gesture(cmd)) {
    play_direct(g->steps);
  } else {
    Serial.printf("Unknown: %s. Type help\n", cmd.c_str());
  }
}

std::string input;

}  // namespace

void setup() {
  Serial.begin(115200);
  load();
  for (int j = 0; j < kJoints; j++) {
    pinMode(kGpio[j], OUTPUT);
    digitalWrite(kGpio[j], LOW);  // no pulses: the servos stay limp until a command
  }
  delay(1500);
  Serial.printf("\r\nPower Loader backpack %s, after %s. Type help and press Enter\n", BACKPACK_VERSION,
                restart_reason());
  if (!calibrated()) Serial.println("Not calibrated yet: start with cal rs");
  store.begin("backpack", false);
  follow_on = store.isKey("follow") ? store.getBool("follow", true) : true;
  buddy_name = store.isKey("buddy") ? store.getString("buddy").c_str() : "";
  store.end();
  xTaskCreatePinnedToCore(watch, "watch buddy", 8192, nullptr, 1, nullptr, 0);
  join();
}

void loop() {
  // A terminal such as pio device monitor sends each key as it is typed and shows nothing itself, so echo the keys
  // and take backspace back out of the line.
  while (Serial.available()) {
    const char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (c == '\r' || !input.empty()) Serial.print("\r\n");
      if (!input.empty()) {
        std::lock_guard<std::recursive_mutex> hold(arms_lock);
        command(input);
      }
      input.clear();
    } else if (c == '\b' || c == 0x7f) {
      if (!input.empty()) {
        input.pop_back();
        Serial.print("\b \b");
      }
    } else if (c >= ' ' && c < 0x7f && input.size() < 120) {
      input += c;
      Serial.print(c);
    }
  }
  network();
  static uint32_t next = 0;
  const uint32_t ms = millis();
  if (static_cast<int32_t>(ms - next) >= 0) {
    next = ms + kFrameMs;
    std::lock_guard<std::recursive_mutex> hold(arms_lock);
    follow_step(ms);
    frame(ms);
  }
}
