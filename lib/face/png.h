// Writes a PNG a row at a time, with very little memory. Compresses runs of equal pixels, which suits flat drawings.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace face {

class PngWriter {
 public:
  using Sink = std::function<void(const uint8_t *data, size_t size)>;

  PngWriter(int width, int height, Sink sink);
  void row(const uint16_t *rgb565);
  void finish();

 private:
  void chunk(const char *type, const uint8_t *data, size_t size);
  void byte(uint8_t value);  // into the compressed stream
  void end_run();
  void code(uint32_t value, int bits);  // most significant bit first
  void put(uint32_t value, int bits);   // least significant bit first
  void literal(int value);

  Sink sink_;
  std::vector<uint8_t> above_, out_;
  uint32_t bits_ = 0, sum_a_ = 1, sum_b_ = 0;
  int bit_count_ = 0, last_ = -1, run_ = 0;
};

}  // namespace face
