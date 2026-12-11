// Built-in recordings, embedded in the firmware of boards with a speaker (sounds/README.md). The build lists them in
// clips.gen.cpp, from the files in sounds/.
#pragma once
#include <cstddef>
#include <cstdint>

namespace clips {

struct Clip {
  const char *character, *sound;
  const uint8_t *start, *end;  // 16-bit little-endian mono samples at 16 kHz; not necessarily aligned
};

extern const Clip kAll[];
extern const size_t kCount;

}  // namespace clips
