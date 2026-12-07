#include "mcp.h"

#include "vocabulary.gen.h"

namespace mcp {

const char kInstructions[] =
    "ESPBuddy is a small display on the user's desk with an animated face. Use it to show how you feel about the "
    "work as it happens, the way a colleague's face would: call express when your mood changes, not on every step.\n"
    "- Starting or working through a task: focused, or thinking while you weigh options.\n"
    "- Something interesting or unexpected: curious or surprised.\n"
    "- Stuck or unsure: confused. Needing the user to decide or act: help, with a short caption saying what you need.\n"
    "- Tests pass or a task is done: happy, or excited for something big. Thanks from the user: love.\n"
    "- Something failed: sad, embarrassed if it was your mistake, error if a tool or build broke.\n"
    "- Waiting on something slow: bored or sleepy, now and then.\n"
    "Captions are one line of up to 64 characters; leave them out unless they add something. Intensity runs from 0 to "
    "1. A face shows until the next one; give duration_ms for one that should pass by itself. Do not mention the "
    "display to the user unless they ask about it.";

namespace {

constexpr const char *kVersions[] = {"2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05"};

// The state and gesture names, from the vocabulary the face is drawn with.
void vocabulary(std::string &states, std::string &gestures, JsonArray gesture_names) {
  JsonDocument filter, catalog;
  filter["states"]["*"]["group"] = true;
  filter["gestures"] = true;
  deserializeJson(catalog, face::kCatalog, DeserializationOption::Filter(filter));
  for (const JsonPairConst s : catalog["states"].as<JsonObjectConst>()) {
    if (!states.empty()) states += ", ";
    states += s.key().c_str();
  }
  for (const JsonPairConst g : catalog["gestures"].as<JsonObjectConst>()) {
    if (!gestures.empty()) gestures += ", ";
    gestures += g.key().c_str();
    gesture_names.add(g.key().c_str());
  }
}

void list_tools(JsonObject result) {
  const JsonArray tools = result["tools"].to<JsonArray>();
  JsonDocument names;
  std::string states, gestures;
  vocabulary(states, gestures, names.to<JsonArray>());

  JsonObject t = tools.add<JsonObject>();
  t["name"] = "express";
  t["title"] = "Show a feeling on Buddy's face";
  t["description"] = "Changes the face on the user's desk display to show how you feel. The face stays until the next "
                     "call, or for duration_ms.";
  JsonObject in = t["inputSchema"].to<JsonObject>();
  in["type"] = "object";
  JsonObject p = in["properties"].to<JsonObject>();
  p["state"]["type"] = "string";
  p["state"]["description"] = "The feeling: " + states + ". Many aliases work too, such as annoyed, proud, worried or success.";
  p["intensity"]["type"] = "number";
  p["intensity"]["minimum"] = 0;
  p["intensity"]["maximum"] = 1;
  p["intensity"]["description"] = "How strongly, from 0 to 1. Defaults to 0.7, or the alias's own.";
  p["caption"]["type"] = "string";
  p["caption"]["maxLength"] = 64;
  p["caption"]["description"] = "One short line under the face. Optional.";
  p["gesture"]["type"] = "string";
  p["gesture"]["enum"] = names.as<JsonArrayConst>();
  p["gesture"]["description"] = "A movement played once, with or without a state: " + gestures + ".";
  p["duration_ms"]["type"] = "integer";
  p["duration_ms"]["minimum"] = 0;
  p["duration_ms"]["description"] = "Show it for this long, then go back to neutral. Optional.";
  p["character"]["type"] = "string";
  p["character"]["description"] = "A character id from list_characters, to change who shows it. Usually left out.";
  in["additionalProperties"] = false;

  t = tools.add<JsonObject>();
  t["name"] = "get_state";
  t["title"] = "See Buddy's face";
  t["description"] = "What the display shows now: character, state, caption, who sent it, and whether it is asleep.";
  t["inputSchema"]["type"] = "object";
  t["annotations"]["readOnlyHint"] = true;

  t = tools.add<JsonObject>();
  t["name"] = "list_characters";
  t["title"] = "List Buddy's characters";
  t["description"] = "The characters the display can show, by id, name and a line about each.";
  t["inputSchema"]["type"] = "object";
  t["annotations"]["readOnlyHint"] = true;

  t = tools.add<JsonObject>();
  t["name"] = "check_for_updates";
  t["title"] = "Check Buddy for updates";
  t["description"] = "Asks GitHub whether a newer firmware release is out for the user's Buddy, and says which version it "
                     "runs, the latest one with its notes, and whether it installs updates by itself at night. Use it when "
                     "the user asks whether Buddy is up to date.";
  t["inputSchema"]["type"] = "object";
  t["annotations"]["readOnlyHint"] = true;
  t["annotations"]["openWorldHint"] = true;

  t = tools.add<JsonObject>();
  t["name"] = "install_update";
  t["title"] = "Install Buddy's update";
  t["description"] = "Installs the latest firmware release on the user's Buddy now. Only when the user asks for it: Buddy "
                     "restarts, about a minute later, and can't be reached meanwhile. Only a newer release signed by its maker "
                     "installs. Call check_for_updates afterwards to confirm the new version.";
  t["inputSchema"]["type"] = "object";
  t["annotations"]["readOnlyHint"] = false;
  t["annotations"]["destructiveHint"] = false;
  t["annotations"]["idempotentHint"] = true;
  t["annotations"]["openWorldHint"] = true;
}

// Says in words what GET /api/update gives.
std::string describe_update(JsonObjectConst u) {
  const std::string running = u["running"] | "?";
  std::string words;
  if (u["available"] == true) {
    words = "Version " + std::string(u["latest"]["version"] | "?") + " is out; Buddy runs " + running + ".";
    if (std::string notes = u["latest"]["notes"] | ""; !notes.empty()) {
      if (std::string(".!?").find(notes.back()) == std::string::npos) notes += '.';
      words += " Notes: " + notes;
    }
    words += u["automatic"] == true ? " It installs by itself tonight, while nobody is using the display."
                                    : " Automatic updates are off; install_update or the app's For developers page installs it.";
  } else if (!u["latest"].isNull()) {
    words = "Buddy is up to date, on version " + running + ".";
    if (const std::string failed = u["failed_version"] | ""; !failed.empty() && failed == std::string(u["latest"]["version"] | ""))
      words += " Version " + failed + " failed on this Buddy before, so it waits for the next release.";
  } else {
    words = "Buddy runs version " + running + ".";
  }
  if (const std::string error = u["error"] | ""; !error.empty()) words += " The last check failed: " + error + ".";
  if (!u["manifest_url"].isNull()) words += " It checks a test address set on its maker page, not the latest release.";
  return words;
}

void text(JsonObject result, const std::string &words) {
  const JsonObject item = result["content"].to<JsonArray>().add<JsonObject>();
  item["type"] = "text";
  item["text"] = words;
}

// A tool's result: what happened in words, and the state as data. An unknown tool is the caller's error.
bool call(JsonObjectConst params, JsonObject result, const Tools &tools) {
  const std::string name = params["name"] | "";
  const JsonObjectConst args = params["arguments"];
  if (name == "express") {
    JsonDocument message, state;
    for (const char *key : {"state", "intensity", "caption", "gesture", "duration_ms", "character"})
      if (!args[key].isNull()) message[key] = args[key];
    message["caller"] = "MCP";
    std::vector<Problem> warnings;
    if (const std::optional<Problem> problem = tools.express(message.as<JsonObjectConst>(), state.to<JsonObject>(), warnings)) {
      const JsonVariantConst value = message[problem->field];
      const std::string what = value.is<const char *>() ? "\"" + std::string(value.as<const char *>()) + "\" " : problem->field + " ";
      text(result, what + problem->message + ". Nothing changed; the express tool's description lists the states.");
      result["isError"] = true;
      return true;
    }
    std::string words = "Showing " + std::string(state["state"] | "neutral");
    if (!state["character"].isNull()) words += " on " + std::string(state["character"].as<const char *>());
    words += ".";
    for (const Problem &w : warnings) words += " Note: " + (w.field.empty() ? "" : w.field + ": ") + w.message + ".";
    if (state["asleep"] == true) words += " The display is asleep; it shows once someone wakes it.";
    text(result, words);
    result["structuredContent"] = state;
    return true;
  }
  if (name == "get_state") {
    JsonDocument state;
    tools.state(state.to<JsonObject>());
    std::string words;
    serializeJson(state, words);
    text(result, words);
    result["structuredContent"] = state;
    return true;
  }
  if (name == "check_for_updates" && tools.check_updates) {
    JsonDocument u;
    const bool done = tools.check_updates(u.to<JsonObject>());
    std::string words = describe_update(u.as<JsonObjectConst>());
    if (!done) words = "The check is taking a while; this is what Buddy knew before it. " + words;
    text(result, words);
    result["structuredContent"] = u;
    return true;
  }
  if (name == "install_update" && tools.install_update) {
    JsonDocument u;
    const std::string why = tools.install_update(u.to<JsonObject>());
    if (!why.empty()) {
      text(result, why + ". Nothing changed.");
      result["isError"] = true;
    } else {
      text(result, "Installing version " + std::string(u["latest"]["version"] | "?") +
                       ". Buddy shows its progress, restarts in about a minute and can't be reached meanwhile. Call "
                       "check_for_updates afterwards to confirm it.");
    }
    result["structuredContent"] = u;
    return true;
  }
  if (name == "list_characters") {
    JsonDocument list;
    tools.characters(list.to<JsonArray>());
    std::string words;
    serializeJson(list, words);
    text(result, words);
    result["structuredContent"]["characters"] = list;
    return true;
  }
  return false;
}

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

}  // namespace

Reply handle(std::string_view request, const Tools &tools) {
  JsonDocument message;
  if (deserializeJson(message, request.data(), request.size()) || !message.is<JsonObject>())
    return error(JsonVariantConst(), -32700, "Send one JSON-RPC message as a JSON object", 400);
  const JsonVariantConst id = message["id"];
  const std::string method = message["method"] | "";
  if (method.empty()) return message["result"].isNull() && message["error"].isNull() ? error(id, -32600, "No method", 400) : Reply{202, ""};
  if (id.isNull()) return Reply{202, ""};  // a notification, such as notifications/initialized

  JsonDocument reply;
  reply["jsonrpc"] = "2.0";
  reply["id"] = id;
  const JsonObject result = reply["result"].to<JsonObject>();
  if (method == "initialize") {
    const std::string asked = message["params"]["protocolVersion"] | "";
    const char *version = kVersions[0];
    for (const char *v : kVersions)
      if (asked == v) version = v;
    result["protocolVersion"] = version;
    result["capabilities"]["tools"]["listChanged"] = false;
    result["serverInfo"]["name"] = "espbuddy";
    result["serverInfo"]["title"] = "ESPBuddy";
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
