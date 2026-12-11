// Joining networks, the hotspot, its name lookups, and settings.
#include <cmath>
#include <ctime>
#include <cstdio>
#include <cstring>

#include "connection.h"
#include "device_settings.h"
#include "dns.h"
#include "peers.h"
#include "face.h"
#include "motion.h"

namespace {

int failures = 0;

#define CHECK(condition) \
  if (!(condition)) failures++, std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #condition)

// A device among networks that accept certain passwords. An attempt takes 2 seconds.
struct World {
  Connection c;
  std::string reachable, password = "right";  // the one network that works
  double now = 0, done = 0;
  std::optional<Network> joining;
  std::string on;
  int attempts = 0, saves = 0;

  void run(double seconds) {
    for (const double end = now + seconds; now < end; now += .25) {
      const char *failure = nullptr;
      if (!on.empty() && on != reachable) on.clear(), failure = "lost";
      if (joining && now >= done) {
        if (joining->name == reachable && joining->password == password) on = reachable;
        else failure = "wrong password";
        joining.reset();
      }
      const auto action = c.step(now, !on.empty(), failure);
      saves += action.save;
      if (action.connect) {
        joining = action.connect;
        on.clear();
        done = now + 2;
        attempts++;
      }
    }
  }
};

void joining() {
  World w{.c = Connection({})};
  w.run(60);
  CHECK(w.c.hotspot() && w.attempts == 0);

  // First setup, with a wrong password and then the right one.
  w.reachable = "home";
  w.c.join({"home", "wrong"}, w.now);
  w.run(20);
  CHECK(w.c.hotspot() && w.saves == 0 && !w.c.saved() && w.c.problem() == "Could not join: wrong password");
  w.c.join({"home", "right"}, w.now);
  w.run(5);
  CHECK(w.on == "home" && w.saves == 1 && w.c.just_joined() && w.c.hotspot() && w.c.problem().empty());
  w.run(15);
  CHECK(!w.c.hotspot() && !w.c.just_joined());

  // A change that fails goes back to the old network.
  w.c.join({"cafe", "x"}, w.now);
  w.run(30);
  CHECK(w.on == "home" && w.c.saved()->name == "home" && w.saves == 1 && !w.c.problem().empty() && !w.c.hotspot());

  // The router is off for an hour: the hotspot opens after 5 minutes, and closes when the network is back.
  w.reachable = "";
  w.run(240);
  CHECK(!w.c.hotspot());
  w.run(120);
  CHECK(w.c.hotspot());
  w.attempts = 0;
  w.run(3000);
  CHECK(w.attempts > 80 && w.attempts < 110);
  w.reachable = "home";
  w.run(40);
  CHECK(w.on == "home" && !w.c.hotspot() && !w.c.just_joined());

  w.c.open_hotspot();
  w.run(100);
  CHECK(w.c.hotspot() && w.on == "home");
  w.c.join({"home", "right"}, w.now);
  w.run(20);
  CHECK(!w.c.hotspot() && w.on == "home");

  // A doze turns Wi-Fi off for hours. Waking tries the network at once, and does not open the hotspot.
  w.on.clear();
  w.now += 6 * 3600;
  w.c.resume(w.now);
  w.attempts = 0;
  w.run(.5);
  CHECK(!w.c.hotspot() && w.attempts == 1);
  w.run(10);
  CHECK(w.on == "home" && !w.c.hotspot() && !w.c.just_joined());
}

void names() {
  const uint8_t address[4] = {10, 1, 2, 3};
  uint8_t query[64] = {7, 8, 1, 0, 0, 1, 0, 0, 0, 0, 0, 1, 2, 'h', 'i', 3, 'c', 'o', 'm', 0, 0, 1, 0, 1, 99, 99}, copy[64];
  std::memcpy(copy, query, sizeof copy);
  CHECK(answer_dns(copy, 26, sizeof copy, address) == 24 + 16 && copy[7] == 1 && copy[11] == 0 && copy[2] & 0x80);
  CHECK(std::memcmp(copy + 36, address, 4) == 0);
  std::memcpy(copy, query, sizeof copy);
  copy[21] = 28;  // asks for IPv6
  CHECK(answer_dns(copy, 24, sizeof copy, address) == 24 && copy[7] == 0);
  for (size_t size = 0; size < 24; size++) {  // cut off anywhere
    std::memcpy(copy, query, sizeof copy);
    CHECK(answer_dns(copy, size, sizeof copy, address) == 0);
  }
  std::memcpy(copy, query, sizeof copy);
  CHECK(answer_dns(copy, 24, 30, address) == 0);
  copy[12] = 0xC0;  // points elsewhere
  CHECK(answer_dns(copy, 24, sizeof copy, address) == 0);
}

void settings() {
  Settings s;
  const auto change = [&](const char *json) {
    JsonDocument doc;
    CHECK(!deserializeJson(doc, json));
    const auto problem = read_settings(doc.as<JsonObjectConst>(), s);
    return problem ? problem->field : "";
  };
  CHECK(change(R"({"name":"desk-2","orientation":90,"brightness":40,"idle_minutes":0})") == "");
  CHECK(s.name == "desk-2" && s.orientation == 90 && s.brightness == 40 && s.idle_minutes == 0 && s.default_character == "buddy_duck");
  for (const char *bad : {R"({"name":"Desk"})", R"({"name":"-a"})", R"({"name":""})", R"({"name":7})"}) CHECK(change(bad) == "name");
  for (const char *bad : {R"({"orientation":45})", R"({"orientation":360})", R"({"orientation":"90"})"}) CHECK(change(bad) == "orientation");
  CHECK(change(R"({"brightness":0})") == "brightness" && change(R"({"idle_minutes":1.5})") == "idle_minutes" && change(R"({"x":1})") == "x");
  CHECK(change(R"({"brightness":50,"name":"B!"})") == "name" && s.brightness == 40);
  CHECK(!s.repeats_wake && change(R"({"repeats_wake":true})") == "" && s.repeats_wake && change(R"({"repeats_wake":1})") == "repeats_wake");

  // Self-update: on by default, and another manifest only over https.
  CHECK(s.auto_update && s.update_manifest.empty());
  CHECK(change(R"({"auto_update":false})") == "" && !s.auto_update);
  CHECK(change(R"({"auto_update":"no"})") == "auto_update" && !s.auto_update);
  CHECK(change(R"({"update_manifest":"https://github.com/Trimeego/espbuddy/releases/download/v1.1.0-beta.1/manifest.json"})") == "");
  CHECK(change(R"({"update_manifest":"http://192.168.1.5/manifest.json"})") == "");   // a test server; images are still signed
  CHECK(change(R"({"update_manifest":"ftp://example.com/m.json"})") == "update_manifest" && s.update_manifest.starts_with("http://"));
  CHECK(change(R"({"update_manifest":""})") == "" && s.update_manifest.empty());
  {
    JsonDocument saved;
    write_settings(s, saved.to<JsonObject>());
    Settings restarted;
    CHECK(!read_settings(saved.as<JsonObjectConst>(), restarted) && !restarted.auto_update && restarted.repeats_wake);
  }
  // Sounds: on, quiet, at 85 by default; kept across a restart.
  CHECK(s.sound && s.sound_quiet && s.volume == 85);
  CHECK(change(R"({"volume":101})") == "volume" && s.volume == 85);
  CHECK(change(R"({"sound":"loud"})") == "sound" && s.sound);
  CHECK(change(R"({"sound":false,"sound_quiet":false,"volume":40})") == "");
  {
    JsonDocument saved;
    write_settings(s, saved.to<JsonObject>());
    Settings restarted;
    CHECK(!read_settings(saved.as<JsonObjectConst>(), restarted) && !restarted.sound && !restarted.sound_quiet && restarted.volume == 40);
  }
  CHECK(change(R"({"sound":true,"sound_quiet":true,"volume":85})") == "");
  CHECK(change(R"({"auto_update":true})") == "");

  // The sky: off by default; a minimum height, the way the screen faces, and waking.
  CHECK(!s.sky && s.sky_min_height == 25 && s.sky_facing.empty() && !s.sky_wake);
  CHECK(change(R"({"sky":true,"sky_min_height":40,"sky_facing":"NW","sky_wake":true})") == "" && s.sky && s.sky_min_height == 40);
  CHECK(s.sky_facing == "NW" && s.sky_wake);
  for (const char *bad : {R"({"sky_min_height":5})", R"({"sky_min_height":81})", R"({"sky_min_height":30.5})"}) CHECK(change(bad) == "sky_min_height");
  for (const char *bad : {R"({"sky_facing":"NNW"})", R"({"sky_facing":"north"})", R"({"sky_facing":0})"}) CHECK(change(bad) == "sky_facing");
  CHECK(change(R"({"sky":"yes"})") == "sky" && change(R"({"sky_facing":""})") == "" && s.sky_facing.empty());
  {
    JsonDocument saved;
    write_settings(s, saved.to<JsonObject>());
    Settings restarted;
    CHECK(!read_settings(saved.as<JsonObjectConst>(), restarted) && restarted.sky && restarted.sky_min_height == 40 && restarted.sky_wake);
  }

  // Game day: no teams by default; up to three, each a known league and an id, none twice; the TV's delay.
  CHECK(s.games_teams.empty() && s.games_delay == 0 && !s.games_spoilers && s.games_wake);
  CHECK(change(R"({"games_teams":[{"league":"hockey/nhl","team":"12"},{"league":"football/nfl","team":"19"}],"games_delay":45,"games_spoilers":true})") == "");
  CHECK(s.games_teams.size() == 2 && s.games_teams[0].league == "hockey/nhl" && s.games_teams[1].team == "19" && s.games_delay == 45 && s.games_spoilers);
  for (const char *bad : {R"({"games_teams":[{"league":"cricket/ipl","team":"1"}]})", R"({"games_teams":[{"league":"hockey/nhl","team":""}]})",
                          R"({"games_teams":[{"league":"hockey/nhl","team":"1"},{"league":"hockey/nhl","team":"1"}]})",
                          R"({"games_teams":[{"league":"hockey/nhl","team":"1"},{"league":"hockey/nhl","team":"2"},{"league":"hockey/nhl","team":"3"},{"league":"hockey/nhl","team":"4"}]})",
                          R"({"games_teams":{"league":"hockey/nhl","team":"1"}})", R"({"games_teams":[{"league":"hockey/nhl","team":"1/../2"}]})",
                          R"({"games_teams":[{"league":"hockey/nhl","team":"1","x":2}]})"})
    CHECK(change(bad) == "games_teams");
  CHECK(s.games_teams.size() == 2);
  CHECK(change(R"({"games_delay":181})") == "games_delay" && change(R"({"games_wake":1})") == "games_wake");
  {
    JsonDocument saved;
    write_settings(s, saved.to<JsonObject>());
    Settings restarted;
    CHECK(!read_settings(saved.as<JsonObjectConst>(), restarted) && restarted.games_teams == s.games_teams && restarted.games_delay == 45);
    CHECK(restarted.games_spoilers && restarted.games_wake);
  }
  CHECK(change(R"({"games_teams":[],"games_delay":0,"games_spoilers":false})") == "" && s.games_teams.empty());

  // Weather.
  CHECK(!s.weather && s.weather_units == 'f' && s.weather_hot == 85 && s.weather_cold == 40 && s.weather_windy == 20);
  CHECK(change(R"({"weather":true,"weather_place":"Paris, Île-de-France, FR","weather_lat":48.8534,"weather_lon":2.3488})") == "");
  CHECK(s.weather && s.weather_place == "Paris, Île-de-France, FR" && std::fabs(s.weather_lat - 48.8534) < 1e-4 && std::fabs(s.weather_lon - 2.3488) < 1e-4);
  CHECK(change(R"({"weather_units":"c"})") == "" && s.weather_units == 'c' && s.weather_hot == 29.4444 && s.weather_cold == 4.4444 && s.weather_windy == 32.1869);
  CHECK(change(R"({"weather_units":"f"})") == "" && s.weather_hot == 85 && s.weather_cold == 40 && s.weather_windy == 20);
  // Back and forth gives the same limits again.
  for (int tenths = -400; tenths < 1400; tenths++) {
    const double f = tenths / 10.0;
    Settings t;
    t.weather_hot = 140, t.weather_cold = f;
    JsonDocument c, back;
    c["weather_units"] = "c";
    back["weather_units"] = "f";
    CHECK(!read_settings(c.as<JsonObjectConst>(), t) && !read_settings(back.as<JsonObjectConst>(), t) && t.weather_cold == f);
  }
  for (int mph = 1; mph <= 150; mph++) {
    Settings t;
    t.weather_windy = mph;
    JsonDocument c, back;
    c["weather_units"] = "c";
    back["weather_units"] = "f";
    CHECK(!read_settings(c.as<JsonObjectConst>(), t) && !read_settings(back.as<JsonObjectConst>(), t) && t.weather_windy == mph);
  }
  // Limits at either end of their range stay valid in the other units, and are read back after a restart.
  for (const char *extreme : {R"({"weather_hot":140,"weather_cold":-40,"weather_windy":150})", R"({"weather_hot":-39,"weather_cold":-40,"weather_windy":1})"})
    for (const char *units : {"c", "f"}) {
      Settings t;
      JsonDocument set, change_units, saved;
      CHECK(!deserializeJson(set, extreme) && !read_settings(set.as<JsonObjectConst>(), t));
      if (std::string_view(units) == "f") {
        JsonDocument c;
        c["weather_units"] = "c";
        CHECK(!read_settings(c.as<JsonObjectConst>(), t));
      }
      change_units["weather_units"] = units;
      CHECK(!read_settings(change_units.as<JsonObjectConst>(), t));
      write_settings(t, saved.to<JsonObject>());
      Settings restarted;
      CHECK(!read_settings(saved.as<JsonObjectConst>(), restarted) && restarted.weather_windy == t.weather_windy && restarted.weather_hot == t.weather_hot);
    }
  // The time zone: a name from the tz database, or "" for UTC.
  CHECK(change(R"({"time_zone":"America/Chicago"})") == "" && s.time_zone == "America/Chicago");
  for (const char *bad : {R"({"time_zone":"Mars/Olympus"})", R"({"time_zone":"america/chicago"})", R"({"time_zone":7})"}) CHECK(change(bad) == "time_zone");
  CHECK(s.time_zone == "America/Chicago" && change(R"({"time_zone":""})") == "" && s.time_zone.empty());
  CHECK(std::string_view(time_zone_rule("")) == "UTC0" && std::string_view(time_zone_rule("Europe/Paris")) == "CET-1CEST,M3.5.0,M10.5.0/3" && !time_zone_rule("Paris"));
  {
    // Either side of the change to daylight saving time in Chicago, 9 March 2025 at 2 am.
    setenv("TZ", time_zone_rule("America/Chicago"), 1);
    tzset();
    const auto hour = [](time_t t) { tm local; localtime_r(&t, &local); return local.tm_hour; };
    CHECK(hour(1741503600) == 1 && hour(1741507200) == 3);  // 07:00 and 08:00 UTC
    setenv("TZ", "UTC0", 1);
    tzset();
  }
  // The settings page shows a tenth: 1.6 km/h stands for the lowest, 1.6093.
  CHECK(change(R"({"weather_units":"c","weather_windy":1.6})") == "" && s.weather_windy == 1.6093);
  CHECK(change(R"({"weather_windy":1.5})") == "weather_windy");
  CHECK(change(R"({"weather_units":"f","weather_windy":20})") == "");
  CHECK(change(R"({"weather_units":"c","weather_hot":30})") == "" && s.weather_hot == 30 && s.weather_cold == 4.4444);
  CHECK(change(R"({"weather_units":"f"})") == "" && s.weather_hot == 86 && s.weather_cold == 40 && s.weather_windy == 20);
  CHECK(change(R"({"weather_units":"k"})") == "weather_units" && change(R"({"weather_units":1})") == "weather_units");
  CHECK(change(R"({"weather_lat":91})") == "weather_lat" && change(R"({"weather_lon":"1"})") == "weather_lon");
  CHECK(change(R"({"weather_hot":141})") == "weather_hot" && change(R"({"weather_windy":0})") == "weather_windy");
  CHECK(change(R"({"weather_cold":90})") == "weather_cold" && s.weather_cold == 40);  // must stay below hot
  CHECK(change(R"({"weather":"yes"})") == "weather" && change(R"({"weather_reactions":1})") == "weather_reactions");
  CHECK(change(R"({"weather_place":7})") == "weather_place");
  CHECK(change(R"({"weather_units":"c","weather_hot":61})") == "weather_hot" && s.weather_units == 'f');  // 60 °C is the most
  // Buddy mode: off unless chosen, with its day in minutes after midnight.
  CHECK(!Settings{}.buddy_mode);
  CHECK(change(R"({"buddy_mode":true,"wake_time":390,"bedtime":1380})") == "" && s.buddy_mode && s.wake_time == 390 && s.bedtime == 1380);
  CHECK(change(R"({"buddy_mode":"on"})") == "buddy_mode" && change(R"({"bedtime":1440})") == "bedtime" && change(R"({"wake_time":-1})") == "wake_time");
  CHECK(change(R"({"bedtime":390})") == "bedtime" && s.bedtime == 1380);  // not the same as waking
  JsonDocument out;
  write_settings(s, out.to<JsonObject>());
  Settings back;
  CHECK(!read_settings(out.as<JsonObjectConst>(), back) && back.weather_hot == s.weather_hot && back.weather_place == s.weather_place && back.buddy_mode && back.bedtime == 1380);
  CHECK(out["weather_units"] == "f" && out["weather_reactions"] == true);
}

// The longest notice fits on the canvas, whatever is showing.
void notices() {
  static face::Canvas canvas;
  for (const face::BuiltIn &b : face::kCharacters)
    for (size_t state = 0; state < std::size(face::kStateNames); state++) {
      for (const std::vector<std::string> &lines : {std::vector<std::string>{"Could not join: wrong password", "To set up, join this Wi-Fi:", "ESPBuddy-88B8", "Password: 88888888"},
                                                    {"Connected. Open", "http://88888888888888888888888888888888.local", "or http://192.168.188.188"}}) {
        face::draw_notice(canvas, b.character, face::pose_for(static_cast<face::State>(state), 1, b.character), 1.3, lines);
        if (!canvas.complete()) failures++, std::printf("FAIL notice on %s, %s: %d edges, %d shapes\n", b.id, face::kStateNames[state], canvas.usage().edges, canvas.usage().shapes);
      }
    }
}

}  // namespace

// Another buddy's page may read the face and send one, and nothing else; a page is a peer's only by its exact address.
void peers() {
  CHECK(open_to_peers("POST", "/api/express") && open_to_peers("OPTIONS", "/api/express"));
  CHECK(open_to_peers("GET", "/api/info") && open_to_peers("GET", "/api/state") && open_to_peers("OPTIONS", "/api/state"));
  CHECK(!open_to_peers("GET", "/api/express") && !open_to_peers("POST", "/api/state"));
  for (const char *path : {"/api/settings", "/api/wifi", "/api/update", "/api/characters/owl", "/api/sound", "/api/mute",
                           "/api/password", "/api/factory-reset", "/api/express/x", "/"}) {
    CHECK(!open_to_peers("POST", path) && !open_to_peers("PATCH", path) && !open_to_peers("OPTIONS", path));
  }
  const std::vector<Peer> list = {{"espbuddy", "192.168.1.20"}, {"wizard_desk", "192.168.1.31"}};
  CHECK(peer_origin("http://espbuddy.local", list) && peer_origin("http://ESPBuddy.LOCAL", list));
  CHECK(peer_origin("http://wizard_desk.local:80", list) && peer_origin("http://192.168.1.31", list));
  CHECK(!peer_origin("https://espbuddy.local", list));      // not how a buddy serves its pages
  CHECK(!peer_origin("http://espbuddy.local:8080", list));  // another program on that machine
  CHECK(!peer_origin("http://espbuddy.local.evil.com", list) && !peer_origin("http://evil.espbuddy.local", list));
  CHECK(!peer_origin("http://espbuddy", list) && !peer_origin("http://192.168.1.2", list) && !peer_origin("http://", list));
  CHECK(!peer_origin("http://user@espbuddy.local", list) && !peer_origin("null", list) && !peer_origin("", list));
  CHECK(!peer_origin("http://espbuddy.local", {}));
}

int main() {
  peers();
  notices();
  joining();
  names();
  settings();
  std::printf("network: %d failures\n", failures);
  return failures > 0;
}
