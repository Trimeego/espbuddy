// The backpack as an MCP server, so agents such as Claude can move the arms as a tool (plans/backpack-plan.md,
// phase 4). The same transport as Buddy's (docs/decisions/0006-mcp.md): each POST to /mcp carries one JSON-RPC message,
// and the reply is one JSON object, or nothing for a notification. No sessions. Tested on the computer (test/test_mcp).
#pragma once
#include <ArduinoJson.h>

#include <functional>
#include <string>
#include <string_view>

namespace mcp {

struct Tools {
  // Plays what a POST /api/pose body asks for. Returns why not, or "" once the arms have started.
  std::function<std::string(const std::string &body)> pose;
  std::function<void(JsonObject state)> state;  // what GET /api/state gives
  std::string version;
};

struct Reply {
  int status = 200;  // 200 with a body, 202 with none, 400
  std::string body;
};

Reply handle(std::string_view request, const Tools &tools);

extern const char kInstructions[];  // to the agent, when it connects

}  // namespace mcp
