#include "names.h"

#include <algorithm>

namespace face {

const StateWord *find_state(std::string_view word) {
  const auto same = [](char asked, char known) {
    if (asked >= 'A' && asked <= 'Z') asked += 'a' - 'A';
    if (asked == ' ' || asked == '-') asked = '_';
    return asked == known;
  };
  for (const StateWord &w : kStateWords) {
    const std::string_view name = w.name;
    if (std::equal(word.begin(), word.end(), name.begin(), name.end(), same)) return &w;
  }
  return nullptr;
}

bool set_part(Parts &p, std::string_view part, std::string_view value) {
  if (part == "eye") return pick(kEyeNames, value, p.eye);
  if (part == "pupil") return pick(kPupilNames, value, p.pupil);
  if (part == "brow") return pick(kBrowNames, value, p.brow);
  if (part == "mouth") return pick(kMouthNames, value, p.mouth);
  if (part == "cheeks") return pick(kCheeksNames, value, p.cheeks);
  if (part == "plate") return pick(kPlateNames, value, p.plate);
  if (part == "flair") return pick(kFlairNames, value, p.flair);
  if (part == "highlight" && (value == "on" || value == "off")) {
    p.highlight = value == "on";
    return true;
  }
  return false;
}

}  // namespace face
