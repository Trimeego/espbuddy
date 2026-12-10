// The Model Context Protocol, so agents such as Claude can drive the face as a tool. Streamable HTTP without streams:
// each POST to /mcp carries one JSON-RPC message, and the reply is one JSON object, or nothing for a notification.
// No sessions: every request stands alone. See docs/api.md, "Connect an agent".
#pragma once
#include <ArduinoJson.h>

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "recipe.h"

namespace mcp {

// What the tools do, given by the web server so this file needs no device.
struct Tools {
  // Shows a message as POST /api/express does. Returns why nothing changed, if it did not; writes what now shows.
  std::function<std::optional<Problem>(JsonObjectConst message, JsonObject state, std::vector<Problem> &warnings)> express;
  std::function<void(JsonObject state)> state;            // what shows, as GET /api/state
  std::function<void(JsonArray characters)> characters;   // each with its id and name
  // Checks for a new release now and writes what GET /api/update gives. Returns whether the check finished in time.
  std::function<bool(JsonObject update)> check_updates;
  // Starts installing the latest release. Returns why it can't, or "" once it has started; writes GET /api/update.
  std::function<std::string(JsonObject update)> install_update;
  std::function<void(JsonObject sky)> sky;                // what GET /api/sky gives: passes, the moon, any problem
  std::function<void(JsonObject games)> games;            // what GET /api/games gives: teams, next games, live games
  std::string version;                                    // the firmware's
};

struct Reply {
  int status = 200;  // 200 with a body, 202 with none (a notification or a response from the client), 400
  std::string body;
};

Reply handle(std::string_view request, const Tools &tools);

// The server's instructions to the agent, sent when it connects. Also shown in the app.
extern const char kInstructions[];

}  // namespace mcp
