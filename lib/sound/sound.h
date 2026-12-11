// Buddy's sounds, synthesized rather than recorded: a few notes per sound, each a tone sliding from one pitch to
// another under an envelope, shaped by the character's voice (pitch, timbre, speed). It renders 16 kHz mono samples a
// buffer at a time, so it needs no storage and only a little memory. The same code runs on the board and on the host,
// where tests check what it renders (plans/multi-board-plan.md, phase 4).
#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace sound {

inline constexpr int kRate = 16000;  // samples a second

// A character's voice for its sounds. pitch and speed multiply; timbre goes from a pure tone (0) to a buzzy one (1);
// wobble from a steady voice (0) to a quavering one (1).
struct Voice {
  float pitch = 1, timbre = 0.3f, speed = 1, wobble = 0;
};

enum class Name : uint8_t { chirp, boop, sigh, yawn, purr, cheer, groan, gasp, giggle, alarm, count };

std::string_view name_of(Name name);
std::optional<Name> name_from(std::string_view text);

enum class Wave : uint8_t { tone, noise };

// One note: from `from` Hz to `to` Hz over `ms`, rising in `attack` ms and falling over the last `release` ms, with
// vibrato `wobble` (a fraction of the pitch) at `wobble_hz`, and its loudness pulsing by `pulse` (0 to 1) at
// `pulse_hz`. `gap` ms of silence follow it.
struct Note {
  Wave wave;
  float from, to, ms, attack, release, level;
  float wobble_hz = 0, wobble = 0, pulse_hz = 0, pulse = 0, gap = 0;
};

// Plays one sound at a time. play() starts a sound (cutting off one already playing); render() fills a buffer.
class Player {
 public:
  void play(Name name, const Voice &voice);
  void stop() { count_ = 0; }
  bool playing() const { return index_ < count_; }
  // Fills `out` with up to `size` samples and returns how many it wrote: fewer once the sound ends.
  size_t render(int16_t *out, size_t size);

 private:
  static constexpr int kMaxNotes = 8;
  Note notes_[kMaxNotes];
  int count_ = 0, index_ = 0;
  Voice voice_;
  uint32_t at_ = 0;          // samples into the current note, its gap included
  float phase_ = 0, wobble_phase_ = 0, pulse_phase_ = 0, quaver_phase_ = 0, smooth_ = 0;
  uint32_t noise_ = 0x2545F491;
};

}  // namespace sound
