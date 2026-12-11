// Finds states and parts by the names callers use.
#pragma once
#include <string_view>

#include "vocabulary.gen.h"

namespace face {

// A state's name or alias. Case, spaces and hyphens do not matter. Null if there is no such word.
const StateWord *find_state(std::string_view word);

// Sets one part, such as "eye" to "ring". False if either name is unknown.
bool set_part(Parts &parts, std::string_view part, std::string_view value);

// The names of every part, in the vocabulary's order.
inline constexpr const char *kPartNames[] = {"eye",  "pupil", "brow", "mouth", "cheeks", "plate",     "highlight", "flair", "beard", "nose",
                                             "sun",  "moon",  "cloud", "fog",  "wind",   "rain",      "snow",      "lightning",
                                             "readout"};

// Finds a name in one of the k...Names tables.
template <typename T, size_t N>
bool pick(const char *const (&names)[N], std::string_view name, T &out) {
  for (size_t i = 0; i < N; i++)
    if (name == names[i]) {
      out = static_cast<T>(i);
      return true;
    }
  return false;
}

}  // namespace face
