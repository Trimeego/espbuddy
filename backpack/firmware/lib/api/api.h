// The backpack's HTTP API, apart from the network: which requests may reach it, and what a request asks for.
// Tested on the computer (test/test_api). See plans/backpack-plan.md, phase 2.
#pragma once
#include <ArduinoJson.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "arm.h"

namespace api {

constexpr const char *kHostname = "powerloader";  // http://powerloader.local

// Other websites must not move the arms through a visitor's browser. By the backpack's real address, they would send
// their own Origin; by a name of theirs that points here, they would send that name as Host. So the Host must be the
// backpack's name or address, and a POST from a browser must come from the backpack's own page.
bool allowed(std::string_view method, std::string_view host, std::string_view origin, std::string_view address);

// What POST /api/pose asks for: {"pose": "raise"}, {"gesture": "wave"}, or {"right": {"upper": 20, "fore": 25}} with
// either arm or both, an arm left out staying as it is. "speed" (degrees a second) may come with any of them.
struct Request {
  std::vector<arm::Step> steps;
  std::optional<float> speed;
};
struct Parsed {
  std::optional<Request> request;
  std::string error;  // why not, when there is no request
};
Parsed parse_pose(std::string_view body, const arm::Arms &now);

// GET /api/state: the pose the arms are in, and whether they are moving or let go.
void state(JsonObject out, const arm::Arms &now, bool moving, bool driven);

// GET /api/info: the firmware, whether it is calibrated, and the poses and gestures it knows.
void info(JsonObject out, const char *version, bool calibrated, float speed);

}  // namespace api
