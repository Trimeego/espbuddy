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
  // What GET /api/update would say, and why an install would be refused.
  const char *update = R"({"running":"1.0.0","latest":null,"available":false,"automatic":true,"error":"","failed_version":""})";
  bool check_in_time = true;
  std::string refuse, focus;  // why an install, or any face, would be refused
  const char *sky = R"({"enabled":true,"problem":"","moon":{"name":"waxing gibbous","lit":0.78},
    "passes":[{"starts_s":3120,"seconds":290,"highest":64,"from":"WNW","to":"SE","cloudy":false},
              {"starts_s":95000,"seconds":200,"highest":31,"from":"SW","to":"E","cloudy":true}]})";
  std::string games = R"({"enabled":true,"problem":"","teams":[{"league":"hockey/nhl","team":"12","name":"Islanders",
    "next":{"id":"1","vs":"Flames","home":true,"starts_s":-600,"start_known":true}},{"league":"football/nfl","team":"19","name":"Giants",
    "next":{"id":"2","vs":"Seahawks","home":false,"starts_s":15600,"start_known":true}}],
    "games":[{"id":"1","ours":"Islanders","theirs":"Flames","phase":"live","when":"P3 1:48","hidden":false,"score":[2,3],"tension":0.81}]})";
  mcp::Tools tools() {
    mcp::Tools t;
    t.version = "1.2.3";
    t.express = [this](JsonObjectConst message, JsonObject state, std::vector<Problem> &warnings) -> std::optional<Problem> {
      sent.set(message);
      const std::string s = message["state"] | "neutral";
      if (s == "grumpyish") return Problem{"state", "is not a state or alias"};
      if (!focus.empty()) return Problem{"focus", focus};
      if (message["caption"].is<const char *>() && std::string(message["caption"].as<const char *>()).size() > 64)
        warnings.push_back({"caption", "Cut to 64 characters"});
      state["character"] = "buddy_duck";
      state["state"] = s;
      state["asleep"] = asleep;
      return {};
    };
    t.state = [](JsonObject state) { state["character"] = "buddy_duck", state["state"] = "happy"; };
    t.check_updates = [this](JsonObject u) {
      JsonDocument d;
      deserializeJson(d, update);
      for (const JsonPairConst p : d.as<JsonObjectConst>()) u[p.key()] = p.value();
      return check_in_time;
    };
    t.install_update = [this](JsonObject u) {
      JsonDocument d;
      deserializeJson(d, update);
      for (const JsonPairConst p : d.as<JsonObjectConst>()) u[p.key()] = p.value();
      return refuse;
    };
    t.sky = [this](JsonObject out) {
      JsonDocument d;
      deserializeJson(d, sky);
      for (const JsonPairConst p : d.as<JsonObjectConst>()) out[p.key()] = p.value();
    };
    t.games = [this](JsonObject out) {
      JsonDocument d;
      deserializeJson(d, games);
      for (const JsonPairConst p : d.as<JsonObjectConst>()) out[p.key()] = p.value();
    };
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
  CHECK(tools.size() == 8);
  CHECK(tools[0]["name"] == "express" && tools[1]["name"] == "get_state" && tools[2]["name"] == "get_catalog");
  CHECK(tools[3]["name"] == "list_characters");
  CHECK(tools[4]["name"] == "get_sky" && tools[4]["annotations"]["readOnlyHint"] == true);
  CHECK(tools[5]["name"] == "get_games" && tools[5]["annotations"]["readOnlyHint"] == true);
  CHECK(tools[6]["name"] == "check_for_updates" && tools[6]["annotations"]["readOnlyHint"] == true);
  CHECK(tools[7]["name"] == "install_update" && tools[7]["annotations"]["readOnlyHint"] == false);
  CHECK(std::string(tools[7]["description"] | "").find("Only when the user asks") != std::string::npos);
  for (const char *field : {"then", "escalate", "speak", "gaze"}) CHECK(!tools[0]["inputSchema"]["properties"][field].isNull());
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

std::string say(Fake &f, const char *tool) {
  const std::string request = std::string(R"({"jsonrpc":"2.0","id":20,"method":"tools/call","params":{"name":")") + tool + "\"}}";
  const JsonDocument d = parse(mcp::handle(request, f.tools()));
  return (d["result"]["isError"] == true ? "ERROR " : "") + std::string(d["result"]["content"][0]["text"] | "");
}

void updating() {
  Fake f;
  CHECK(say(f, "check_for_updates") == "Buddy runs version 1.0.0.");
  f.update = R"({"running":"1.1.0","latest":{"version":"1.1.0","notes":"Hats"},"available":false,"automatic":true,"error":"","failed_version":""})";
  CHECK(say(f, "check_for_updates") == "Buddy is up to date, on version 1.1.0.");
  f.update = R"({"running":"1.0.0","latest":{"version":"1.1.0","notes":"Hats"},"available":true,"automatic":true,"error":"","failed_version":""})";
  std::string words = say(f, "check_for_updates");
  CHECK(words.starts_with("Version 1.1.0 is out; Buddy runs 1.0.0. Notes: Hats. It installs") && words.find("by itself tonight") != std::string::npos);
  f.update = R"({"running":"1.0.0","latest":{"version":"1.1.0","notes":""},"available":true,"automatic":false,"error":"","failed_version":""})";
  CHECK(say(f, "check_for_updates").find("Automatic updates are off; install_update") != std::string::npos);
  f.update = R"({"running":"1.0.0","latest":{"version":"1.1.0"},"available":false,"automatic":true,"error":"","failed_version":"1.1.0"})";
  CHECK(say(f, "check_for_updates").find("1.1.0 failed on this Buddy before") != std::string::npos);
  f.update = R"({"running":"1.0.0","latest":null,"available":false,"automatic":true,"error":"There is no release yet","failed_version":""})";
  CHECK(say(f, "check_for_updates") == "Buddy runs version 1.0.0. The last check failed: There is no release yet.");
  f.check_in_time = false;
  CHECK(say(f, "check_for_updates").starts_with("The check is taking a while"));

  f.update = R"({"running":"1.0.0","latest":{"version":"1.1.0"},"available":true,"automatic":true,"error":"","failed_version":""})";
  words = say(f, "install_update");
  CHECK(words.starts_with("Installing version 1.1.0.") && words.find("check_for_updates afterwards") != std::string::npos);
  for (const char *why : {"Buddy is up to date", "Buddy is being set up. Try again once setup is finished",
                          "Someone is holding the display (Lab). Try again once they let go"}) {
    f.refuse = why;
    CHECK(say(f, "install_update") == "ERROR " + std::string(why) + ". Nothing changed.");
  }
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

// Being expressive: the catalog, the fields beyond state and intensity, and focus time's refusal.
void expressive() {
  Fake f;
  JsonDocument d = parse(mcp::handle(R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{}})", f.tools()));
  const std::string guide = d["result"]["instructions"] | "";
  for (const char *word : {"Intensity", "get_catalog", "gesture", "then", "escalate", "Focus time"}) CHECK(guide.find(word) != std::string::npos);

  d = parse(mcp::handle(R"({"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"get_catalog"}})", f.tools()));
  const std::string words = d["result"]["content"][0]["text"] | "";
  CHECK(words.find("- happy") != std::string::npos && words.find("Gestures") != std::string::npos && words.find("eyeroll") != std::string::npos);
  CHECK(!d["result"]["structuredContent"]["states"]["angry"]["aliases"].isNull());

  d = parse(mcp::handle(R"({"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"express","arguments":
    {"state":"excited","duration_ms":4000,"then":"happy","escalate":true,"speak":true,"gaze":{"x":0.5,"y":-0.2}}}})", f.tools()));
  CHECK(d["result"]["isError"].isNull());
  CHECK(f.sent["then"] == "happy" && f.sent["escalate"] == true && f.sent["speak"]["mode"] == "babble" && f.sent["gaze"]["x"] == 0.5);
  mcp::handle(R"({"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"express","arguments":{"state":"calm","speak":false}}})", f.tools());
  CHECK(f.sent["speak"] == false);

  f.focus = "Buddy is in focus time for 20 more minutes, then celebrates for 10 seconds. Try again after that";
  d = parse(mcp::handle(R"({"jsonrpc":"2.0","id":5,"method":"tools/call","params":{"name":"express","arguments":{"state":"happy"}}})", f.tools()));
  const std::string refused = d["result"]["content"][0]["text"] | "";
  CHECK(d["result"]["isError"] == true && refused.find("20 more minutes") != std::string::npos && refused.find("Don't send faces") != std::string::npos);
}

void watching_the_sky() {
  Fake f;
  CHECK(say(f, "get_sky") == "Space-station passes Buddy will announce: in 52 min, from WNW, up to 64\u00b0, for 5 min; in 26 h 24 min, "
                             "from SW, up to 31\u00b0, for 4 min, but cloudy. The moon is waxing gibbous, 78% lit.");
  f.sky = R"({"enabled":true,"problem":"","passes":[],"events":[{"kind":"meteors","name":"Perseids","starts_s":300000,"per_hour":110,"moon_lit":0.8}]})";
  CHECK(say(f, "get_sky") == "No space-station passes worth going out for in the next two days. Next sky event: the Perseids meteor "
                             "shower, starting at dusk in 3 days, up to 110 an hour, with a bright moon.");
  f.sky = R"({"enabled":true,"problem":"","passes":[],"events":[{"kind":"sun","seen":"partial","starts_s":4000,"magnitude":0.62}]})";
  CHECK(say(f, "get_sky") == "No space-station passes worth going out for in the next two days. Next sky event: a partial eclipse "
                             "of the sun, in 1 h 7 min, the moon covering 62% of the sun's width; only ever look at it through eclipse glasses.");
  f.sky = R"({"enabled":true,"problem":"","passes":[]})";
  CHECK(say(f, "get_sky") == "No space-station passes worth going out for in the next two days.");
  f.sky = R"({"enabled":false,"problem":"The sky is off"})";
  CHECK(say(f, "get_sky") == "Buddy isn't watching the sky: The sky is off. It stays off until the owner turns on its sky setting.");
}

void following_games() {
  Fake f;
  CHECK(say(f, "get_games") == "The Islanders trail the Flames 3\u20132, P3 1:48. It's close and late: Buddy is nervous. Next: Giants at "
                               "Seahawks in 4 h 20 min.");
  f.games = R"({"enabled":true,"problem":"","teams":[],"games":[{"ours":"Islanders","theirs":"Flames","phase":"live","when":"P2 4:00","hidden":true}]})";
  const std::string hidden = say(f, "get_games");
  CHECK(hidden.find("spoiler-free") != std::string::npos && hidden.find("(P2 4:00)") != std::string::npos);
  f.games = R"({"enabled":true,"problem":"","teams":[],"games":[{"ours":"Islanders","theirs":"Flames","phase":"final","hidden":false,"score":[4,2]}]})";
  CHECK(say(f, "get_games") == "The Islanders beat the Flames 4\u20132.");
  f.games = R"({"enabled":true,"problem":"ESPN answered 503","teams":[{"name":"Arsenal","next":{"vs":"Bournemouth","home":true,"starts_s":400000,"start_known":true}}],"games":[]})";
  CHECK(say(f, "get_games") == "Next: Arsenal vs Bournemouth in 4 days. (ESPN answered 503.)");
  f.games = R"({"enabled":false,"problem":"No team is chosen"})";
  CHECK(say(f, "get_games") == "Buddy follows no teams. The owner picks up to three in its Game day settings.");
}

int main() {
  following_games();
  watching_the_sky();
  expressive();
  connecting();
  listing();
  calling();
  mistakes();
  updating();
  vocabulary();
  std::printf("mcp: %d failures\n", failures);
  return failures ? 1 : 0;
}
