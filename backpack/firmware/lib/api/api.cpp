#include "api.h"

#include <cctype>
#include <cmath>

namespace api {

namespace {

bool same(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); i++)
    if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
  return true;
}

void pose(JsonObject out, const arm::Pose &p) {
  out["upper"] = std::round(p.upper * 10) / 10;
  out["fore"] = std::round(p.fore * 10) / 10;
}

// One arm from {"upper": u, "fore": f}; either may be left out. Returns false if a value isn't a number.
bool arm_from(JsonVariantConst v, arm::Pose &p) {
  if (v.isNull()) return true;
  if (!v.is<JsonObjectConst>()) return false;
  for (const char *k : {"upper", "fore"}) {
    JsonVariantConst x = v[k];
    if (x.isNull()) continue;
    if (!x.is<float>()) return false;
    (k[0] == 'u' ? p.upper : p.fore) = x.as<float>();
  }
  return true;
}

}  // namespace

bool allowed(std::string_view method, std::string_view host, std::string_view origin, std::string_view address) {
  const std::string_view name = host.substr(0, host.find(':'));
  const std::string local = std::string(kHostname) + ".local";
  if (!(same(name, local) || (!address.empty() && name == address))) return false;
  if (method == "GET" || origin.empty()) return true;
  return same(origin, "http://" + std::string(host));
}

Parsed parse_pose(std::string_view body, const arm::Arms &now) {
  JsonDocument doc;
  if (deserializeJson(doc, body.data(), body.size()) || !doc.is<JsonObjectConst>())
    return {std::nullopt, "send a JSON object, such as {\"pose\": \"raise\"}"};
  Request r;
  if (!doc["speed"].isNull()) {
    if (!doc["speed"].is<float>()) return {std::nullopt, "speed is degrees a second, a number"};
    const float s = doc["speed"].as<float>();
    if (!(s >= 10 && s <= 240)) return {std::nullopt, "speed is from 10 to 240 degrees a second"};
    r.speed = s;
  }
  const bool has_pose = !doc["pose"].isNull(), has_gesture = !doc["gesture"].isNull();
  const bool has_arms = !doc["right"].isNull() || !doc["left"].isNull();
  if (has_pose + has_gesture + has_arms != 1) return {std::nullopt, "send one of pose, gesture, or right and left"};
  if (has_pose) {
    const char *name = doc["pose"] | "";
    const arm::Named *p = arm::find_pose(name);
    if (!p) return {std::nullopt, std::string("no pose called \"") + name + "\": GET /api/info lists them"};
    r.steps = {{p->arms, 0}};
  } else if (has_gesture) {
    const char *name = doc["gesture"] | "";
    const arm::Gesture *g = arm::find_gesture(name);
    if (!g) return {std::nullopt, std::string("no gesture called \"") + name + "\": GET /api/info lists them"};
    r.steps = g->steps;
  } else {
    arm::Arms a = now;
    if (!arm_from(doc["right"], a.right) || !arm_from(doc["left"], a.left))
      return {std::nullopt, "an arm is {\"upper\": degrees, \"fore\": degrees}"};
    if (!arm::reachable(a)) return {std::nullopt, "the arms can't go there safely"};
    r.steps = {{a, 0}};
  }
  return {r, ""};
}

void state(JsonObject out, const arm::Arms &now, bool moving, bool driven) {
  pose(out["right"].to<JsonObject>(), now.right);
  pose(out["left"].to<JsonObject>(), now.left);
  out["moving"] = moving;
  out["driven"] = driven;  // false: the servos are let go
}

void info(JsonObject out, const char *version, bool calibrated, float speed) {
  out["name"] = "Power Loader backpack";
  out["version"] = version;
  out["calibrated"] = calibrated;
  out["speed"] = speed;
  JsonArray poses = out["poses"].to<JsonArray>();
  for (const auto &p : arm::kPoses) {
    JsonObject o = poses.add<JsonObject>();
    o["name"] = p.name;
    o["about"] = p.about;
  }
  JsonArray gestures = out["gestures"].to<JsonArray>();
  for (const auto &g : arm::kGestures) {
    JsonObject o = gestures.add<JsonObject>();
    o["name"] = g.name;
    o["about"] = g.about;
  }
}

}  // namespace api
