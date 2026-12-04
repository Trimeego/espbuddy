// Saving characters: strict checks, complete recipes, and files that survive a restart.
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
  };
  for (const auto &b : bad) {
    const std::string field = read(b.json, e, warnings);
    if (field != b.field) failures++, std::printf("FAIL %s: refused \"%s\"\n", b.json, field.c_str());
  }
  warnings.clear();
  CHECK(read(R"({"name":"Owl","color":"red","layout":{"eyeX":5,"tail":1}})", e, warnings) == "" && warnings.size() == 2);
  CHECK(e.look.layout.eye_x == 5 && e.look.layout.spacing == face::kDefaults.layout.spacing);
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
}

}  // namespace

int main() {
  strict();
  files();
  std::printf("characters: %d failures\n", failures);
  return failures > 0;
}
