// The built-in characters, and those people saved, kept one per file. Uses ordinary files, so tests run on a Mac.
// Not thread-safe: after startup, only the web server's task uses it.
#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "recipe.h"

struct CharacterEntry {
  std::string id, name, blurb;
  face::Character look;
  bool built_in = false;
  std::string etag = "";  // changes whenever the character does
  bool team_colors = true;  // takes a followed team's colors on game day; "team_colors" in its file, kept only when false
};

class Characters {
 public:
  static constexpr size_t kMostSaved = 100;

  // Loads `folder`. Files that cannot be read are left alone and listed in `skipped`.
  Characters(std::string folder, std::vector<std::string> &skipped);

  const std::vector<CharacterEntry> &all() const { return all_; }  // built-in ones first
  size_t saved() const { return all_.size() - std::size(face::kCharacters); }
  const CharacterEntry *find(std::string_view id) const;

  // Both return false, with nothing changed, if the file could not be written or deleted.
  bool save(CharacterEntry entry);
  bool remove(std::string_view id);

  static bool valid_id(std::string_view id);

 private:
  std::string path(std::string_view id) const { return folder_ + "/" + std::string(id) + ".json"; }

  std::string folder_;
  std::vector<CharacterEntry> all_;
};

// Reads a character that someone wants to save. Strict: the first thing wrong is returned, naming the field. Missing
// fields get defaults, and fields that do not exist are added to `warnings`.
std::optional<Problem> read_character(JsonObjectConst in, CharacterEntry &out, std::vector<Problem> &warnings);

void write_summary(const CharacterEntry &entry, JsonObject out);
void write_character(const CharacterEntry &entry, JsonObject out);
