#include <unity.h>

#include "api.h"

using namespace api;

void setUp() {}
void tearDown() {}

void only_its_own_name_or_address() {
  TEST_ASSERT_TRUE(allowed("GET", "powerloader.local", "", "192.168.1.40"));
  TEST_ASSERT_TRUE(allowed("GET", "PowerLoader.local:80", "", "192.168.1.40"));
  TEST_ASSERT_TRUE(allowed("POST", "192.168.1.40", "", "192.168.1.40"));        // curl sends no Origin
  TEST_ASSERT_FALSE(allowed("GET", "evil.example", "", "192.168.1.40"));        // a name pointed here
  TEST_ASSERT_FALSE(allowed("POST", "192.168.1.40", "http://evil.example", "192.168.1.40"));
  TEST_ASSERT_TRUE(allowed("POST", "powerloader.local", "http://powerloader.local", "192.168.1.40"));
  TEST_ASSERT_FALSE(allowed("GET", "", "", ""));
}

void a_pose_a_gesture_or_arms() {
  arm::Arms now;
  auto p = parse_pose(R"({"pose": "raise"})", now);
  TEST_ASSERT_TRUE(p.request.has_value());
  TEST_ASSERT_EQUAL(1, p.request->steps.size());
  auto g = parse_pose(R"({"gesture": "wave", "speed": 60})", now);
  TEST_ASSERT_TRUE(g.request.has_value());
  TEST_ASSERT_TRUE(g.request->steps.size() > 1);
  TEST_ASSERT_EQUAL_FLOAT(60, *g.request->speed);
  auto a = parse_pose(R"({"right": {"upper": 20}})", now);  // forearm and left arm stay as they are
  TEST_ASSERT_TRUE(a.request.has_value());
  TEST_ASSERT_EQUAL_FLOAT(20, a.request->steps[0].arms.right.upper);
  TEST_ASSERT_EQUAL_FLOAT(0, a.request->steps[0].arms.right.fore);
  TEST_ASSERT_EQUAL_FLOAT(-25, a.request->steps[0].arms.left.upper);
}

void a_bad_request_says_why() {
  arm::Arms now;
  const char *bad[] = {"", "[]", R"({"pose": "moonwalk"})", R"({"gesture": "moonwalk"})", R"({})",
                       R"({"pose": "rest", "gesture": "wave"})", R"({"right": {"upper": 80, "fore": 0}})",
                       R"({"right": {"upper": "high"}})", R"({"pose": "rest", "speed": 1000})"};
  for (const char *b : bad) {
    auto r = parse_pose(b, now);
    TEST_ASSERT_FALSE_MESSAGE(r.request.has_value(), b);
    TEST_ASSERT_FALSE_MESSAGE(r.error.empty(), b);
  }
}

void state_and_info() {
  JsonDocument d;
  state(d.to<JsonObject>(), arm::Arms{}, false, true);
  TEST_ASSERT_EQUAL_FLOAT(-25, d["right"]["upper"].as<float>());
  TEST_ASSERT_TRUE(d["driven"].as<bool>());
  JsonDocument i;
  info(i.to<JsonObject>(), "0.1.0", true, 90);
  TEST_ASSERT_EQUAL(arm::kPoses.size(), i["poses"].size());
  TEST_ASSERT_EQUAL_STRING("wave", i["gestures"][0]["name"]);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(only_its_own_name_or_address);
  RUN_TEST(a_pose_a_gesture_or_arms);
  RUN_TEST(a_bad_request_says_why);
  RUN_TEST(state_and_info);
  return UNITY_END();
}
