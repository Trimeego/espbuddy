// Saving characters: strict checks, complete recipes, and files that survive a restart.
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>

#include "director.h"

namespace {

int failures = 0;

#define CHECK(condition) \
  if (!(condition)) failures++, std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #condition)

const std::string kFolder = "build/characters";
std::vector<std::string> skipped;

// Returns the field that was refused, or "".
std::string read(const char *json, CharacterEntry &out, std::vector<Problem> &warnings) {
  JsonDocument doc;
  CHECK(!deserializeJson(doc, json));
  out = {"owl", "", "", {}};
  const auto problem = read_character(doc.as<JsonObjectConst>(), out, warnings);
  return problem ? problem->field : "";
}

void strict() {
  CharacterEntry e;
  std::vector<Problem> warnings;
  const struct {
    const char *json, *field;
  } bad[] = {
      {R"({})", "name"},
      {R"({"name":""})", "name"},
      {R"({"name":"12345678901234567890123456789012345678901"})", "name"},
      {R"({"name":"two\nlines"})", "name"},
      {R"({"name":"Owl","id":"cat"})", "id"},
      {R"({"name":"Owl","schema":2})", "schema"},
      {R"({"name":"Owl","parts":{"eye":"laser"}})", "parts.eye"},
      {R"({"name":"Owl","layout":{"eyeScale":99}})", "layout.eyeScale"},
      {R"({"name":"Owl","layout":{"eyeX":"left"}})", "layout.eyeX"},
      {R"({"name":"Owl","palette":{"eye":"teal"}})", "palette.eye"},
      {R"({"name":"Owl","personality":7})", "personality"},
      {R"({"name":"Owl","sound":{"pitch":3}})", "sound.pitch"},
      {R"({"name":"Owl","sound":"loud"})", "sound"},
      {R"({"name":"Owl","parts":{"sun":"moon"}})", "parts.sun"},
      {R"({"name":"Owl","layout":{"skySpan":500}})", "layout.skySpan"},
      {R"({"name":"Owl","palette":{"cloud":"grey"}})", "palette.cloud"},
      {R"({"name":"Owl","weather":7})", "weather"},
      {R"({"name":"Owl","weather":{"rain":"sad"}})", "weather.rain"},
      {R"({"name":"Owl","weather":{"rain":{"state":"soggy"}}})", "weather.rain.state"},
      {R"({"name":"Owl","weather":{"rain":{"state":"sad","intensity":2}}})", "weather.rain.intensity"},
      {R"({"name":"Owl","weather":{"hot":{"fx":"smoke"}}})", "weather.hot.fx"},
      {R"({"name":"Owl","weather":{"cold":{"motion":"shiver"}}})", "weather.cold.motion"},
      {R"({"name":"Owl","weather":{"storm":{"gesture":"jump"}}})", "weather.storm.gesture"},
      {R"({"name":"Owl","weather":{"snow":{"gaze":{"x":0,"y":-3}}}})", "weather.snow.gaze.y"},
      {R"({"name":"Owl","weather":{"snow":{"gaze":"up"}}})", "weather.snow.gaze"},
  };
  for (const auto &b : bad) {
    const std::string field = read(b.json, e, warnings);
    if (field != b.field) failures++, std::printf("FAIL %s: refused \"%s\"\n", b.json, field.c_str());
  }
  warnings.clear();
  CHECK(read(R"({"name":"Owl","color":"red","layout":{"eyeX":5,"tail":1}})", e, warnings) == "" && warnings.size() == 2);
  CHECK(e.look.layout.eye_x == 5 && e.look.layout.spacing == face::kDefaults.layout.spacing);
  // A voice: what it leaves out is the default; every built-in character has its own.
  CHECK(read(R"({"name":"Owl","sound":{"pitch":1.4}})", e, warnings) == "");
  CHECK(e.look.sound.pitch == 1.4f && e.look.sound.timbre == face::kDefaults.sound.timbre);
  int voiced = 0;
  for (const face::BuiltIn &b : face::kCharacters) {
    const std::string_view id = b.id;
    if (id == "kawaii_pet") { voiced++; CHECK(b.character.sound.pitch > 1.5f); }
    if (id == "wizard") { voiced++; CHECK(b.character.sound.pitch < .8f); }
  }
  CHECK(voiced == 2);
}

void weather_reactions() {
  using face::Condition;
  CharacterEntry e;
  std::vector<Problem> warnings;
  const auto reaction = [&](Condition c) -> const face::Reaction & { return e.look.weather.reactions[static_cast<int>(c)]; };

  // Defaults come from the vocabulary; a character's own reaction replaces the whole condition.
  CHECK(read(R"({"name":"Owl","weather":{"rain":{"motion":"tremble"},"sunny":null,"hail":{}}})", e, warnings) == "");
  CHECK(warnings.size() == 1 && warnings[0].field == "weather.hail" && warnings[0].unknown);
  CHECK(reaction(Condition::rain).state == -1 && !reaction(Condition::rain).gazes && reaction(Condition::rain).motion == static_cast<int8_t>(face::Motion::tremble));
  CHECK(reaction(Condition::sunny).state == -1 && reaction(Condition::sunny).fx == face::Fx::none);
  CHECK(reaction(Condition::hot).state == static_cast<int8_t>(face::State::sleepy) && reaction(Condition::hot).fx == face::Fx::sweat);

  // An alias brings its own intensity; a state alone gets the usual 0.7.
  warnings.clear();
  CHECK(read(R"({"name":"Owl","weather":{"fog":{"state":"annoyed"},"wind":{"state":"focused"},"night":{"state":"sleepy","intensity":0.5}}})", e, warnings) == "");
  CHECK(reaction(Condition::fog).state == static_cast<int8_t>(face::State::angry) && std::abs(reaction(Condition::fog).intensity - .35f) < 1e-4f);
  CHECK(std::abs(reaction(Condition::wind).intensity - .7f) < 1e-4f && std::abs(reaction(Condition::night).intensity - .5f) < 1e-4f);

  // Written out and read back, every reaction is the same.
  CHECK(read(R"({"name":"Owl","weather":{"storm":{"state":"scared","intensity":0.4,"fx":"exclaim","motion":"spin","gesture":"startle","gaze":{"x":0.5,"y":-1}}}})", e, warnings) == "");
  JsonDocument doc;
  write_recipe(e.look, doc.to<JsonObject>());
  doc["name"] = "Owl";
  CharacterEntry again;
  CHECK(read_character(doc.as<JsonObjectConst>(), again, warnings) == std::nullopt);
  for (int i = 0; i < face::kConditions; i++) {
    const face::Reaction &a = e.look.weather.reactions[i], &b = again.look.weather.reactions[i];
    CHECK(a.state == b.state && std::abs(a.intensity - b.intensity) < 1e-4f && a.fx == b.fx && a.motion == b.motion && a.gesture == b.gesture &&
          a.gazes == b.gazes && a.gaze_x == b.gaze_x && a.gaze_y == b.gaze_y);
  }
  CHECK(doc["weather"]["cloudy"].as<JsonObjectConst>().size() == 0 && doc["weather"]["storm"]["gaze"]["y"] == -1);

  // Only the weather built-ins have weather parts, so the others look as they always have.
  int weathermen = 0;
  for (const face::BuiltIn &b : face::kCharacters) {
    const bool named = std::string_view(b.id).ends_with("_weather");
    CHECK(weather::has_weather(b.character.parts) == named);
    weathermen += named;
  }
  CHECK(weathermen == 2);
}

void files() {
  std::filesystem::remove_all(kFolder);
  std::filesystem::create_directories(kFolder);
  CharacterEntry e;
  std::vector<Problem> warnings;
  std::string etag;
  {
    Characters all(kFolder, skipped);
    CHECK(all.saved() == 0 && all.find("cyclops"));
    read(R"({"name":"Night Öwl","blurb":"Slow","layout":{"eyeX":5}})", e, warnings);
    CHECK(all.save(e) && all.saved() == 1);
    const std::string first = all.find("owl")->etag;
    e.look.layout.eye_x = 6;
    CHECK(all.save(e) && all.saved() == 1 && all.find("owl")->etag != first);
    etag = all.find("owl")->etag;
  }
  std::ofstream(kFolder + "/broken.json") << "{\"name\":";
  std::ofstream(kFolder + "/cat.json.new") << "{";
  Characters all(kFolder, skipped);
  CHECK(all.saved() == 1 && all.find("owl")->name == "Night Öwl" && all.find("owl")->look.layout.eye_x == 6 && all.find("owl")->etag == etag);
  CHECK(skipped == std::vector<std::string>{"broken.json"} && !std::filesystem::exists(kFolder + "/cat.json.new"));

  // On the display: saving shows the new version, and deleting leaves it showing.
  Director d(1, all, "owl");
  CHECK(d.character().layout.eye_x == 6);
  e.look.layout.eye_x = 7;
  CHECK(all.save(e));
  d.character_saved(*all.find("owl"));
  CHECK(d.character().layout.eye_x == 7);
  CHECK(all.remove("owl") && !all.find("owl") && !all.remove("owl"));
  JsonDocument message;
  message["state"] = "happy";
  d.express(message.as<JsonObjectConst>(), 1, warnings);
  CHECK(d.character().layout.eye_x == 7);
  CHECK(Characters("build/nowhere", skipped).save(e) == false);

  // The list has the same order after a restart.
  std::string order, later;
  for (const char *id : {"owl", "owl_2", "ant"}) {
    e.id = id;
    CHECK(all.save(e));
  }
  for (const CharacterEntry &c : all.all()) order += c.id + " ";
  const Characters restarted(kFolder, skipped);
  for (const CharacterEntry &c : restarted.all()) later += c.id + " ";
  CHECK(order == later && order.ends_with(" ant owl owl_2 "));

  // A character can keep its own colors on game day; that is kept in its file only when it does.
  CharacterEntry fan;
  warnings.clear();
  CHECK(read(R"({"name":"Fan","team_colors":false})", fan, warnings).empty() && !fan.team_colors && warnings.empty());
  CHECK(read(R"({"name":"Fan","team_colors":"no"})", fan, warnings) == "team_colors");
  CHECK(read(R"({"name":"Fan"})", fan, warnings).empty() && fan.team_colors);
  fan.id = "fan";
  fan.team_colors = false;
  CHECK(all.save(fan) && !Characters(kFolder, skipped).find("fan")->team_colors);
  JsonDocument out;
  write_character(*all.find("fan"), out.to<JsonObject>());
  CHECK(out["team_colors"] == false);
  std::ifstream file(kFolder + "/ant.json");
  CHECK(std::string(std::istreambuf_iterator<char>(file), {}).find("team_colors") == std::string::npos);
}

}  // namespace

int main() {
  strict();
  weather_reactions();
  files();
  std::printf("characters: %d failures\n", failures);
  return failures > 0;
}
