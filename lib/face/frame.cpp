#include "frame.h"

#include <algorithm>
#include <cstring>

namespace face {

void Frame::update(Canvas &canvas, uint16_t *pixels, uint16_t *strip) {
  constexpr int kStrips = Canvas::kSize / kRows;
  struct {
    int from = Canvas::kSize, to = 0;
  } changed[kStrips];
  const auto mark = [&](const Canvas::Stamp &s) {
    for (int i = s.top / kRows; i < kStrips && i * kRows < s.bottom; i++) {
      changed[i].from = std::min<int>(changed[i].from, s.left);
      changed[i].to = std::max<int>(changed[i].to, s.right);
    }
  };

  const int count = canvas.shape_count();
  int old = 0;
  for (int i = 0; i < count; i++) {
    const Canvas::Stamp now = canvas.stamp(i);
    int same = old;
    while (same < count_ && shapes_[same].hash != now.hash) same++;
    if (same == count_) {
      mark(now);  // new or different
      continue;
    }
    while (old < same) mark(shapes_[old++]);  // gone
    old++;
  }
  while (old < count_) mark(shapes_[old++]);
  count_ = count;
  for (int i = 0; i < count; i++) shapes_[i] = canvas.stamp(i);
  if (background_ != canvas.background())
    for (auto &c : changed) c.from = 0, c.to = Canvas::kSize;
  background_ = canvas.background();

  for (int i = 0; i < kStrips; i++) {
    if (changed[i].from >= changed[i].to) continue;
    const int from = changed[i].from & ~31, to = std::min((changed[i].to + 31) & ~31, Canvas::kSize);  // whole cache lines
    canvas.render(strip, i * kRows, kRows, from, to);
    for (int row = 0; row < kRows; row++)
      std::memcpy(pixels + (i * kRows + row) * Canvas::kSize + from, strip + row * Canvas::kSize + from, (to - from) * 2);
  }
}

}  // namespace face
