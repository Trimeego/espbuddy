#include "screen.h"

#include <cassert>

#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "frame.h"
#include "panel.h"

namespace screen {
namespace {

constexpr int kRefreshesPerFrame = 2;

uint16_t *strip;  // in internal memory, which is much faster than the frame buffers
face::Frame frames[panel::kBuffers];
int back = 1;

}  // namespace

void init() {
  strip = static_cast<uint16_t *>(
      heap_caps_aligned_alloc(64, panel::kWidth * face::Frame::kRows * 2, MALLOC_CAP_INTERNAL));
  assert(strip);
}

int show(face::Canvas &canvas) {
  const int64_t start = esp_timer_get_time();
  frames[back].update(canvas, panel::buffer(back), strip);
  const int took = static_cast<int>(esp_timer_get_time() - start);
  panel::show(back, kRefreshesPerFrame);
  back ^= 1;
  return took;
}

void reset() {
  for (face::Frame &f : frames) f = face::Frame();
  back = 1;
}

}  // namespace screen
