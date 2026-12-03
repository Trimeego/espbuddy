// Keeps a frame buffer up to date by redrawing only where shapes changed.
#pragma once
#include "canvas.h"

namespace face {

class Frame {
 public:
  static constexpr int kRows = 24;  // rows drawn at a time

  // Makes `pixels`, which must be the same buffer every time, show the canvas. `strip` is work space for kRows rows.
  void update(Canvas &canvas, uint16_t *pixels, uint16_t *strip);

 private:
  int background_ = -1;
  int count_ = 0;
  Canvas::Stamp shapes_[Canvas::kMaxShapes];  // what the buffer shows
};

}  // namespace face
