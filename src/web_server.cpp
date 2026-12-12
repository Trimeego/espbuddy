#include "web_server.h"

#include <ArduinoJson.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <new>
#include <string>
#include <string_view>

#include "auth.h"
#include "board.h"
#include "doze.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_http_server.h"
#include "esp_littlefs.h"
#include <sys/stat.h>
#include "esp_system.h"
#include "esp_timer.h"
#include "mbedtls/base64.h"
#include "nvs_flash.h"
#include "frame.h"
#include "live_weather.h"
#include "mcp.h"
#include "names.h"
#include "pages.gen.h"
#include "png.h"
#include "saved.h"
#include "self_update.h"
#include "settings.h"
#include "game.h"
#include "game_watch.h"
#include "sky_show.h"
#include "sky_watch.h"
#include "speaker.h"
#include "stage.h"
#include "touch.h"
#include "updater.h"
#include "wifi.h"

namespace {

constexpr size_t kMaxBody = 8192;

Characters *characters;

// ---- replies ----

esp_err_t send(httpd_req_t *request, const char *status, const JsonDocument &body) {
  std::string text;
  serializeJson(body, text);
  httpd_resp_set_status(request, status);
  httpd_resp_set_type(request, "application/json");
  return httpd_resp_send(request, text.data(), text.size());
}

esp_err_t fail(httpd_req_t *request, const char *status, const char *code, const std::string &message, const std::string &field = "") {
  JsonDocument body;
  body["error"]["code"] = code;
  body["error"]["message"] = message;
  if (!field.empty()) body["error"]["field"] = field;
  return send(request, status, body);
}

esp_err_t not_found(httpd_req_t *request) { return fail(request, "404 Not Found", "not_found", "There is nothing at this address"); }

esp_err_t wrong_method(httpd_req_t *request) {
  return fail(request, "405 Method Not Allowed", "wrong_method", "This address does not accept that method");
}

// ---- requests ----

std::string header(httpd_req_t *request, const char *name) {
  std::string value(httpd_req_get_hdr_value_len(request, name), '\0');
  if (!value.empty()) httpd_req_get_hdr_value_str(request, name, value.data(), value.size() + 1);
  return value;
}

std::string query(httpd_req_t *request, const char *name) {
  char all[128], value[64];
  if (httpd_req_get_url_query_str(request, all, sizeof all) != ESP_OK) return "";
  return httpd_query_key_value(all, name, value, sizeof value) == ESP_OK ? value : "";
}

bool from_hotspot(httpd_req_t *request) { return wifi::from_hotspot(httpd_req_to_sockfd(request)); }

const char *method_name(int method) {
  switch (method) {
    case HTTP_GET: return "GET";
    case HTTP_POST: return "POST";
    case HTTP_PUT: return "PUT";
    case HTTP_PATCH: return "PATCH";
    case HTTP_DELETE: return "DELETE";
    case HTTP_OPTIONS: return "OPTIONS";
    default: return "";
  }
}

// The Origin of a request from another buddy's page, when it may reach this path (lib/network/peers.h), or "".
std::string peer_asking(httpd_req_t *request) {
  const std::string origin = header(request, "Origin"), host = header(request, "Host");
  const std::string_view uri = request->uri, path = uri.substr(0, uri.find('?'));
  if (origin.empty() || strcasecmp(origin.c_str(), ("http://" + host).c_str()) == 0) return "";
  if (!open_to_peers(method_name(request->method), path)) return "";
  // A buddy that has just come on the network may not be known yet: ask again, which wifi::peers() keeps from
  // happening more than every 10 seconds.
  return peer_origin(origin, wifi::peers()) || peer_origin(origin, wifi::peers(true)) ? origin : "";
}

// Other websites must not reach the device through a visitor's browser: by its real address, they would send their own
// Origin; by a name that points here, they would send that name as Host. Another buddy's page may reach a few paths.
bool allowed(httpd_req_t *request, bool peer = false) {
  const std::string host = header(request, "Host"), name = host.substr(0, host.find(':'));
  const std::string local = wifi::hostname() + ".local";
  if (name != wifi::address() && !(from_hotspot(request) && name == wifi::hotspot_address()) && strcasecmp(name.c_str(), local.c_str()) != 0) return false;
  const std::string origin = header(request, "Origin");
  return peer || request->method == HTTP_GET || origin.empty() || strcasecmp(origin.c_str(), ("http://" + host).c_str()) == 0;
}

// Reads a JSON object. Answers the request and returns false if there is none.
bool read_body(httpd_req_t *request, JsonDocument &body) {
  std::string text(request->content_len, '\0');
  for (size_t at = 0; at < text.size();) {
    const int got = httpd_req_recv(request, text.data() + at, text.size() - at);
    if (got <= 0) return false;
    at += got;
  }
  if (!deserializeJson(body, text) && body.is<JsonObject>()) return true;
  fail(request, "400 Bad Request", "bad_json", "The body must be a JSON object");
  return false;
}

// ---- pages ----

esp_err_t send_page(httpd_req_t *request, const Page &page) {
  httpd_resp_set_hdr(request, "ETag", page.tag);
  httpd_resp_set_hdr(request, "Cache-Control", "no-cache");  // keep it, but check for changes
  if (header(request, "If-None-Match") == page.tag) {
    httpd_resp_set_status(request, "304 Not Modified");
    return httpd_resp_send(request, nullptr, 0);
  }
  httpd_resp_set_type(request, page.type);
  if (page.gzipped) httpd_resp_set_hdr(request, "Content-Encoding", "gzip");
  return httpd_resp_send(request, reinterpret_cast<const char *>(page.data), page.size);
}

// ---- the API ----

void add_warnings(JsonDocument &body, const std::vector<Problem> &warnings) {
  const JsonArray list = body["warnings"].to<JsonArray>();
  for (const Problem &w : warnings) {
    const JsonObject item = list.add<JsonObject>();
    item["field"] = w.field;
    item["message"] = w.message;
  }
}

esp_err_t get_info(httpd_req_t *request) {
  JsonDocument body;
  body["name"] = wifi::hostname();
  body["firmware"] = esp_app_get_description()->version;
  body["build"] = updater::build();
  body["on_trial"] = updater::on_trial();
  body["frames"] = stage::frames();
  body["api"] = 1;
  body["uptime_s"] = esp_timer_get_time() / 1000000;
  body["board"]["id"] = board::kBoard.id;
  body["board"]["name"] = board::kBoard.name;
  const board::Features &has = board::kBoard.features;
  body["features"]["touch"] = touch::found();
  body["features"]["sound"] = has.sound;
  body["features"]["microphone"] = has.microphone;
  body["features"]["motion"] = has.motion;
  body["features"]["clock"] = has.clock;
  body["features"]["battery"] = has.battery;
  body["features"]["power_key"] = has.power_key;
  if constexpr (board::kBoard.features.sound) {
    const board::SpeakerReport r = board::speaker_report();
    JsonObject sp = body["speaker"].to<JsonObject>();
    sp["opened"] = r.opened;
    sp["open_failures"] = r.open_failures;
    sp["writes"] = r.writes;
    sp["write_failures"] = r.write_failures;
    sp["last_error"] = r.last_error;
  }
  body["limits"]["request_bytes"] = kMaxBody;
  body["limits"]["saved_characters"] = Characters::kMostSaved;
  body["saved_characters"] = characters->saved();
  body["storage_ok"] = esp_littlefs_mounted("characters");
  body["free_memory"] = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
  body["least_free_memory"] = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);
  body["first_run"] = stage::first_run();
  body["address"] = wifi::address();
  body["mcp"]["path"] = "/mcp";
  body["mcp"]["instructions"] = mcp::kInstructions;
  if (const doze::Report d = doze::last(); d.seconds > 0) {
    body["last_doze"]["seconds"] = static_cast<int>(d.seconds);
    body["last_doze"]["asleep_percent"] = static_cast<int>(100 * d.asleep_seconds / d.seconds);
    body["last_doze"]["light_sleeps"] = d.sleeps;
    body["last_doze"]["nudges"] = d.nudges;
  }
  return send(request, "200 OK", body);
}

esp_err_t get_catalog(httpd_req_t *request) {
  JsonDocument list;
  for (const CharacterEntry &e : characters->all()) write_summary(e, list.add<JsonObject>());
  std::string text;
  serializeJson(list, text);
  text = "{\"characters\":" + text + ",";
  httpd_resp_set_type(request, "application/json");
  httpd_resp_send_chunk(request, text.data(), text.size());
  httpd_resp_send_chunk(request, face::kCatalog + 1, sizeof face::kCatalog - 2);
  return httpd_resp_send_chunk(request, nullptr, 0);
}

esp_err_t get_state(httpd_req_t *request) {
  JsonDocument body;
  stage::with_director([&](Director &d, double now) { d.write_state(body.to<JsonObject>(), now); });
  return send(request, "200 OK", body);
}

// Focus time (Director::focus_blocks): programs may not change the face. Answers 423, and returns true, if they may not now.
bool refused_for_focus(httpd_req_t *request) {
  std::string why;
  std::optional<double> blocks;
  stage::with_director([&](Director &d, double now) {
    why = d.focus_refusal(now);
    blocks = d.focus_blocks(now);
  });
  if (why.empty()) return false;
  JsonDocument body;
  body["error"]["code"] = "focus";
  body["error"]["message"] = why;
  body["error"]["retry_after_s"] = static_cast<int64_t>(std::ceil(blocks.value_or(0)));
  send(request, "423 Locked", body);
  return true;
}

esp_err_t post_express(httpd_req_t *request) {
  JsonDocument message, body;
  if (!read_body(request, message)) return ESP_OK;
  if (refused_for_focus(request)) return ESP_OK;
  std::vector<Problem> warnings;
  std::optional<Problem> problem;
  stage::with_director([&](Director &d, double now) {
    problem = d.express(message.as<JsonObjectConst>(), now, warnings);
    if (!problem) d.write_state(body.to<JsonObject>(), now);
  });
  if (problem) return fail(request, "422 Unprocessable Content", "invalid", problem->message, problem->field);
  add_warnings(body, warnings);
  return send(request, "200 OK", body);
}

// The MCP server for agents (lib/mcp). One JSON-RPC message per POST; no event stream, so GET is refused.
esp_err_t post_mcp(httpd_req_t *request) {
  std::string text(request->content_len, '\0');
  for (size_t at = 0; at < text.size();) {
    const int got = httpd_req_recv(request, text.data() + at, text.size() - at);
    if (got <= 0) return ESP_FAIL;
    at += got;
  }
  mcp::Tools tools;
  tools.version = esp_app_get_description()->version;
  tools.express = [](JsonObjectConst message, JsonObject state, std::vector<Problem> &warnings) {
    std::optional<Problem> problem;
    stage::with_director([&](Director &d, double now) {
      if (const std::string why = d.focus_refusal(now); !why.empty()) {
        problem = Problem{"focus", why};
        return;
      }
      problem = d.express(message, now, warnings);
      if (!problem) d.write_state(state, now);
    });
    return problem;
  };
  tools.state = [](JsonObject state) { stage::with_director([&](Director &d, double now) { d.write_state(state, now); }); };
  tools.characters = [](JsonArray list) {
    for (const CharacterEntry &e : characters->all()) {
      const JsonObject item = list.add<JsonObject>();
      item["id"] = e.id;
      item["name"] = e.name;
      item["blurb"] = e.blurb;
    }
  };
  tools.check_updates = [](JsonObject update) {
    const bool done = self_update::check(8000);
    self_update::write(update);
    return done;
  };
  tools.sky = [](JsonObject sky) { sky_watch::write(sky); };
  tools.games = [](JsonObject games) { game_watch::write(games); };
  tools.install_update = [](JsonObject update) {
    const std::string why = self_update::install();
    self_update::write(update);
    return why;
  };
  const mcp::Reply reply = mcp::handle(text, tools);
  if (reply.status == 202) {
    httpd_resp_set_status(request, "202 Accepted");
    return httpd_resp_send(request, nullptr, 0);
  }
  httpd_resp_set_status(request, reply.status == 400 ? "400 Bad Request" : "200 OK");
  httpd_resp_set_type(request, "application/json");
  return httpd_resp_send(request, reply.body.data(), reply.body.size());
}

esp_err_t get_mcp(httpd_req_t *request) {
  httpd_resp_set_hdr(request, "Allow", "POST");
  return fail(request, "405 Method Not Allowed", "wrong_method", "Send MCP messages with POST; this server has no event stream");
}

// Closes the eyes, as a two-finger swipe down does, or opens them, as a tap does.
esp_err_t sleep_or_wake(httpd_req_t *request) {
  if (request->method == HTTP_POST && refused_for_focus(request)) return ESP_OK;
  JsonDocument body;
  stage::with_director([&](Director &d, double now) {
    d.close_eyes(request->method == HTTP_POST, now);
    d.write_state(body.to<JsonObject>(), now);
  });
  return send(request, "200 OK", body);
}

esp_err_t post_demo(httpd_req_t *request) {
  JsonDocument options, body;
  if (request->content_len > 0 && !read_body(request, options)) return ESP_OK;
  if (refused_for_focus(request)) return ESP_OK;
  std::vector<Problem> warnings;
  stage::with_director([&](Director &d, double now) {
    d.play_demo(options.as<JsonObjectConst>(), now, warnings);
    body["scenes"] = d.demo_scenes();
    body["seconds"] = d.demo_seconds();
  });
  add_warnings(body, warnings);
  return send(request, "200 OK", body);
}

// A made-up space-station pass, starting in 10 seconds, to see what Buddy does (plans/sky-plan.md). Optionally
// {"facing": "NW"}: the way the screen faces, for left and right; and {"what": "meteors"}, "moon" or "sun" for a sky
// event instead of a pass.
esp_err_t post_sky_rehearse(httpd_req_t *request) {
  JsonDocument options, body;
  if (request->content_len > 0 && !read_body(request, options)) return ESP_OK;
  std::optional<double> facing;
  if (!options["facing"].isNull()) {
    static constexpr const char *kPoints[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    const std::string_view asked = options["facing"].is<const char *>() ? options["facing"].as<const char *>() : "";
    for (int i = 0; i < 8; i++)
      if (asked == kPoints[i]) facing = 45.0 * i;
    if (!facing) return fail(request, "400 Bad Request", "invalid", "must be N, NE, E, SE, S, SW, W or NW", "facing");
  }
  const std::string what = options["what"].is<const char *>() ? options["what"].as<const char *>() : "pass";
  if (what != "pass" && !sky_show::rehearse_event(what, 0, facing))
    return fail(request, "400 Bad Request", "invalid", "must be pass, meteors, moon or sun", "what");
  if (refused_for_focus(request)) return ESP_OK;
  stage::with_director([&](Director &d, double now) {
    d.happen(what == "pass" ? sky_show::rehearsal(now, facing) : *sky_show::rehearse_event(what, now, facing), now);
  });
  body["starts_s"] = 10;
  body["seconds"] = 60;
  return send(request, "200 OK", body);
}

// A recorded game replayed at about 60 times its speed, in three minutes, to see what game day does (plans/game-day-plan.md, phase 1):
// Houston's overtime comeback against Baltimore. Optionally {"side": "away"} to be on Baltimore's side and lose.
esp_err_t post_games_rehearse(httpd_req_t *request) {
  JsonDocument options, body;
  if (request->content_len > 0 && !read_body(request, options)) return ESP_OK;
  const std::string side = options["side"].is<const char *>() ? options["side"].as<const char *>() : "home";
  if (side != "home" && side != "away") return fail(request, "400 Bad Request", "invalid", "must be home or away", "side");
  if (refused_for_focus(request)) return ESP_OK;
  const double seconds = game_watch::rehearse(side == "home");
  if (seconds <= 0) return fail(request, "503 Service Unavailable", "busy", "couldn't start the rehearsal", "");
  body["starts_s"] = game_watch::kRehearsalLead;
  body["seconds"] = seconds;
  return send(request, "200 OK", body);
}

// Plays one of Buddy's sounds, on boards with a speaker: {"sound": "chirp"}, and optionally the voice ("pitch",
// "timbre", "speed", "wobble") and "volume" (0 to 100, for this sound only). The sound plays as the reply goes.
esp_err_t post_sound(httpd_req_t *request) {
  if constexpr (!board::kBoard.features.sound) return fail(request, "404 Not Found", "unsupported", "this board has no speaker", "");
  JsonDocument options, body;
  if (!read_body(request, options)) return ESP_OK;
  const std::optional<sound::Name> name = sound::name_from(options["sound"] | "");
  if (!name) return fail(request, "400 Bad Request", "invalid", "must be chirp, boop, sigh, yawn, purr, cheer, groan, gasp, giggle or alarm", "sound");
  sound::Voice voice;
  std::string who;
  stage::with_director([&](Director &d, double) {
    const face::Sound &v = d.character().sound;  // the character showing lends its voice, and its recordings
    voice = {v.pitch, v.timbre, v.speed, v.wobble};
    who = d.character_id();
  });
  // A voice asked for is the synthesized sound; otherwise a character's recording plays if it has one.
  if (options["character"].is<const char *>()) who = options["character"].as<const char *>();
  const bool synthesized = options["pitch"].is<float>() || options["timbre"].is<float>() || options["speed"].is<float>() || options["wobble"].is<float>();
  voice.pitch = options["pitch"] | voice.pitch;
  voice.timbre = options["timbre"] | voice.timbre;
  voice.speed = options["speed"] | voice.speed;
  voice.wobble = options["wobble"] | voice.wobble;
  speaker::play(*name, voice, options["volume"].is<int>() ? std::clamp(options["volume"].as<int>(), 0, 100) : -1, synthesized ? "" : who);
  body["sound"] = sound::name_of(*name);
  return send(request, "200 OK", body);
}

// The owner's own scenes for conversations, in the conversations.json format (web/conversations.json): GET gives the
// file, or no scenes; PUT replaces it, up to 32 KB; DELETE removes it. The app checks each scene; this only keeps it.
constexpr const char *kScenes = "/characters/scenes.json";
constexpr size_t kScenesMax = 32 * 1024;
esp_err_t scenes(httpd_req_t *request) {
  if (request->method == HTTP_GET) {
    FILE *f = fopen(kScenes, "rb");
    httpd_resp_set_type(request, "application/json");
    if (!f) return httpd_resp_sendstr(request, "{\"scenes\":[]}");
    char chunk[1024];
    size_t got;
    esp_err_t result = ESP_OK;
    while (result == ESP_OK && (got = fread(chunk, 1, sizeof chunk, f)) > 0) result = httpd_resp_send_chunk(request, chunk, got);
    fclose(f);
    return result == ESP_OK ? httpd_resp_send_chunk(request, nullptr, 0) : result;
  }
  if (request->method == HTTP_DELETE) {
    std::remove(kScenes);
  } else {
    std::string text(request->content_len, '\0');
    for (size_t at = 0; at < text.size();) {
      const int got = httpd_req_recv(request, text.data() + at, text.size() - at);
      if (got <= 0) return ESP_FAIL;
      at += got;
    }
    JsonDocument doc;
    if (deserializeJson(doc, text) || !doc["scenes"].is<JsonArray>())
      return fail(request, "400 Bad Request", "invalid", "must be a JSON object with a scenes list, as conversations.json is", "scenes");
    const std::string draft = std::string(kScenes) + ".new";
    FILE *f = fopen(draft.c_str(), "wb");
    const bool ok = f && fwrite(text.data(), 1, text.size(), f) == text.size();
    if (f) fclose(f);
    std::remove(kScenes);
    if (!ok || std::rename(draft.c_str(), kScenes) != 0) {
      std::remove(draft.c_str());
      return fail(request, "500 Internal Server Error", "storage", "The scenes could not be stored", "");
    }
  }
  httpd_resp_set_status(request, "204 No Content");
  return httpd_resp_send(request, nullptr, 0);
}

// The other buddies on the network, for a filmed conversation: {"peers": [{"name": "espbuddy", "address": "…"}]}.
// ?fresh=1 looks again rather than answering from the last minute's list, and takes up to 1.5 seconds.
esp_err_t get_peers(httpd_req_t *request) {
  JsonDocument body;
  JsonArray list = body["peers"].to<JsonArray>();
  for (const Peer &p : wifi::peers(query(request, "fresh") == "1")) {
    JsonObject o = list.add<JsonObject>();
    o["name"] = p.name;
    o["address"] = p.address;
  }
  return send(request, "200 OK", body);
}

// Mutes Buddy (POST) or unmutes it (DELETE), on boards with a speaker, as a two-finger tap and a tap on the muted
// speaker do. Replies with the state.
esp_err_t mute(httpd_req_t *request) {
  if constexpr (!board::kBoard.features.sound) return fail(request, "404 Not Found", "unsupported", "this board has no speaker", "");
  JsonDocument body;
  stage::with_director([&](Director &d, double now) {
    d.mute(request->method == HTTP_POST);
    d.write_state(body.to<JsonObject>(), now);
  });
  return send(request, "200 OK", body);
}

// Stops a rehearsal, a game's or the sky's, at once.
esp_err_t stop_rehearsal(httpd_req_t *request) {
  JsonDocument body;
  stage::with_director([&](Director &d, double now) {
    d.stop_rehearsals(now);
    d.write_state(body.to<JsonObject>(), now);
  });
  return send(request, "200 OK", body);
}

esp_err_t get_games(httpd_req_t *request) {
  JsonDocument body;
  game_watch::write(body.to<JsonObject>());
  return send(request, "200 OK", body);
}

// A league's teams for the app to pick from: GET /api/games/teams?league=hockey/nhl.
esp_err_t get_games_teams(httpd_req_t *request) {
  char query[96] = {}, league[64] = {};
  if (httpd_req_get_url_query_str(request, query, sizeof query) != ESP_OK || httpd_query_key_value(query, "league", league, sizeof league) != ESP_OK)
    return fail(request, "400 Bad Request", "invalid", "say which league: ?league=hockey/nhl", "league");
  std::string path = league;
  for (size_t at; (at = path.find("%2F")) != std::string::npos || (at = path.find("%2f")) != std::string::npos;) path.replace(at, 3, "/");
  std::string json, error;
  if (!games::find_league(path)) return fail(request, "400 Bad Request", "invalid", "not a league Buddy follows", "league");
  if (!game_watch::teams(path, json, error)) return fail(request, "502 Bad Gateway", "unavailable", error, "");
  httpd_resp_set_type(request, "application/json");
  return httpd_resp_send(request, json.data(), static_cast<ssize_t>(json.size()));
}

// Spoiler-free mode's Show me: the scores of the games being shown, from now on.
esp_err_t post_games_reveal(httpd_req_t *request) {
  JsonDocument body;
  body["revealed"] = game_watch::reveal();
  return send(request, "200 OK", body);
}

esp_err_t get_sky(httpd_req_t *request) {
  JsonDocument body;
  sky_watch::write(body.to<JsonObject>());
  return send(request, "200 OK", body);
}

esp_err_t stop_demo(httpd_req_t *request) {
  stage::with_director([](Director &d, double) { d.stop_demo(); });
  httpd_resp_set_status(request, "204 No Content");
  return httpd_resp_send(request, nullptr, 0);
}

esp_err_t get_characters(httpd_req_t *request) {
  // One at a time, because 110 whole recipes are too much to hold at once.
  const bool full = query(request, "full") == "1";
  httpd_resp_set_type(request, "application/json");
  std::string text = "{\"characters\":[";
  for (const CharacterEntry &e : characters->all()) {
    JsonDocument item;
    if (full) write_character(e, item.to<JsonObject>());
    else write_summary(e, item.to<JsonObject>());
    if (&e != &characters->all()[0]) text += ',';
    std::string one;
    serializeJson(item, one);
    text += one;
    if (text.size() < 2048) continue;
    if (const esp_err_t err = httpd_resp_send_chunk(request, text.data(), text.size())) return err;
    text.clear();
  }
  text += "]}";
  httpd_resp_send_chunk(request, text.data(), text.size());
  return httpd_resp_send_chunk(request, nullptr, 0);
}

esp_err_t get_picture(httpd_req_t *request, const CharacterEntry &who) {
  const std::string asked = query(request, "state");
  const face::StateWord *word = face::find_state(asked.empty() ? "neutral" : asked);
  if (!word) return fail(request, "422 Unprocessable Content", "invalid", "is not a state or alias", "state");

  // Requests are answered one at a time, so one canvas is enough.
  static face::Canvas *const canvas = new (heap_caps_malloc(sizeof(face::Canvas), MALLOC_CAP_SPIRAM)) face::Canvas;
  static auto *const strip =
      static_cast<uint16_t *>(heap_caps_malloc(face::Canvas::kSize * face::Frame::kRows * 2, MALLOC_CAP_SPIRAM));
  constexpr double kMoment = 1.3;  // when effects such as floating hearts are well spread
  face::draw(*canvas, who.look, face::pose_for(word->state, word->intensity < 0 ? .7f : word->intensity, who.look), kMoment);

  uint32_t hash = canvas->background();
  for (int i = 0; i < canvas->shape_count(); i++) hash = (hash ^ canvas->stamp(i).hash) * 0x9E3779B1u;
  char tag[24];
  std::snprintf(tag, sizeof tag, "\"%.8s%08x\"", esp_app_get_elf_sha256_str(), static_cast<unsigned>(hash));
  httpd_resp_set_hdr(request, "ETag", tag);
  httpd_resp_set_hdr(request, "Cache-Control", "no-cache");  // keep it, but check for changes
  if (header(request, "If-None-Match") == tag) {
    httpd_resp_set_status(request, "304 Not Modified");
    return httpd_resp_send(request, nullptr, 0);
  }

  httpd_resp_set_type(request, "image/png");
  esp_err_t result = ESP_OK;
  face::PngWriter png(face::Canvas::kSize, face::Canvas::kSize, [&](const uint8_t *data, size_t size) {
    if (result == ESP_OK) result = httpd_resp_send_chunk(request, reinterpret_cast<const char *>(data), size);
  });
  for (int y = 0; y < face::Canvas::kSize && result == ESP_OK; y += face::Frame::kRows) {
    canvas->render(strip, y, face::Frame::kRows);
    for (int row = 0; row < face::Frame::kRows; row++) png.row(strip + row * face::Canvas::kSize);
  }
  png.finish();
  return result == ESP_OK ? httpd_resp_send_chunk(request, nullptr, 0) : result;
}

esp_err_t send_character(httpd_req_t *request, const char *status, const CharacterEntry &entry, const std::vector<Problem> *warnings = nullptr) {
  const std::string tag = '"' + entry.etag + '"';
  httpd_resp_set_hdr(request, "ETag", tag.c_str());
  JsonDocument body;
  write_character(entry, body.to<JsonObject>());
  if (warnings) add_warnings(body, *warnings);
  return send(request, status, body);
}

esp_err_t put_character(httpd_req_t *request, const CharacterEntry *old, std::string_view id) {
  if (!Characters::valid_id(id)) return fail(request, "422 Unprocessable Content", "invalid", "must be 1 to 32 lowercase letters, digits or _", "id");
  JsonDocument body;
  if (!read_body(request, body)) return ESP_OK;
  CharacterEntry entry;
  entry.id = id;
  std::vector<Problem> warnings;
  if (const auto problem = read_character(body.as<JsonObjectConst>(), entry, warnings))
    return fail(request, "422 Unprocessable Content", "invalid", problem->message, problem->field);
  if (!old && characters->saved() >= Characters::kMostSaved) return fail(request, "409 Conflict", "full", "The device holds 100 saved characters. Delete one first");
  const char *status = old ? "200 OK" : "201 Created";
  if (!characters->save(std::move(entry))) return fail(request, "500 Internal Server Error", "storage", esp_littlefs_mounted("characters") ? "The character could not be stored" : "The storage for characters is damaged. Only a factory reset erases it");
  const CharacterEntry &saved = *characters->find(id);
  stage::with_director([&](Director &d, double) { d.character_saved(saved); });
  return send_character(request, status, saved, &warnings);
}

esp_err_t delete_character(httpd_req_t *request, std::string_view id) {
  if (!characters->remove(id)) return fail(request, "500 Internal Server Error", "storage", "The character could not be deleted");
  if constexpr (board::kBoard.features.sound)
    for (int i = 0; i < static_cast<int>(sound::Name::count); i++) std::remove(speaker::clip_path(id, static_cast<sound::Name>(i)).c_str());
  Settings settings = load_settings();
  if (settings.default_character == id) {
    settings.default_character = Settings().default_character;
    save_settings(settings);
  }
  httpd_resp_set_status(request, "204 No Content");
  return httpd_resp_send(request, nullptr, 0);
}

// A character's recordings, under /api/characters/<id>/sounds, on boards with a speaker: GET lists which sounds are
// recorded, and which have a recording built into the firmware, PUT /<sound> stores one (16-bit little-endian mono at 16 kHz, no header, at most 2 seconds) and DELETE
// /<sound> removes it. Built-in characters can have recordings too: they aren't part of the recipe.
esp_err_t handle_sounds(httpd_req_t *request, std::string_view id, std::string_view rest) {
  if constexpr (!board::kBoard.features.sound) return fail(request, "404 Not Found", "unsupported", "this board has no speaker", "");
  if (rest.empty() || rest == "/") {
    if (request->method != HTTP_GET) return wrong_method(request);
    JsonDocument body;
    JsonArray recorded = body["sounds"].to<JsonArray>(), built_in = body["built_in"].to<JsonArray>();
    for (int i = 0; i < static_cast<int>(sound::Name::count); i++) {
      const auto name = static_cast<sound::Name>(i);
      if (FILE *f = fopen(speaker::clip_path(id, name).c_str(), "rb")) fclose(f), recorded.add(sound::name_of(name));
      if (speaker::has_built_in(id, name)) built_in.add(sound::name_of(name));
    }
    body["max_bytes"] = speaker::kClipMaxBytes;
    body["rate"] = sound::kRate;
    return send(request, "200 OK", body);
  }
  const std::optional<sound::Name> name = sound::name_from(rest.substr(1));
  if (!name) return fail(request, "404 Not Found", "unknown_sound", "must be chirp, boop, sigh, yawn, purr, cheer, groan, gasp, giggle or alarm", "");
  const std::string path = speaker::clip_path(id, *name);
  if (request->method == HTTP_DELETE) {
    std::remove(path.c_str());
  } else if (request->method == HTTP_PUT) {
    const size_t size = request->content_len;
    if (size == 0 || size % 2 || size > speaker::kClipMaxBytes)
      return fail(request, "400 Bad Request", "invalid", "must be 16-bit mono samples at 16 kHz, at most 2 seconds", "");
    size_t total = 0, used = 0;
    esp_littlefs_info("characters", &total, &used);
    if (used + size + 16 * 1024 > total) return fail(request, "507 Insufficient Storage", "full", "There is no room left for recordings", "");
    mkdir(speaker::kClipFolder, 0775);
    const std::string draft = path + ".new";
    FILE *f = fopen(draft.c_str(), "wb");
    if (!f) return fail(request, "500 Internal Server Error", "storage", "The recording could not be stored", "");
    char chunk[1024];
    bool ok = true;
    for (size_t at = 0; at < size && ok;) {
      const int got = httpd_req_recv(request, chunk, std::min(sizeof chunk, size - at));
      ok = got > 0 && fwrite(chunk, 1, got, f) == static_cast<size_t>(got);
      at += got > 0 ? got : 0;
    }
    ok = fclose(f) == 0 && ok;
    std::remove(path.c_str());
    if (!ok || std::rename(draft.c_str(), path.c_str()) != 0) {
      std::remove(draft.c_str());
      return fail(request, "500 Internal Server Error", "storage", "The recording could not be stored", "");
    }
  } else {
    return wrong_method(request);
  }
  httpd_resp_set_status(request, "204 No Content");
  return httpd_resp_send(request, nullptr, 0);
}

// Everything under /api/characters/.
esp_err_t handle_character(httpd_req_t *request, std::string_view rest) {
  const std::string_view id = rest.substr(0, rest.find('/')), what = rest.substr(id.size());
  const CharacterEntry *entry = characters->find(id);
  const bool reading = request->method == HTTP_GET, putting = request->method == HTTP_PUT;
  if (!entry && !putting) return fail(request, "404 Not Found", "unknown_character", "There is no such character");
  if (reading && what == "/image") return get_picture(request, *entry);
  if (entry && (what == "/sounds" || what.starts_with("/sounds/"))) return handle_sounds(request, id, what.substr(7));
  if (!what.empty()) return not_found(request);
  if (reading) return send_character(request, "200 OK", *entry);
  if (!putting && request->method != HTTP_DELETE) return wrong_method(request);
  if (entry && entry->built_in) return fail(request, "403 Forbidden", "read_only", "Built-in characters cannot be changed");
  const std::string match = header(request, "If-Match");
  if ((entry && header(request, "If-None-Match") == "*") || (!match.empty() && (!entry || match != '"' + entry->etag + '"')))
    return fail(request, "412 Precondition Failed", "changed", "The character is not as you expected");
  return putting ? put_character(request, entry, id) : delete_character(request, id);
}

esp_err_t send_settings(httpd_req_t *request, const Settings &settings) {
  JsonDocument body;
  write_settings(settings, body.to<JsonObject>());
  return send(request, "200 OK", body);
}

esp_err_t get_settings(httpd_req_t *request) { return send_settings(request, load_settings()); }

esp_err_t patch_settings(httpd_req_t *request) {
  JsonDocument body;
  if (!read_body(request, body)) return ESP_OK;
  Settings settings = load_settings();
  auto problem = read_settings(body.as<JsonObjectConst>(), settings);
  if (!problem && !characters->find(settings.default_character)) problem = Problem{"default_character", "is not a character on this device"};
  if (problem) return fail(request, "422 Unprocessable Content", "invalid", problem->message, problem->field);
  if (!save_settings(settings)) return fail(request, "500 Internal Server Error", "storage", "The settings could not be stored");
  apply_settings(settings);
  return send_settings(request, settings);
}

esp_err_t get_weather(httpd_req_t *request) {
  const Settings settings = load_settings();
  JsonDocument body;
  body["enabled"] = settings.weather;
  body["place"] = settings.weather_place;
  live_weather::write(body.as<JsonObject>());
  stage::write_weather(body.as<JsonObject>());
  return send(request, "200 OK", body);
}

// Weather from a caller, to try how characters react: {"condition": "rain", "temperature": 41, "duration_ms": 60000}.
esp_err_t post_weather(httpd_req_t *request) {
  JsonDocument message;
  if (!read_body(request, message)) return ESP_OK;
  if (refused_for_focus(request)) return ESP_OK;
  const Settings settings = load_settings();
  const char *condition = message["condition"] | "";
  std::optional<face::Sky> sky = weather::typical_sky(condition);
  if (!sky) return fail(request, "422 Unprocessable Content", "invalid", "must be storm, snow, rain, fog, wind, sunny, cloudy or night", "condition");
  sky->unit = settings.weather_units == 'c' ? 'C' : 'F';
  sky->temperature = sky->unit == 'C' ? 21 : 70;
  if (!message["temperature"].isNull()) {
    if (!message["temperature"].is<float>()) return fail(request, "422 Unprocessable Content", "invalid", "must be a number", "temperature");
    sky->temperature = message["temperature"].as<float>();
  }
  double ms = 10 * 60 * 1000;
  if (!message["duration_ms"].isNull()) {
    ms = message["duration_ms"] | -1.0;
    if (!message["duration_ms"].is<double>() || ms < 1000 || ms > 24 * 60 * 60 * 1000.0)
      return fail(request, "422 Unprocessable Content", "invalid", "must be from 1000 to 86400000", "duration_ms");
  }
  stage::set_manual_weather(sky, ms / 1000);
  return get_weather(request);
}

// Focus time: POST starts it ({"minutes", "caption"}), or starts it over; DELETE ends it early, without celebrating.
esp_err_t post_focus(httpd_req_t *request) {
  JsonDocument message, body;
  if (request->content_len > 0 && !read_body(request, message)) return ESP_OK;
  const JsonVariantConst minutes = message["minutes"], caption = message["caption"];
  if (!minutes.isNull() && (!minutes.is<double>() || !(minutes.as<double>() >= 1 && minutes.as<double>() <= 180)))
    return fail(request, "422 Unprocessable Content", "invalid", "must be a number of minutes from 1 to 180", "minutes");
  std::string words = caption | "";
  if (!caption.isNull() && (!caption.is<const char *>() || words.size() > 64))
    return fail(request, "422 Unprocessable Content", "invalid", "must be text of at most 64 bytes", "caption");
  stage::with_director([&](Director &d, double now) {
    d.start_focus((minutes | 25.0) * 60, words, now);
    d.write_state(body.to<JsonObject>(), now);
  });
  return send(request, "200 OK", body);
}

esp_err_t delete_focus(httpd_req_t *request) {
  JsonDocument body;
  stage::with_director([&](Director &d, double now) {
    d.end_focus(now);
    d.write_state(body.to<JsonObject>(), now);
  });
  return send(request, "200 OK", body);
}

esp_err_t delete_weather(httpd_req_t *request) {
  stage::set_manual_weather(std::nullopt);
  return get_weather(request);
}

// ---- protected ----

// Answers the request and returns false if the caller may not go on.
bool has_access(httpd_req_t *request) {
  if (from_hotspot(request)) return true;  // the hotspot's password is on the display
  // The password is in Base64, because headers only carry plain letters.
  const std::string given = header(request, "Authorization");
  constexpr std::string_view kBearer = "Bearer ";
  unsigned char password[260];
  size_t size = 0;
  auth::Answer answer = auth::Answer::wrong;
  if (given.starts_with(kBearer) && mbedtls_base64_decode(password, sizeof password, &size, reinterpret_cast<const unsigned char *>(given.data()) + kBearer.size(), given.size() - kBearer.size()) == 0 && size > 0)
    answer = auth::check({reinterpret_cast<const char *>(password), size});
  if (answer == auth::Answer::locked) {
    httpd_resp_set_hdr(request, "Retry-After", "30");
    fail(request, "429 Too Many Requests", "locked", "Too many wrong passwords. Wait 30 seconds");
  } else if (answer == auth::Answer::wrong) {
    fail(request, "401 Unauthorized", "password", "The device password is missing or wrong");
  }
  return answer == auth::Answer::right;
}

esp_err_t get_wifi(httpd_req_t *request) {
  const wifi::Status status = wifi::status();
  JsonDocument body;
  body["network"] = status.network;
  body["joining"] = status.joining;
  body["problem"] = status.problem;
  body["password_set"] = auth::has_password();
  return send(request, "200 OK", body);
}

// POST, because looking interrupts Wi-Fi for a moment and other websites could cause a GET.
esp_err_t find_networks(httpd_req_t *request) {
  std::vector<wifi::Nearby> found;
  if (!wifi::scan(found)) return fail(request, "503 Service Unavailable", "busy", "The device is joining a network. Try again in a moment");
  JsonDocument body;
  const JsonArray list = body["networks"].to<JsonArray>();
  for (const wifi::Nearby &n : found) {
    const JsonObject item = list.add<JsonObject>();
    item["name"] = n.name;
    item["signal"] = n.signal;
    item["open"] = n.open;
  }
  return send(request, "200 OK", body);
}

esp_err_t put_wifi(httpd_req_t *request) {
  JsonDocument body;
  if (!read_body(request, body)) return ESP_OK;
  const Network network = {body["name"] | "", body["password"] | ""};
  if (network.name.empty() || network.name.size() > 32) return fail(request, "422 Unprocessable Content", "invalid", "must be the name of a network", "name");
  if (!network.password.empty() && (network.password.size() < 8 || network.password.size() > 64))
    return fail(request, "422 Unprocessable Content", "invalid", "must be 8 to 64 characters, or empty", "password");
  wifi::join(network);
  JsonDocument reply;
  reply["joining"] = network.name;
  return send(request, "202 Accepted", reply);
}

esp_err_t put_password(httpd_req_t *request) {
  JsonDocument body;
  if (!read_body(request, body)) return ESP_OK;
  const std::string password = body["password"] | "";
  if (password.size() < 8 || password.size() > 256) return fail(request, "422 Unprocessable Content", "invalid", "must be at least 8 characters", "password");
  if (!auth::set_password(password)) return fail(request, "500 Internal Server Error", "storage", "The password could not be stored");
  httpd_resp_set_status(request, "204 No Content");
  return httpd_resp_send(request, nullptr, 0);
}

// The body is the firmware file itself. Other requests wait until it has arrived.
esp_err_t post_update(httpd_req_t *request) {
  const updater::Result result = updater::install(request->content_len, [&](char *data, size_t size) {
    for (int tries = 0; tries < 6; tries++) {  // 5 seconds each
      const int got = httpd_req_recv(request, data, size);
      if (got != HTTPD_SOCK_ERR_TIMEOUT) return got;
    }
    return -1;
  });
  switch (result.problem) {
    case updater::Problem::none: break;
    case updater::Problem::lost: return ESP_FAIL;
    case updater::Problem::busy: return fail(request, "409 Conflict", "busy", result.message);
    case updater::Problem::invalid: return fail(request, "422 Unprocessable Content", "invalid", result.message);
    case updater::Problem::storage: return fail(request, "500 Internal Server Error", "storage", result.message);
  }
  JsonDocument body;
  body["build"] = result.build;
  send(request, "200 OK", body);
  vTaskDelay(pdMS_TO_TICKS(500));  // for the reply to leave
  esp_restart();
}

// Self-update (src/self_update.cpp): what it knows, check now, install the latest release now. Installing the
// official release needs no password: only a newer release signed by the maker installs.
esp_err_t get_update(httpd_req_t *request) {
  JsonDocument body;
  self_update::write(body.to<JsonObject>());
  return send(request, "200 OK", body);
}

esp_err_t check_update(httpd_req_t *request) {
  self_update::check(8000);
  return get_update(request);
}

esp_err_t install_update(httpd_req_t *request) {
  if (const std::string why = self_update::install(); !why.empty()) return fail(request, "409 Conflict", "cannot_install", why);
  httpd_resp_set_status(request, "202 Accepted");
  JsonDocument body;
  self_update::write(body.to<JsonObject>());
  return send(request, "202 Accepted", body);
}

// Forgets everything that setup and use add, but keeps the characters, so the first run plays again. With "ship",
// the device then dozes until a touch, as when it is packed for shipping.
esp_err_t replay_first_run(httpd_req_t *request) {
  JsonDocument options;
  if (request->content_len > 0 && !read_body(request, options)) return ESP_OK;
  const bool ship = options["ship"] | false;
  httpd_resp_set_status(request, "204 No Content");
  httpd_resp_send(request, nullptr, 0);
  vTaskDelay(pdMS_TO_TICKS(500));  // for the reply to leave
  saved::erase_all();
  nvs_flash_init();
  saved::set("storage", "used");  // or the characters would be erased as on a new device
  if (ship) saved::set("ship", "yes");
  esp_restart();
}

// Dozes now, for testing: Wi-Fi goes off until a touch, or until wake_after_s seconds pass.
esp_err_t post_doze(httpd_req_t *request) {
  JsonDocument options;
  if (request->content_len > 0 && !read_body(request, options)) return ESP_OK;
  int seconds = options["wake_after_s"] | 0;
  if (seconds < 0 || seconds > 24 * 3600) return fail(request, "400 Bad Request", "invalid", "Must be from 0 to 86400 seconds", "wake_after_s");
  doze::set_alarm(seconds);
  httpd_resp_set_status(request, "202 Accepted");
  httpd_resp_send(request, nullptr, 0);
  vTaskDelay(pdMS_TO_TICKS(300));  // for the reply to leave
  doze::request();
  return ESP_OK;
}

esp_err_t factory_reset(httpd_req_t *request) {
  httpd_resp_set_status(request, "204 No Content");
  httpd_resp_send(request, nullptr, 0);
  vTaskDelay(pdMS_TO_TICKS(500));  // for the reply to leave
  esp_littlefs_format("characters");
  saved::erase_all();
  esp_restart();
}

// Every request goes through here.
esp_err_t handle(httpd_req_t *request) {
  if (!allowed(request) && request->method == HTTP_GET && from_hotspot(request)) {
    // Phones check for the internet when they join. This makes them open the setup page.
    const std::string page = "http://" + wifi::hotspot_address() + "/setup";
    httpd_resp_set_status(request, "302 Found");
    httpd_resp_set_hdr(request, "Location", page.c_str());
    return httpd_resp_sendstr(request, "Set up ESPBuddy");  // iPhones ignore an empty reply
  }
  // Another buddy's page, for a filmed conversation (plans/conversations-plan.md): the browser may read the reply.
  static std::string peer;  // the server answers one request at a time; the header must outlive this function
  peer = peer_asking(request);
  if (!allowed(request, !peer.empty())) return fail(request, "403 Forbidden", "forbidden", "Use the device's own address");
  if (!peer.empty()) {
    httpd_resp_set_hdr(request, "Access-Control-Allow-Origin", peer.c_str());
    httpd_resp_set_hdr(request, "Vary", "Origin");
    if (request->method == HTTP_OPTIONS) {  // the browser asking first, before a JSON body
      httpd_resp_set_hdr(request, "Access-Control-Allow-Methods", "GET, POST");
      httpd_resp_set_hdr(request, "Access-Control-Allow-Headers", "Content-Type");
      httpd_resp_set_hdr(request, "Access-Control-Max-Age", "600");
      httpd_resp_set_status(request, "204 No Content");
      return httpd_resp_send(request, nullptr, 0);
    }
  }
  const std::string_view uri = request->uri, path = uri.substr(0, uri.find('?'));
  // A recording streams to storage, so it may be bigger than a JSON body; its handler checks its own limit.
  const bool recording = request->method == HTTP_PUT && path.starts_with("/api/characters/") && path.find("/sounds/") != std::string_view::npos;
  const bool scene_file = request->method == HTTP_PUT && path == "/api/scenes";
  if (request->content_len > (path == "/api/update" ? updater::kMaxSize : recording ? speaker::kClipMaxBytes : scene_file ? kScenesMax : kMaxBody)) {
    httpd_resp_set_hdr(request, "Connection", "close");
    fail(request, "413 Content Too Large", "too_large", path == "/api/update" ? "Firmware may be up to 4 MB" : recording ? "A recording may be up to 2 seconds" : scene_file ? "Scenes may be up to 32 KB" : "The body may be up to 8 KB");
    // The server reads the rest so that the caller gets the reply, unless that would take long.
    return request->content_len > 8 * kMaxBody ? ESP_FAIL : ESP_OK;
  }
  if (path == "/setup" && from_hotspot(request)) wifi::opened_setup_page();
  if (path == "/" && !from_hotspot(request)) wifi::opened_app();  // ends the first run's card for the app
  for (const Page &page : kPages)
    if (path == page.path) return request->method == HTTP_GET ? send_page(request, page) : wrong_method(request);
  // Pages that moved into the app (docs/decisions/0004-companion-app.md).
  constexpr std::pair<std::string_view, const char *> kMoved[] = {{"/settings", "/#/settings"}, {"/demo", "/#/play/demo"}};
  for (const auto &[from, to] : kMoved)
    if (path == from && request->method == HTTP_GET) {
      httpd_resp_set_status(request, "302 Found");
      httpd_resp_set_hdr(request, "Location", to);
      return httpd_resp_sendstr(request, "It moved into the app.");
    }
  const struct {
    httpd_method_t method;
    std::string_view path;
    esp_err_t (*run)(httpd_req_t *);
    bool guarded = false;  // needs the device password
  } routes[] = {
      {HTTP_GET, "/api/info", get_info},
      {HTTP_GET, "/api/catalog", get_catalog},
      {HTTP_GET, "/api/state", get_state},
      {HTTP_POST, "/api/express", post_express},
      {HTTP_POST, "/mcp", post_mcp},
      {HTTP_GET, "/mcp", get_mcp},
      {HTTP_POST, "/api/demo", post_demo},
      {HTTP_DELETE, "/api/demo", stop_demo},
      {HTTP_GET, "/api/sky", get_sky},
      {HTTP_POST, "/api/sky/rehearse", post_sky_rehearse},
      {HTTP_POST, "/api/games/rehearse", post_games_rehearse},
      {HTTP_DELETE, "/api/games/rehearse", stop_rehearsal},
      {HTTP_DELETE, "/api/sky/rehearse", stop_rehearsal},
      {HTTP_GET, "/api/games", get_games},
      {HTTP_GET, "/api/games/teams", get_games_teams},
      {HTTP_POST, "/api/games/reveal", post_games_reveal},
      {HTTP_POST, "/api/sleep", sleep_or_wake},
      {HTTP_POST, "/api/sound", post_sound},
      {HTTP_POST, "/api/mute", mute},
      {HTTP_DELETE, "/api/mute", mute},
      {HTTP_DELETE, "/api/sleep", sleep_or_wake},
      {HTTP_GET, "/api/peers", get_peers},
      {HTTP_GET, "/api/scenes", scenes},
      {HTTP_PUT, "/api/scenes", scenes},
      {HTTP_DELETE, "/api/scenes", scenes},
      {HTTP_GET, "/api/characters", get_characters},
      {HTTP_GET, "/api/weather", get_weather},
      {HTTP_POST, "/api/weather", post_weather},
      {HTTP_DELETE, "/api/weather", delete_weather},
      {HTTP_POST, "/api/focus", post_focus},
      {HTTP_DELETE, "/api/focus", delete_focus},
      {HTTP_GET, "/api/settings", get_settings},
      {HTTP_PATCH, "/api/settings", patch_settings},
      {HTTP_GET, "/api/wifi", get_wifi},
      {HTTP_POST, "/api/wifi/networks", find_networks},
      {HTTP_PUT, "/api/wifi", put_wifi, true},
      {HTTP_PUT, "/api/password", put_password, true},
      {HTTP_POST, "/api/update", post_update, true},
      {HTTP_GET, "/api/update", get_update},
      {HTTP_POST, "/api/update/check", check_update},
      {HTTP_POST, "/api/update/install", install_update},
      {HTTP_POST, "/api/factory-reset", factory_reset, true},
      {HTTP_POST, "/api/first-run", replay_first_run, true},
      {HTTP_POST, "/api/doze", post_doze, true},
  };
  bool exists = false;
  for (const auto &r : routes) {
    if (path != r.path) continue;
    if (request->method == r.method) return r.guarded && !has_access(request) ? ESP_OK : r.run(request);
    exists = true;
  }
  if (exists) return wrong_method(request);
  constexpr std::string_view kCharacter = "/api/characters/";
  if (path.starts_with(kCharacter)) return handle_character(request, path.substr(kCharacter.size()));
  return not_found(request);
}

}  // namespace

void start_web_server(Characters &all_characters) {
  characters = &all_characters;
  httpd_handle_t server;
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.core_id = 0;  // core 1 draws
  config.task_priority = 4;
  config.stack_size = 10240;
  config.lru_purge_enable = true;  // a forgotten connection must not lock others out
  // A browser opens six connections at once, and each response in flight holds network buffers in internal memory: on
  // the 4B, whose speaker leaves it less of that, seven at once took it down to a few hundred bytes. More wait their turn.
  config.max_open_sockets = 4;
  config.keep_alive_enable = true;  // notices when a client has gone away
  config.uri_match_fn = httpd_uri_match_wildcard;
  ESP_ERROR_CHECK(httpd_start(&server, &config));
  for (const httpd_method_t method : {HTTP_GET, HTTP_POST, HTTP_PUT, HTTP_PATCH, HTTP_DELETE, HTTP_OPTIONS}) {
    httpd_uri_t all = {};
    all.uri = "/*";
    all.method = method;
    all.handler = handle;
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &all));
  }
}
