// Joining networks, the hotspot, its name lookups, and settings.
#include <cstdio>
#include <cstring>

#include "connection.h"
#include "device_settings.h"
#include "dns.h"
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
  CHECK(s.name == "desk-2" && s.orientation == 90 && s.brightness == 40 && s.idle_minutes == 0 && s.default_character == "classic_bot");
  for (const char *bad : {R"({"name":"Desk"})", R"({"name":"-a"})", R"({"name":""})", R"({"name":7})"}) CHECK(change(bad) == "name");
  for (const char *bad : {R"({"orientation":45})", R"({"orientation":360})", R"({"orientation":"90"})"}) CHECK(change(bad) == "orientation");
  CHECK(change(R"({"brightness":0})") == "brightness" && change(R"({"idle_minutes":1.5})") == "idle_minutes" && change(R"({"x":1})") == "x");
  CHECK(change(R"({"brightness":50,"name":"B!"})") == "name" && s.brightness == 40);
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

int main() {
  notices();
  joining();
  names();
  settings();
  std::printf("network: %d failures\n", failures);
  return failures > 0;
}
