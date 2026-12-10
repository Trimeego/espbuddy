#include "mcp.h"

#include <cmath>

#include <cstdio>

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
    "Be expressive, not just correct:\n"
    "- Intensity (0 to 1) is how strongly you feel it: about 0.3 is a hint, 0.7 the usual, 0.9 or more unmistakable. "
    "A small fix is happy at 0.5; a hard bug finally gone is excited at 1.\n"
    "- Many aliases carry their own intensity and shade, such as annoyed (angry at 0.35), worried or furious. "
    "get_catalog lists every state, its aliases and the gestures.\n"
    "- A gesture punctuates a moment, with or without a new state: nod to agree, shake for no, startle at a surprise, "
    "eyeroll at a flaky test, sigh when a long job ends, glitch when something breaks.\n"
    "- then names the state to settle into when duration_ms passes, such as excited for 4 seconds, then happy. "
    "escalate: true lets the feeling grow if it lasts, as frustration does. speak: true moves the mouth as if talking "
    "while you explain something. gaze looks somewhere: x and y from -1 to 1.\n"
    "Captions are up to 64 characters, on two lines if they need it; leave them out unless they add something. A face shows until the "
    "next one; give duration_ms for one that should pass by itself.\n"
    "Focus time: the user can start it on the display or in the app. Then express is refused with how long it "
    "lasts. Don't retry or send other faces until it ends; get_state's focus.blocks_s says when.\n"
    "When the space station passes overhead, or on a meteor shower's night or during an eclipse, Buddy shows it over your faces; get_sky lists them.\n"
    "During a game of a team the user follows, Buddy shows it over your faces; get_games gives the score and how tense it is.\n"
    "Do not mention the display to the user unless they ask about it.";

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
  p["duration_ms"]["description"] = "Show it for this long, then go back to neutral, or to `then`. Optional.";
  p["then"]["type"] = "string";
  p["then"]["description"] = "The state to settle into when duration_ms passes, instead of neutral. Optional.";
  p["escalate"]["type"] = "boolean";
  p["escalate"]["description"] = "Let the feeling grow stronger if it lasts: after 10 and 45 seconds. Optional.";
  p["speak"]["type"] = "boolean";
  p["speak"]["description"] = "Move the mouth as if talking, until the next face. Optional.";
  p["gaze"]["type"] = "object";
  p["gaze"]["properties"]["x"]["type"] = "number";
  p["gaze"]["properties"]["y"]["type"] = "number";
  p["gaze"]["description"] = "Where to look, x and y from -1 to 1 (right and down are positive). Optional; it looks around by itself.";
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
  t["name"] = "get_catalog";
  t["title"] = "List Buddy's feelings and gestures";
  t["description"] = "Every state the face can show, by group, with its aliases and their own intensities, and every "
                     "gesture with how long it takes. Use it to pick the most fitting feeling, not only the obvious one.";
  t["inputSchema"]["type"] = "object";
  t["annotations"]["readOnlyHint"] = true;

  t = tools.add<JsonObject>();
  t["name"] = "list_characters";
  t["title"] = "List Buddy's characters";
  t["description"] = "The characters the display can show, by id, name and a line about each.";
  t["inputSchema"]["type"] = "object";
  t["annotations"]["readOnlyHint"] = true;

  t = tools.add<JsonObject>();
  t["name"] = "get_sky";
  t["title"] = "See what's in the sky over Buddy";
  t["description"] = "The space-station passes Buddy will announce over the next two days (when, where from, how high, and "
                     "whether it's cloudy), the moon's phase, and meteor showers and eclipses seen from there in the "
                     "next six weeks. Use it when the user asks about the space station or the "
                     "sky, or to tell them a pass is coming.";
  t["inputSchema"]["type"] = "object";
  t["annotations"]["readOnlyHint"] = true;

  t = tools.add<JsonObject>();
  t["name"] = "get_games";
  t["title"] = "See the user's teams' games";
  t["description"] = "The teams the user follows on Buddy (up to three), when each plays next and against whom, and any game "
                     "on now: its score, the time in the game, and how tense it is. Scores come from ESPN's unofficial "
                     "scoreboard. A game the user is watching spoiler-free has its score hidden: don't guess it. Use it when the "
                     "user asks about their team, or to hold your own faces back during a close finish.";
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
// The games in words, for agents: what's on, then each team's next game, and why there are none if there is a reason.
std::string describe_games(JsonObjectConst games) {
  const auto span = [](int64_t s) {
    const int64_t m = (s + 59) / 60;
    if (m >= 48 * 60) return std::to_string(m / (24 * 60)) + " days";
    return m < 60 ? std::to_string(m) + " min" : std::to_string(m / 60) + " h " + std::to_string(m % 60) + " min";
  };
  const std::string problem = games["problem"] | "";
  if (!(games["enabled"] | false)) return "Buddy follows no teams. The owner picks up to three in its Game day settings.";
  std::string out;
  for (JsonObjectConst g : games["games"].as<JsonArrayConst>()) {
    const std::string ours = g["ours"] | "?", theirs = g["theirs"] | "?", phase = g["phase"] | "", when = g["when"] | "";
    if (!out.empty()) out += " ";
    if (g["hidden"] | false) {
      out += "The " + ours + " are playing the " + theirs + (phase == "final" ? ": it's over" : when.empty() ? "" : " (" + when + ")") +
             ". The user is watching spoiler-free, so the score is hidden until they ask Buddy to show it; don't look it up for them.";
      continue;
    }
    const int us = g["score"][0] | 0, them = g["score"][1] | 0;
    const std::string score = std::to_string(std::max(us, them)) + "\u2013" + std::to_string(std::min(us, them));
    if (phase == "final") {
      out += us > them ? "The " + ours + " beat the " + theirs + " " + score + "."
             : us < them ? "The " + ours + " lost to the " + theirs + " " + score + "."
                         : "The " + ours + " and the " + theirs + " drew " + score + ".";
      continue;
    }
    if (phase == "pre") {
      out += "The " + ours + " play the " + theirs + " soon.";
      continue;
    }
    out += us > them ? "The " + ours + " lead the " + theirs + " " + score
           : us < them ? "The " + ours + " trail the " + theirs + " " + score
                       : "The " + ours + " and the " + theirs + " are level at " + score;
    out += phase == "halftime" ? ", at halftime" : phase == "delay" ? ", in a delay" : when.empty() ? "" : ", " + when;
    const double tension = g["tension"] | 0.0;
    out += tension >= .6 ? ". It's close and late: Buddy is nervous." : tension >= .3 ? ". It's close." : ".";
  }
  std::string next;
  for (JsonObjectConst t : games["teams"].as<JsonArrayConst>()) {
    if (!t["next"].is<JsonObjectConst>()) continue;
    const int64_t starts = t["next"]["starts_s"] | 0;
    if (starts <= 0) continue;  // on now, said above
    next += next.empty() ? "Next: " : "; ";
    next += std::string(t["name"] | "?") + (t["next"]["home"] | false ? " vs " : " at ") + std::string(t["next"]["vs"] | "?") +
            ((t["next"]["start_known"] | true) ? " in " + span(starts) : ", time to be decided");
  }
  if (!next.empty()) out += (out.empty() ? "" : " ") + next + ".";
  if (out.empty()) out = "No games coming up for the teams Buddy follows.";
  if (!problem.empty()) out += " (" + problem + ".)";
  return out;
}

// The sky in words, for agents: the next passes, the moon, and why there are none if there is a reason.
std::string describe_sky(JsonObjectConst sky) {
  const auto span = [](int64_t s) {
    const int64_t m = (s + 59) / 60;
    return m < 60 ? std::to_string(m) + " min" : std::to_string(m / 60) + " h " + std::to_string(m % 60) + " min";
  };
  std::string out;
  const std::string problem = sky["problem"] | "";
  if (!(sky["enabled"] | false)) return "Buddy isn't watching the sky: " + problem + ". It stays off until the owner turns on its sky setting.";
  JsonArrayConst passes = sky["passes"];
  if (passes.size() > 0) {
    out = "Space-station passes Buddy will announce: ";
    int n = 0;
    for (JsonObjectConst p : passes) {
      if (n++ == 3) break;
      if (n > 1) out += "; ";
      out += "in " + span(p["starts_s"] | 0) + ", from " + std::string(p["from"] | "?") + ", up to " +
             std::to_string(p["highest"] | 0) + "\u00b0, for " + span(p["seconds"] | 0) + (p["cloudy"] | false ? ", but cloudy" : "");
    }
    out += ".";
  } else if (problem.empty()) {
    out = "No space-station passes worth going out for in the next two days.";
  } else {
    out = "No passes known: " + problem + ".";
  }
  if (sky["moon"].is<JsonObjectConst>())
    out += " The moon is " + std::string(sky["moon"]["name"] | "?") + ", " + std::to_string(static_cast<int>(std::lround((sky["moon"]["lit"] | 0.0) * 100))) + "% lit.";
  // The next meteor shower or eclipse seen from here.
  for (JsonObjectConst e : sky["events"].as<JsonArrayConst>()) {
    const std::string kind = e["kind"] | "", seen = e["seen"] | "partial";
    const int64_t starts = e["starts_s"] | 0;
    const int64_t days = starts / 86400;
    const std::string when = starts <= 0 ? "now" : days >= 2 ? "in " + std::to_string(days) + " days" : "in " + span(starts);
    if (kind == "meteors") {
      out += " Next sky event: the " + std::string(e["name"] | "?") + " meteor shower, " + (starts <= 0 ? "tonight" : "starting at dusk " + when) +
             ", up to " + std::to_string(e["per_hour"] | 0) + " an hour" + ((e["moon_lit"] | 0.0) > .5 ? ", with a bright moon" : "") + ".";
    } else {
      out += " Next sky event: " + std::string(seen == "annular" ? "an " : "a ") + seen + " eclipse of the " + kind + ", " + when;
      out += kind == "sun" ? ", the moon covering " + std::to_string(static_cast<int>(std::lround(std::min(1.0, e["magnitude"] | 0.0) * 100))) +
                                 "% of the sun's width; only ever look at it through eclipse glasses."
                           : ".";
    }
    break;
  }
  return out;
}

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
    for (const char *key : {"state", "intensity", "caption", "gesture", "duration_ms", "character", "then", "escalate", "gaze"})
      if (!args[key].isNull()) message[key] = args[key];
    if (args["speak"] == true) message["speak"]["mode"] = "babble";
    else if (args["speak"] == false) message["speak"] = false;
    message["caller"] = "MCP";
    std::vector<Problem> warnings;
    if (const std::optional<Problem> problem = tools.express(message.as<JsonObjectConst>(), state.to<JsonObject>(), warnings)) {
      if (problem->field == "focus") {  // the user asked not to be disturbed
        text(result, problem->message + ". Nothing changed. Don't send faces or retry until then; get_state's focus.blocks_s says how long.");
        result["isError"] = true;
        return true;
      }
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
  if (name == "get_sky" && tools.sky) {
    JsonDocument sky;
    tools.sky(sky.to<JsonObject>());
    text(result, describe_sky(sky.as<JsonObjectConst>()));
    result["structuredContent"] = sky;
    return true;
  }
  if (name == "get_games" && tools.games) {
    JsonDocument games;
    tools.games(games.to<JsonObject>());
    text(result, describe_games(games.as<JsonObjectConst>()));
    result["structuredContent"] = games;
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
  if (name == "get_catalog") {
    JsonDocument filter, catalog;
    filter["states"]["*"]["group"] = true;
    filter["states"]["*"]["aliases"] = true;
    filter["gestures"] = true;
    deserializeJson(catalog, face::kCatalog, DeserializationOption::Filter(filter));
    std::string words = "States, by group. An alias with a number shows its state at that intensity.\n", group;
    for (const JsonPairConst st : catalog["states"].as<JsonObjectConst>()) {
      const std::string g = st.value()["group"] | "";
      if (g != group) words += (group.empty() ? "" : "\n") + g + ":\n", group = g;
      words += "- " + std::string(st.key().c_str());
      std::string aliases;
      for (const JsonPairConst a : st.value()["aliases"].as<JsonObjectConst>()) {
        aliases += (aliases.empty() ? "" : ", ") + std::string(a.key().c_str());
        if (a.value().is<float>()) {
          char n[8];
          std::snprintf(n, sizeof n, " %.1f", a.value().as<float>());
          aliases += n;
        }
      }
      words += aliases.empty() ? "\n" : " (" + aliases + ")\n";
    }
    words += "\nGestures, each played once (milliseconds): ";
    bool first = true;
    for (const JsonPairConst gs : catalog["gestures"].as<JsonObjectConst>()) {
      words += (first ? "" : ", ") + std::string(gs.key().c_str()) + " " + std::to_string(gs.value().as<int>());
      first = false;
    }
    text(result, words + ".");
    result["structuredContent"] = catalog;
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
