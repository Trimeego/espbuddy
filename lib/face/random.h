// A small random source that gives the same numbers on the device, the Mac and in the browser tests.
#pragma once
#include <cstdint>

namespace face {

class Random {
 public:
  explicit Random(uint32_t seed) : state_(seed ? seed : 1) {}
  uint32_t bits() {
    state_ ^= state_ << 13;
    state_ ^= state_ >> 17;
    state_ ^= state_ << 5;
    return state_;
  }
  // From 0 up to 1.
  float next() { return static_cast<float>(bits() >> 8) / 16777216.0f; }

 private:
  uint32_t state_;
};

}  // namespace face
