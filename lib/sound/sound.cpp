#include "sound.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace sound {
namespace {

constexpr float kTau = 6.28318530718f;
constexpr float kPeak = 26000;  // full scale, with room for the low-pass to overshoot a little

constexpr std::string_view kNames[] = {"chirp", "boop", "sigh", "yawn", "purr", "cheer", "groan", "gasp", "giggle", "alarm"};
static_assert(std::size(kNames) == static_cast<size_t>(Name::count));

// The sounds, at a voice of pitch 1 and speed 1. Pitches stay above 300 Hz: the board's own speaker is small, and
// lower notes barely come out of it.
int notes_for(Name name, Note *out) {
  auto put = [&](std::initializer_list<Note> notes) {
    int n = 0;
    for (const Note &note : notes) out[n++] = note;
    return n;
  };
  using enum Wave;
  switch (name) {
    case Name::chirp:
      return put({{tone, 900, 1800, 90, 5, 40, 0.8f, 0, 0, 0, 0, 25},
                  {tone, 1200, 2200, 70, 5, 40, 0.7f}});
    case Name::boop:
      return put({{tone, 720, 500, 150, 6, 90, 0.85f}});
    case Name::sigh:
      return put({{noise, 1800, 900, 180, 60, 100, 0.25f},
                  {tone, 560, 360, 650, 120, 380, 0.6f, 5, 0.015f}});
    case Name::yawn:
      return put({{tone, 420, 720, 320, 80, 40, 0.6f, 5, 0.01f},
                  {tone, 720, 330, 720, 20, 420, 0.65f, 5, 0.02f}});
    case Name::purr:
      return put({{tone, 340, 320, 900, 80, 250, 0.65f, 0, 0, 24, 0.85f}});
    case Name::cheer:
      return put({{tone, 660, 660, 85, 4, 30, 0.7f, 0, 0, 0, 0, 10},
                  {tone, 830, 830, 85, 4, 30, 0.7f, 0, 0, 0, 0, 10},
                  {tone, 990, 990, 85, 4, 30, 0.75f, 0, 0, 0, 0, 10},
                  {tone, 1320, 1320, 260, 4, 140, 0.8f, 7, 0.03f}});
    case Name::groan:
      return put({{tone, 430, 300, 620, 60, 260, 0.7f, 6, 0.03f}});
    case Name::gasp:
      return put({{noise, 2800, 4200, 130, 10, 70, 0.55f},
                  {tone, 900, 1350, 110, 5, 60, 0.6f}});
    case Name::giggle:
      return put({{tone, 1100, 1300, 60, 4, 30, 0.65f, 0, 0, 0, 0, 40},
                  {tone, 1000, 1200, 60, 4, 30, 0.6f, 0, 0, 0, 0, 40},
                  {tone, 1150, 1350, 60, 4, 30, 0.65f, 0, 0, 0, 0, 40},
                  {tone, 1050, 1250, 60, 4, 30, 0.6f, 0, 0, 0, 0, 40},
                  {tone, 1200, 1500, 90, 4, 60, 0.6f}});
    case Name::alarm:
      return put({{tone, 1400, 1400, 150, 3, 20, 0.75f},
                  {tone, 1000, 1000, 150, 3, 20, 0.75f},
                  {tone, 1400, 1400, 150, 3, 20, 0.75f},
                  {tone, 1000, 1000, 150, 3, 20, 0.75f}});
    case Name::count:
      break;
  }
  return 0;
}

uint32_t samples(float ms) { return static_cast<uint32_t>(std::max(ms, 0.0f) * kRate / 1000); }

}  // namespace

std::string_view name_of(Name name) {
  const size_t i = static_cast<size_t>(name);
  return i < std::size(kNames) ? kNames[i] : std::string_view();
}

std::optional<Name> name_from(std::string_view text) {
  for (size_t i = 0; i < std::size(kNames); i++)
    if (kNames[i] == text) return static_cast<Name>(i);
  return {};
}

void Player::play(Name name, const Voice &voice) {
  voice_ = voice;
  voice_.pitch = std::clamp(voice_.pitch, 0.5f, 2.0f);
  voice_.speed = std::clamp(voice_.speed, 0.5f, 2.0f);
  voice_.timbre = std::clamp(voice_.timbre, 0.0f, 1.0f);
  voice_.wobble = std::clamp(voice_.wobble, 0.0f, 1.0f);
  count_ = notes_for(name, notes_);
  // The voice's speed shortens or stretches every part of a note, and quickens its vibrato and pulse.
  for (int i = 0; i < count_; i++) {
    Note &n = notes_[i];
    for (float *ms : {&n.ms, &n.attack, &n.release, &n.gap}) *ms /= voice_.speed;
    n.wobble_hz *= voice_.speed;
    n.pulse_hz *= voice_.speed;
  }
  index_ = 0;
  at_ = 0;
  phase_ = wobble_phase_ = pulse_phase_ = quaver_phase_ = smooth_ = 0;
}

size_t Player::render(int16_t *out, size_t size) {
  size_t written = 0;
  // A sine pushed into soft clipping: the voice's timbre is how hard, from a pure tone toward a square.
  const float drive = 1 + 6 * voice_.timbre, norm = 1 / std::tanh(drive);
  while (written < size && index_ < count_) {
    const Note &n = notes_[index_];
    const uint32_t length = std::max<uint32_t>(samples(n.ms), 1), gap = samples(n.gap);
    const uint32_t attack = samples(n.attack), release = std::min(samples(n.release), length);
    const float scale = n.wave == Wave::tone ? voice_.pitch : 1;
    for (; written < size && at_ < length + gap; at_++) {
      float y = 0;
      if (at_ < length) {
        const float x = static_cast<float>(at_) / static_cast<float>(length);
        float hz = n.from * std::pow(n.to / n.from, x) * scale;
        if (n.wobble > 0) {
          hz *= 1 + n.wobble * std::sin(wobble_phase_);
          wobble_phase_ = std::fmod(wobble_phase_ + kTau * n.wobble_hz / kRate, kTau);
        }
        // The voice's own quaver, on every tone: up to 6% of the pitch, about 6 times a second.
        if (voice_.wobble > 0 && n.wave == Wave::tone) {
          hz *= 1 + 0.06f * voice_.wobble * std::sin(quaver_phase_);
          quaver_phase_ = std::fmod(quaver_phase_ + kTau * 6 * voice_.speed / kRate, kTau);
        }
        float env = n.level;
        if (at_ < attack) env *= static_cast<float>(at_) / static_cast<float>(attack);
        if (at_ + release > length) env *= static_cast<float>(length - at_) / static_cast<float>(release);
        if (n.pulse > 0) {
          env *= 1 - n.pulse * 0.5f * (1 + std::sin(pulse_phase_));
          pulse_phase_ = std::fmod(pulse_phase_ + kTau * n.pulse_hz / kRate, kTau);
        }
        if (n.wave == Wave::tone) {
          y = std::tanh(drive * std::sin(phase_)) * norm;
          phase_ = std::fmod(phase_ + kTau * std::min(hz, kRate * 0.45f) / kRate, kTau);
          // A gentle low-pass, so a buzzy voice doesn't fold its harmonics back as hiss.
          smooth_ += 0.75f * (y - smooth_);
        } else {
          // White noise through a low-pass whose cutoff is the note's pitch: a breath, brighter or darker.
          noise_ ^= noise_ << 13;
          noise_ ^= noise_ >> 17;
          noise_ ^= noise_ << 5;
          const float white = static_cast<float>(static_cast<int32_t>(noise_)) / 2147483648.0f;
          const float a = 1 - std::exp(-kTau * std::min(hz, kRate * 0.45f) / kRate);
          smooth_ += a * (white - smooth_);
        }
        y = smooth_ * env;
      } else {
        smooth_ = 0;
      }
      out[written++] = static_cast<int16_t>(std::clamp(y * kPeak, -32767.0f, 32767.0f));
    }
    if (at_ >= length + gap) {
      index_++;
      at_ = 0;
    }
  }
  return written;
}

}  // namespace sound
