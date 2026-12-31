#include <unity.h>

#include <string>

#include "mcp.h"

using namespace mcp;

void setUp() {}
void tearDown() {}

std::string sent;  // the last body the pose tool was given
Tools tools() {
  Tools t;
  t.pose = [](const std::string &b) {
    sent = b;
    return b.find("moonwalk") != std::string::npos ? std::string("no pose called \"moonwalk\"") : std::string();
  };
  t.state = [](JsonObject s) { s["moving"] = false; };
  t.version = "0.4.0";
  return t;
}

JsonDocument parse(const Reply &r) {
  JsonDocument d;
  deserializeJson(d, r.body);
  return d;
}

void initializes_with_the_clients_version() {
  auto d = parse(handle(R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18"}})",
                        tools()));
  TEST_ASSERT_EQUAL_STRING("2025-06-18", d["result"]["protocolVersion"]);
  TEST_ASSERT_EQUAL_STRING("powerloader", d["result"]["serverInfo"]["name"]);
  TEST_ASSERT_TRUE(std::string(d["result"]["instructions"] | "").find("express") != std::string::npos);
}

void lists_four_tools() {
  auto d = parse(handle(R"({"jsonrpc":"2.0","id":2,"method":"tools/list"})", tools()));
  JsonArray t = d["result"]["tools"];
  TEST_ASSERT_EQUAL(4, t.size());
  TEST_ASSERT_EQUAL_STRING("gesture", t[0]["name"]);
  TEST_ASSERT_EQUAL_STRING("wave", t[0]["inputSchema"]["properties"]["name"]["enum"][0]);
}

void a_call_becomes_a_pose_request() {
  auto d = parse(handle(
      R"({"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"gesture","arguments":{"name":"wave","speed":60}}})",
      tools()));
  TEST_ASSERT_EQUAL_STRING(R"({"gesture":"wave","speed":60})", sent.c_str());
  TEST_ASSERT_FALSE(d["result"]["isError"] | false);
  handle(R"({"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"move","arguments":{"right":{"upper":20}}}})",
         tools());
  TEST_ASSERT_EQUAL_STRING(R"({"right":{"upper":20}})", sent.c_str());
}

void a_refusal_is_a_tool_error() {
  auto d = parse(handle(
      R"({"jsonrpc":"2.0","id":5,"method":"tools/call","params":{"name":"pose","arguments":{"name":"moonwalk"}}})", tools()));
  TEST_ASSERT_TRUE(d["result"]["isError"] | false);
  TEST_ASSERT_TRUE(std::string(d["result"]["content"][0]["text"] | "").find("Nothing moved") != std::string::npos);
}

void notifications_and_mistakes() {
  TEST_ASSERT_EQUAL(202, handle(R"({"jsonrpc":"2.0","method":"notifications/initialized"})", tools()).status);
  TEST_ASSERT_EQUAL(400, handle("nonsense", tools()).status);
  auto d = parse(handle(R"({"jsonrpc":"2.0","id":6,"method":"tools/call","params":{"name":"fly"}})", tools()));
  TEST_ASSERT_EQUAL(-32602, d["error"]["code"].as<int>());
  d = parse(handle(R"({"jsonrpc":"2.0","id":7,"method":"resources/list"})", tools()));
  TEST_ASSERT_EQUAL(-32601, d["error"]["code"].as<int>());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(initializes_with_the_clients_version);
  RUN_TEST(lists_four_tools);
  RUN_TEST(a_call_becomes_a_pose_request);
  RUN_TEST(a_refusal_is_a_tool_error);
  RUN_TEST(notifications_and_mistakes);
  return UNITY_END();
}
