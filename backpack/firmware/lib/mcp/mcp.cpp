#include "mcp.h"

#include "arm.h"

namespace mcp {

const char kInstructions[] =
    "The Power Loader backpack is on the back of ESPBuddy, the face on the user's desk: two arms, each with a shoulder "
    "and an elbow. The arms already act out Buddy's face: when you show a feeling with Buddy's express tool, the arms "
    "follow by themselves. Use these tools only for physical moments a face can't carry: wave hello or goodbye, pickup "
    "when you take on a heavy task, flex after a hard-won fix, point at something, cheer a big success. One move for a "
    "moment, not one for every step. A move you send wins over Buddy's faces for 30 seconds, then the arms follow "
    "Buddy again. Gestures end back at rest; poses hold for up to a minute. Do not mention the backpack to the user "
    "unless they ask about it.";

namespace {

constexpr const char *kVersions[] = {"2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05"};

Reply answer(int status, JsonDocument &reply) {
  Reply r{status, ""};
  serializeJson(reply, r.body);
  return r;
}

Reply error(JsonVariantConst id, int code, const char *message, int status = 200) {
  JsonDocument reply;
  reply["jsonrpc"] = "2.0";
  reply["id"] = id;
  reply["error"]["code"] = code;
  reply["error"]["message"] = message;
  return answer(status, reply);
}

void text(JsonObject result, const std::string &words) {
  JsonObject item = result["content"].to<JsonArray>().add<JsonObject>();
  item["type"] = "text";
  item["text"] = words;
}

void speed(JsonObject p) {
  p["speed"]["type"] = "number";
  p["speed"]["minimum"] = 10;
  p["speed"]["maximum"] = 240;
  p["speed"]["description"] = "Degrees a second for this move. Optional: the backpack's own speed otherwise.";
}

void arm_schema(JsonObject a, const char *which) {
  a["type"] = "object";
  a["description"] = std::string("Buddy's ") + which + " arm. Leave it out to keep it where it is.";
  a["properties"]["upper"]["type"] = "number";
  a["properties"]["upper"]["description"] = "Upper arm, degrees above pointing straight forward: -70 down to 60 up.";
  a["properties"]["fore"]["type"] = "number";
  a["properties"]["fore"]["description"] = "Forearm, degrees above pointing straight forward, on its own.";
}

void list_tools(JsonObject result) {
  JsonArray tools = result["tools"].to<JsonArray>();
  std::string about;

  JsonObject t = tools.add<JsonObject>();
  t["name"] = "gesture";
  t["title"] = "Play a gesture with the backpack's arms";
  for (const auto &g : arm::kGestures) about += std::string(about.empty() ? "" : "; ") + g.name + ": " + g.about;
  t["description"] = "A short movement of both arms, ending back at rest. " + about + ".";
  JsonObject p = t["inputSchema"]["properties"].to<JsonObject>();
  t["inputSchema"]["type"] = "object";
  p["name"]["type"] = "string";
  for (const auto &g : arm::kGestures) p["name"]["enum"].add(g.name);
  speed(p);
  t["inputSchema"]["required"].add("name");
  t["inputSchema"]["additionalProperties"] = false;

  t = tools.add<JsonObject>();
  t["name"] = "pose";
  t["title"] = "Hold a pose with the backpack's arms";
  about.clear();
  for (const auto &n : arm::kPoses) about += std::string(about.empty() ? "" : "; ") + n.name + ": " + n.about;
  t["description"] = "Moves both arms to a pose and holds it, for up to a minute. " + about + ".";
  t["inputSchema"]["type"] = "object";
  p = t["inputSchema"]["properties"].to<JsonObject>();
  p["name"]["type"] = "string";
  for (const auto &n : arm::kPoses) p["name"]["enum"].add(n.name);
  speed(p);
  t["inputSchema"]["required"].add("name");
  t["inputSchema"]["additionalProperties"] = false;

  t = tools.add<JsonObject>();
  t["name"] = "move";
  t["title"] = "Move the backpack's arms to angles";
  t["description"] = "Moves either arm or both to the angles given. Not every pair of angles is safe for the arm's "
                     "linkage: an unsafe one is refused, with nothing moved. The named poses are easier.";
  t["inputSchema"]["type"] = "object";
  p = t["inputSchema"]["properties"].to<JsonObject>();
  arm_schema(p["right"].to<JsonObject>(), "right");
  arm_schema(p["left"].to<JsonObject>(), "left");
  speed(p);
  t["inputSchema"]["additionalProperties"] = false;

  t = tools.add<JsonObject>();
  t["name"] = "get_state";
  t["title"] = "See the backpack's arms";
  t["description"] = "Where the arms are, whether they are moving, and which buddy they follow and what it feels.";
  t["inputSchema"]["type"] = "object";
  t["annotations"]["readOnlyHint"] = true;
}

bool call(JsonObjectConst params, JsonObject result, const Tools &tools) {
  const std::string name = params["name"] | "";
  JsonObjectConst args = params["arguments"];
  JsonDocument body;
  if (name == "gesture" || name == "pose") {
    body[name] = args["name"];
    if (!args["speed"].isNull()) body["speed"] = args["speed"];
  } else if (name == "move") {
    for (const char *k : {"right", "left", "speed"})
      if (!args[k].isNull()) body[k] = args[k];
  } else if (name == "get_state") {
    JsonDocument s;
    tools.state(s.to<JsonObject>());
    std::string words;
    serializeJson(s, words);
    text(result, words);
    return true;
  } else {
    return false;
  }
  std::string request;
  serializeJson(body, request);
  const std::string why = tools.pose(request);
  if (!why.empty()) {
    text(result, why + ". Nothing moved.");
    result["isError"] = true;
  } else {
    text(result, name == "move" ? "Moving." : "Playing " + std::string(args["name"] | "") + ".");
  }
  return true;
}

}  // namespace

Reply handle(std::string_view request, const Tools &tools) {
  JsonDocument message;
  if (deserializeJson(message, request.data(), request.size()) || !message.is<JsonObject>())
    return error(JsonVariantConst(), -32700, "Send one JSON-RPC message as a JSON object", 400);
  const JsonVariantConst id = message["id"];
  const std::string method = message["method"] | "";
  if (method.empty())
    return message["result"].isNull() && message["error"].isNull() ? error(id, -32600, "No method", 400) : Reply{202, ""};
  if (id.isNull()) return Reply{202, ""};  // a notification, such as notifications/initialized

  JsonDocument reply;
  reply["jsonrpc"] = "2.0";
  reply["id"] = id;
  JsonObject result = reply["result"].to<JsonObject>();
  if (method == "initialize") {
    const std::string asked = message["params"]["protocolVersion"] | "";
    const char *version = kVersions[0];
    for (const char *v : kVersions)
      if (asked == v) version = v;
    result["protocolVersion"] = version;
    result["capabilities"]["tools"]["listChanged"] = false;
    result["serverInfo"]["name"] = "powerloader";
    result["serverInfo"]["title"] = "Power Loader backpack";
    result["serverInfo"]["version"] = tools.version;
    result["instructions"] = kInstructions;
  } else if (method == "ping") {
  } else if (method == "tools/list") {
    list_tools(result);
  } else if (method == "tools/call") {
    if (!call(message["params"], result, tools)) return error(id, -32602, "There is no tool by that name");
  } else {
    return error(id, -32601, "Not a method this server has");
  }
  return answer(200, reply);
}

}  // namespace mcp
