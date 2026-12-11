// The synthesizer: every sound renders, stays in range, sounds the same each time and however it's buffered, and
// follows the voice. Writes each sound to build/sounds/<name>.wav to listen to on the computer.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "sound.h"

namespace {

int failures = 0;

#define CHECK(condition) \
  if (!(condition)) failures++, std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #condition)

using sound::Name;

std::vector<int16_t> render(Name name, const sound::Voice &voice, size_t chunk = 256) {
  sound::Player player;
  player.play(name, voice);
  std::vector<int16_t> out;
  int16_t buffer[1024];
  for (size_t n; (n = player.render(buffer, chunk)) > 0;) out.insert(out.end(), buffer, buffer + n);
  return out;
}

int peak(const std::vector<int16_t> &s) {
  int p = 0;
  for (int16_t v : s) p = std::max(p, std::abs(static_cast<int>(v)));
  return p;
}

int crossings(const std::vector<int16_t> &s) {
  int n = 0;
  for (size_t i = 1; i < s.size(); i++) n += (s[i - 1] < 0) != (s[i] < 0);
  return n;
}

void write_wav(const std::string &path, const std::vector<int16_t> &s) {
  FILE *f = std::fopen(path.c_str(), "wb");
  if (!f) return;
  auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
  auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
  const uint32_t bytes = static_cast<uint32_t>(s.size() * 2);
  std::fwrite("RIFF", 1, 4, f), u32(36 + bytes), std::fwrite("WAVEfmt ", 1, 8, f);
  u32(16), u16(1), u16(1), u32(sound::kRate), u32(sound::kRate * 2), u16(2), u16(16);
  std::fwrite("data", 1, 4, f), u32(bytes), std::fwrite(s.data(), 2, s.size(), f);
  std::fclose(f);
}

void every_sound() {
  std::system("mkdir -p build/sounds");
  for (int i = 0; i < static_cast<int>(Name::count); i++) {
    const Name name = static_cast<Name>(i);
    const std::vector<int16_t> s = render(name, {});
    const float seconds = static_cast<float>(s.size()) / sound::kRate;
    if (!(seconds > 0.1f && seconds < 1.5f)) std::printf("  %s lasts %.2f s\n", std::string(sound::name_of(name)).c_str(), static_cast<double>(seconds));
    CHECK(seconds > 0.1f && seconds < 1.5f);
    // Loud enough to hear, never clipped.
    CHECK(peak(s) > 8000 && peak(s) < 32767);
    // Silent at both ends, so it starts and stops without a click.
    CHECK(std::abs(s.front()) < 500 && std::abs(s.back()) < 500);
    CHECK(render(name, {}) == s);
    CHECK(render(name, {}, 1) == s && render(name, {}, 1000) == s);
    CHECK(sound::name_from(sound::name_of(name)) == name);
    write_wav("build/sounds/" + std::string(sound::name_of(name)) + ".wav", s);
  }
  CHECK(!sound::name_from("kazoo"));
}

void voices() {
  const std::vector<int16_t> plain = render(Name::boop, {});
  // A higher voice crosses zero about as many times more often.
  const float up = static_cast<float>(crossings(render(Name::boop, {.pitch = 1.5f}))) / static_cast<float>(crossings(plain));
  CHECK(up > 1.35f && up < 1.65f);
  // A faster voice is over sooner.
  const float quick = static_cast<float>(render(Name::chirp, {.speed = 2}).size()) / static_cast<float>(render(Name::chirp, {}).size());
  CHECK(quick > 0.45f && quick < 0.55f);
  // A buzzier timbre puts more of the sound into its upper harmonics: more of its energy is in quick changes.
  auto roughness = [](const std::vector<int16_t> &s) {
    double d = 0, e = 0;
    for (size_t i = 1; i < s.size(); i++) d += std::pow(s[i] - s[i - 1], 2), e += std::pow(s[i], 2);
    return d / e;
  };
  CHECK(roughness(render(Name::boop, {.timbre = 1})) > 1.2 * roughness(render(Name::boop, {.timbre = 0})));
  // Out-of-range voices are held to what still sounds like a sound.
  CHECK(render(Name::boop, {.pitch = 50, .speed = 0}) == render(Name::boop, {.pitch = 2, .speed = 0.5f}));
  // A new sound cuts off the one playing; stop() silences it.
  sound::Player player;
  int16_t buffer[64];
  player.play(Name::purr, {});
  player.render(buffer, 64);
  player.stop();
  CHECK(!player.playing() && player.render(buffer, 64) == 0);
}

}  // namespace

int main() {
  every_sound();
  voices();
  std::printf("sound: %d failures\n", failures);
  return failures ? 1 : 0;
}
