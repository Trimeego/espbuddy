#include "png.h"

namespace face {
namespace {

constexpr size_t kChunk = 2048;

uint32_t crc(uint32_t value, const uint8_t *data, size_t size) {
  for (size_t i = 0; i < size; i++) {
    value ^= data[i];
    for (int bit = 0; bit < 8; bit++) value = value >> 1 ^ (value & 1 ? 0xEDB88320u : 0);
  }
  return value;
}

void big_endian(uint32_t value, uint8_t *out) {
  for (int i = 0; i < 4; i++) out[i] = static_cast<uint8_t>(value >> (24 - 8 * i));
}

}  // namespace

PngWriter::PngWriter(int width, int height, Sink sink) : sink_(std::move(sink)), above_(width * 3) {
  static constexpr uint8_t kSignature[] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  sink_(kSignature, sizeof kSignature);
  uint8_t header[13] = {0, 0, 0, 0, 0, 0, 0, 0, 8, 2, 0, 0, 0};  // 8 bits each of red, green and blue
  big_endian(width, header);
  big_endian(height, header + 4);
  chunk("IHDR", header, sizeof header);
  out_.reserve(kChunk + 8);
  out_ = {0x78, 0x01};
  put(1, 1);  // the only block
  put(1, 2);  // with the standard codes
}

void PngWriter::chunk(const char *type, const uint8_t *data, size_t size) {
  uint8_t head[8], tail[4];
  big_endian(static_cast<uint32_t>(size), head);
  for (int i = 0; i < 4; i++) head[4 + i] = type[i];
  sink_(head, sizeof head);
  if (size) sink_(data, size);
  big_endian(~crc(crc(~0u, head + 4, 4), data, size), tail);
  sink_(tail, sizeof tail);
}

void PngWriter::put(uint32_t value, int bits) {
  bits_ |= value << bit_count_;
  for (bit_count_ += bits; bit_count_ >= 8; bit_count_ -= 8, bits_ >>= 8) out_.push_back(static_cast<uint8_t>(bits_));
  if (out_.size() >= kChunk) {
    chunk("IDAT", out_.data(), out_.size());
    out_.clear();
  }
}

void PngWriter::code(uint32_t value, int bits) {
  uint32_t turned = 0;
  for (int i = 0; i < bits; i++) turned |= (value >> i & 1) << (bits - 1 - i);
  put(turned, bits);
}

void PngWriter::literal(int value) {
  if (value < 144) code(0x30 + value, 8);
  else code(0x190 + value - 144, 9);
}

// Writes the repeats of the last byte.
void PngWriter::end_run() {
  while (run_ >= 3) {
    // Lengths of 258 and 3 to 10 need no extra bits.
    const int length = run_ >= 258 ? 258 : run_ > 10 ? 10 : run_;
    if (length == 258) code(0xC0 + 285 - 280, 8);
    else code(length - 2, 7);
    put(0, 5);  // one byte back
    run_ -= length;
  }
  for (; run_ > 0; run_--) literal(last_);
}

void PngWriter::byte(uint8_t value) {
  sum_a_ = (sum_a_ + value) % 65521;
  sum_b_ = (sum_b_ + sum_a_) % 65521;
  if (value == last_) {
    run_++;
    return;
  }
  end_run();
  last_ = value;
  literal(value);
}

void PngWriter::row(const uint16_t *pixels) {
  byte(2);  // each byte is the difference from the one above
  for (size_t i = 0; i < above_.size(); i += 3) {
    const uint16_t p = *pixels++;
    const uint8_t r = p >> 11, g = p >> 5 & 63, b = p & 31;
    const uint8_t rgb[] = {static_cast<uint8_t>(r << 3 | r >> 2), static_cast<uint8_t>(g << 2 | g >> 4),
                           static_cast<uint8_t>(b << 3 | b >> 2)};
    for (int k = 0; k < 3; k++) {
      byte(static_cast<uint8_t>(rgb[k] - above_[i + k]));
      above_[i + k] = rgb[k];
    }
  }
}

void PngWriter::finish() {
  end_run();
  code(0, 7);
  if (bit_count_ > 0) put(0, 8 - bit_count_);
  for (const uint32_t sum : {sum_b_, sum_a_}) {
    put(sum >> 8, 8);
    put(sum & 255, 8);
  }
  if (!out_.empty()) chunk("IDAT", out_.data(), out_.size());
  chunk("IEND", nullptr, 0);
}

}  // namespace face
