// The MCP server: connecting, listing tools, calling them, and what it does with messages it does not know.
#include <cmath>
#include <cstdio>
#include <string>

#include "mcp.h"
#include "vocabulary.gen.h"

namespace {

int failures = 0;

#define CHECK(condition) \
  if (!(condition)) failures++, std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #condition)

// Tools that remember what they were sent, as the director would answer.
struct Fake {
  JsonDocument sent;
  bool asleep = false;
  mcp::Tools tools() {
    mcp::Tools t;
    t.version = "1.2.3";
    t.express = [this](JsonObjectConst message, JsonObject state, std::vector<Problem> &warnings) -> std::optional<Problem> {
      sent.set(message);
      const std::string s = message["state"] | "neutral";
      if (s == "grumpyish") return Problem{"state", "is not a state or alias"};
      if (message["caption"].is<const char *>() && std::string(message["caption"].as<const char *>()).size() > 64)
        warnings.push_back({"caption", "Cut to 64 characters"});
      state["character"] = "buddy_duck";
      state["state"] = s;
      state["asleep"] = asleep;
      return {};
    };
    t.state = [](JsonObject state) { state["character"] = "buddy_duck", state["state"] = "happy"; };
    t.characters = [](JsonArray list) {
      JsonObject c = list.add<JsonObject>();
      c["id"] = "buddy_duck", c["name"] = "Buddy Duck";
    };
    return t;
  }
};

JsonDocument parse(const mcp::Reply &r) {
  JsonDocument d;
  deserializeJson(d, r.body);
  return d;
}

void connecting() {
  Fake f;
  const mcp::Reply r = mcp::handle(R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18",
    "capabilities":{},"clientInfo":{"name":"claude-code","version":"2.0"}}})", f.tools());
  const JsonDocument d = parse(r);
  CHECK(r.status == 200 && d["id"] == 1 && d["jsonrpc"] == "2.0");
  CHECK(d["result"]["protocolVersion"] == "2025-06-18");  // the client's, which it knows
  CHECK(d["result"]["serverInfo"]["name"] == "espbuddy" && d["result"]["serverInfo"]["version"] == "1.2.3");
  CHECK(!d["result"]["capabilities"]["tools"].isNull());
  CHECK(std::string(d["result"]["instructions"] | "").find("express") != std::string::npos);

  // a version it does not know gets the newest
  const JsonDocument newer = parse(mcp::handle(R"({"jsonrpc":"2.0","id":"a","method":"initialize","params":{"protocolVersion":"2099-01-01"}})", f.tools()));
  CHECK(newer["id"] == "a" && newer["result"]["protocolVersion"] == "2025-11-25");

  // notifications and the client's own responses get an empty 202
  CHECK(mcp::handle(R"({"jsonrpc":"2.0","method":"notifications/initialized"})", f.tools()).status == 202);
  CHECK(mcp::handle(R"({"jsonrpc":"2.0","id":7,"result":{}})", f.tools()).status == 202);
  CHECK(mcp::handle(R"({"jsonrpc":"2.0","method":"notifications/initialized"})", f.tools()).body.empty());

  const JsonDocument ping = parse(mcp::handle(R"({"jsonrpc":"2.0","id":2,"method":"ping"})", f.tools()));
  CHECK(ping["result"].is<JsonObjectConst>() && ping["error"].isNull());
}

void listing() {
  Fake f;
  const JsonDocument d = parse(mcp::handle(R"({"jsonrpc":"2.0","id":3,"method":"tools/list"})", f.tools()));
  const JsonArrayConst tools = d["result"]["tools"];
  CHECK(tools.size() == 3);
  CHECK(tools[0]["name"] == "express" && tools[1]["name"] == "get_state" && tools[2]["name"] == "list_characters");
  for (const JsonObjectConst t : tools) CHECK(t["inputSchema"]["type"] == "object" && !t["description"].isNull());
  // the names come from the face's vocabulary
  const std::string states = tools[0]["inputSchema"]["properties"]["state"]["description"] | "";
  CHECK(states.find("happy") != std::string::npos && states.find("thinking") != std::string::npos && states.find("error") != std::string::npos);
  const JsonArrayConst gestures = tools[0]["inputSchema"]["properties"]["gesture"]["enum"];
  bool wink = false;
  for (const JsonVariantConst g : gestures) wink |= g == "wink";
  CHECK(gestures.size() >= 10 && wink);
}

void calling() {
  Fake f;
  JsonDocument d = parse(mcp::handle(R"({"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"express",
    "arguments":{"state":"happy","intensity":0.9,"caption":"Tests pass","gesture":"bounce","stay_awake":true}}})", f.tools()));
  CHECK(d["result"]["isError"].isNull() && d["result"]["content"][0]["type"] == "text");
  CHECK(std::string(d["result"]["content"][0]["text"] | "") == "Showing happy on buddy_duck.");
  CHECK(d["result"]["structuredContent"]["state"] == "happy");
  // the message is the API's, signed by MCP; fields the tool does not offer stay out
  CHECK(f.sent["state"] == "happy" && std::abs(f.sent["intensity"].as<double>() - 0.9) < 1e-6 && f.sent["caption"] == "Tests pass" && f.sent["gesture"] == "bounce");
  CHECK(f.sent["caller"] == "MCP" && f.sent["stay_awake"].isNull());

  // warnings are passed on in words; a sleeping display says so
  f.asleep = true;
  d = parse(mcp::handle(R"({"jsonrpc":"2.0","id":5,"method":"tools/call","params":{"name":"express","arguments":{"state":"sad",
    "caption":"0123456789012345678901234567890123456789012345678901234567890123456789"}}})", f.tools()));
  const std::string words = d["result"]["content"][0]["text"] | "";
  CHECK(words.find("caption: Cut to 64 characters") != std::string::npos && words.find("asleep") != std::string::npos);

  // a state it does not know is a tool error the agent can read, not a protocol error
  d = parse(mcp::handle(R"({"jsonrpc":"2.0","id":6,"method":"tools/call","params":{"name":"express","arguments":{"state":"grumpyish"}}})", f.tools()));
  CHECK(d["result"]["isError"] == true && d["error"].isNull());
  CHECK(std::string(d["result"]["content"][0]["text"] | "").starts_with("\"grumpyish\" is not a state or alias. Nothing changed"));

  d = parse(mcp::handle(R"({"jsonrpc":"2.0","id":8,"method":"tools/call","params":{"name":"get_state","arguments":{}}})", f.tools()));
  CHECK(d["result"]["structuredContent"]["state"] == "happy");
  d = parse(mcp::handle(R"({"jsonrpc":"2.0","id":9,"method":"tools/call","params":{"name":"list_characters"}})", f.tools()));
  CHECK(d["result"]["structuredContent"]["characters"][0]["id"] == "buddy_duck");
}

void mistakes() {
  Fake f;
  mcp::Reply r = mcp::handle("not json", f.tools());
  CHECK(r.status == 400 && parse(r)["error"]["code"] == -32700);
  r = mcp::handle(R"([{"jsonrpc":"2.0","id":1,"method":"ping"}])", f.tools());   // batches went in 2025-06-18
  CHECK(r.status == 400);
  JsonDocument d = parse(mcp::handle(R"({"jsonrpc":"2.0","id":10,"method":"resources/list"})", f.tools()));
  CHECK(d["error"]["code"] == -32601 && d["id"] == 10);
  d = parse(mcp::handle(R"({"jsonrpc":"2.0","id":11,"method":"tools/call","params":{"name":"launch_rocket"}})", f.tools()));
  CHECK(d["error"]["code"] == -32602);
}

// Every feeling the prompt and the tool name is a state or an alias the face knows.
void vocabulary() {
  JsonDocument catalog;
  deserializeJson(catalog, face::kCatalog);
  const auto known = [&](const std::string &name) {
    for (const JsonPairConst s : catalog["states"].as<JsonObjectConst>())
      if (name == s.key().c_str() || !s.value()["aliases"][name].isUnbound()) return true;
    return false;
  };
  for (const char *name : {"focused", "thinking", "curious", "surprised", "confused", "help", "happy", "excited", "love", "sad",
                           "embarrassed", "error", "bored", "sleepy", "annoyed", "proud", "worried", "success"})
    if (!known(name)) failures++, std::printf("FAIL unknown feeling %s\n", name);
  CHECK(!known("done"));
}

}  // namespace

int main() {
  connecting();
  listing();
  calling();
  mistakes();
  vocabulary();
  std::printf("mcp: %d failures\n", failures);
  return failures ? 1 : 0;
}
