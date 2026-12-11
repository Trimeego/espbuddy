#include "characters.h"

#include <dirent.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>

namespace {

constexpr int kSchema = 1;

int length(std::string_view text) {
  return static_cast<int>(std::count_if(text.begin(), text.end(), [](char c) { return (c & 0xC0) != 0x80; }));
}

std::string file_text(const CharacterEntry &entry) {
  JsonDocument doc;
  doc["schema"] = kSchema;
  doc["id"] = entry.id;
  doc["name"] = entry.name;
  doc["blurb"] = entry.blurb;
  if (!entry.team_colors) doc["team_colors"] = false;
  write_recipe(entry.look, doc.as<JsonObject>());
  std::string text;
  serializeJson(doc, text);
  return text;
}

std::string etag(std::string_view text) {
  uint64_t hash = 0xCBF29CE484222325;
  for (const char c : text) hash = (hash ^ static_cast<uint8_t>(c)) * 0x100000001B3;
  char out[17];
  std::snprintf(out, sizeof out, "%016llx", static_cast<unsigned long long>(hash));
  return out;
}

bool read_file(const std::string &path, std::string &text) {
  FILE *file = std::fopen(path.c_str(), "rb");
  if (!file) return false;
  char part[512];
  for (size_t got; (got = std::fread(part, 1, sizeof part, file)) > 0;) text.append(part, got);
  const bool ok = !std::ferror(file);
  std::fclose(file);
  return ok;
}

// A power cut leaves either the old file or the new one, whole.
bool replace_file(const std::string &path, const std::string &text) {
  const std::string draft = path + ".new";
  FILE *file = std::fopen(draft.c_str(), "wb");
  if (!file) return false;
  bool ok = std::fwrite(text.data(), 1, text.size(), file) == text.size() && std::fflush(file) == 0 && fsync(fileno(file)) == 0;
  ok = std::fclose(file) == 0 && ok;
  if (ok && std::rename(draft.c_str(), path.c_str()) == 0) return true;
  std::remove(draft.c_str());
  return false;
}

}  // namespace

Characters::Characters(std::string folder, std::vector<std::string> &skipped) : folder_(std::move(folder)) {
  for (const face::BuiltIn &b : face::kCharacters) {
    all_.push_back({b.id, b.name, b.blurb, b.character, true});
    all_.back().etag = etag(file_text(all_.back()));
  }
  std::vector<std::string> files;
  if (DIR *dir = opendir(folder_.c_str())) {
    while (const dirent *item = readdir(dir)) files.push_back(item->d_name);
    closedir(dir);
  }
  std::sort(files.begin(), files.end());
  for (const std::string &file : files) {
    if (file.ends_with(".new")) std::remove((folder_ + "/" + file).c_str());  // from a save that was cut off
    if (!file.ends_with(".json")) continue;
    CharacterEntry entry;
    entry.id = file.substr(0, file.size() - 5);
    std::string text;
    JsonDocument doc;
    if (!valid_id(entry.id) || find(entry.id) || !read_file(path(entry.id), text) || deserializeJson(doc, text) || !doc["name"].is<const char *>()) {
      skipped.push_back(file);
      continue;
    }
    entry.name = doc["name"].as<const char *>();
    entry.blurb = doc["blurb"] | "";
    entry.team_colors = doc["team_colors"] | true;
    entry.look = face::kDefaults;
    std::vector<Problem> ignored;  // such as a part that only other firmware has
    read_recipe(doc.as<JsonObjectConst>(), entry.look, ignored);
    entry.etag = etag(file_text(entry));
    all_.push_back(std::move(entry));
  }
}

const CharacterEntry *Characters::find(std::string_view id) const {
  const auto found = std::find_if(all_.begin(), all_.end(), [&](const CharacterEntry &e) { return e.id == id; });
  return found == all_.end() ? nullptr : &*found;
}

bool Characters::save(CharacterEntry entry) {
  const std::string text = file_text(entry);
  if (!replace_file(path(entry.id), text)) return false;
  entry.etag = etag(text);
  if (const CharacterEntry *old = find(entry.id)) all_[old - all_.data()] = std::move(entry);
  else {  // in the same order as after a restart
    const auto after = std::find_if(all_.begin(), all_.end(), [&](const CharacterEntry &e) { return !e.built_in && e.id > entry.id; });
    all_.insert(after, std::move(entry));
  }
  return true;
}

bool Characters::remove(std::string_view id) {
  if (std::remove(path(id).c_str()) != 0) return false;
  std::erase_if(all_, [&](const CharacterEntry &e) { return e.id == id; });
  return true;
}

bool Characters::valid_id(std::string_view id) {
  return !id.empty() && id.size() <= 32 &&
         std::all_of(id.begin(), id.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; });
}

std::optional<Problem> read_character(JsonObjectConst in, CharacterEntry &out, std::vector<Problem> &warnings) {
  const auto text = [&](const char *field, int least, int most, std::string &value) -> std::optional<Problem> {
    const JsonVariantConst given = in[field];
    if (given.isNull() && least == 0) return {};
    if (given.is<const char *>()) value = given.as<const char *>();
    const bool plain = std::all_of(value.begin(), value.end(), [](char c) { return static_cast<uint8_t>(c) >= ' '; });
    if (given.is<const char *>() && plain && length(value) >= least && length(value) <= most) return {};
    return Problem{field, "must be text of " + std::to_string(least) + " to " + std::to_string(most) + " characters, on one line"};
  };
  if (!in["schema"].isNull() && in["schema"] != kSchema) return Problem{"schema", "must be 1"};
  if (!in["id"].isNull() && in["id"] != out.id) return Problem{"id", "must match the address"};
  if (auto problem = text("name", 1, 40, out.name)) return problem;
  if (auto problem = text("blurb", 0, 200, out.blurb)) return problem;
  if (!in["team_colors"].isNull() && !in["team_colors"].is<bool>()) return Problem{"team_colors", "must be true or false"};
  out.team_colors = in["team_colors"] | true;
  out.look = face::kDefaults;
  std::vector<Problem> problems;
  read_recipe(in, out.look, problems);
  for (Problem &p : problems) {
    if (!p.unknown) return p;
    warnings.push_back(std::move(p));
  }
  // What the device itself adds to a character is fine to send back.
  constexpr std::string_view kKnown[] = {"schema", "id", "name", "blurb", "team_colors", "parts", "layout", "palette", "personality", "sound", "weather", "built_in", "etag", "warnings"};
  for (const JsonPairConst pair : in)
    if (std::find(std::begin(kKnown), std::end(kKnown), std::string_view(pair.key().c_str())) == std::end(kKnown))
      warnings.push_back({pair.key().c_str(), "is not a known field", true});
  return {};
}

void write_summary(const CharacterEntry &entry, JsonObject out) {
  out["id"] = entry.id;
  out["name"] = entry.name;
  out["blurb"] = entry.blurb;
  out["built_in"] = entry.built_in;
  out["etag"] = entry.etag;
}

void write_character(const CharacterEntry &entry, JsonObject out) {
  out["schema"] = kSchema;
  write_summary(entry, out);
  out["team_colors"] = entry.team_colors;
  write_recipe(entry.look, out);
}
