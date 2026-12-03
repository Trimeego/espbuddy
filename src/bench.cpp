// The phase 1 rendering test: animates the test scenes and reports frame times while flash is written.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>

#include "../test/scenes.h"
#include "canvas.h"
#include "esp_heap_caps.h"
#include "esp_littlefs.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "panel.h"

namespace {

constexpr char kTag[] = "bench";
constexpr int kRows = 24, kRefreshesPerFrame = 2;
constexpr int kSceneSeconds = 4, kLoadSeconds = 20;

enum class Load { kNone, kSaves, kUpdate };
constexpr const char *kLoadNames[] = {"idle", "saving a 4 KB file every 0.5 s", "writing the spare firmware slot"};
std::atomic<Load> load{Load::kNone};

DRAM_ATTR face::Canvas canvas;

void apply_motion(face::Pose &p, const face::Scene &s, float t) {
  constexpr float kPi = 3.14159265f;
  const float a = s.amplitude, turn = t * s.hz * 2 * kPi;
  if (s.motion == 'b') {
    p.head_y -= std::fabs(std::sin(turn / 2)) * a;
  } else if (s.motion == 's') {
    p.head_rot += std::sin(turn) * a * .6f;
    p.head_x += std::sin(turn) * a;
  } else if (s.motion == 't') {
    p.head_x += (std::sin(turn) + std::sin(turn * 1.7f)) * a * .5f;
  }
  if (s.motion == 'g') {  // the worst case: glitching on every frame, where the Lab does it now and then
    p.glitch = static_cast<uint32_t>(t * 1000) | 1;
    p.head_x += std::sin(t * 90) * a * 2;
  }
  const float cycle = std::fmod(t, 2.5f);
  if (cycle < .22f) p.blink = std::sin(cycle / .22f * kPi);
}

void write_flash(void *) {
  static uint8_t block[4096];
  std::memset(block, 0xA5, sizeof block);
  esp_vfs_littlefs_conf_t fs = {};
  fs.base_path = "/characters";
  fs.partition_label = "characters";
  fs.format_if_mount_failed = true;
  ESP_ERROR_CHECK(esp_vfs_littlefs_register(&fs));
  const esp_partition_t *spare = esp_ota_get_next_update_partition(nullptr);
  size_t at = 0;
  for (;;) {
    switch (load.load()) {
      case Load::kNone: vTaskDelay(pdMS_TO_TICKS(50)); break;
      case Load::kSaves: {
        FILE *f = std::fopen("/characters/test.tmp", "wb");
        if (f) {
          std::fwrite(block, 1, sizeof block, f);
          std::fclose(f);
          std::rename("/characters/test.tmp", "/characters/test");
        } else {
          ESP_LOGE(kTag, "could not save");
        }
        vTaskDelay(pdMS_TO_TICKS(500));
        break;
      }
      case Load::kUpdate:
        ESP_ERROR_CHECK(esp_partition_erase_range(spare, at, sizeof block));
        ESP_ERROR_CHECK(esp_partition_write(spare, at, block, sizeof block));
        at = (at + sizeof block) % spare->size;
        break;
    }
  }
}

struct Stats {
  int64_t record = 0, render = 0, copy = 0, worst_draw = 0, worst_frame = 0;
  int frames = 0, late = 0;
  int spread[6] = {};  // time between frames: up to 34 ms, 42, 50, 67, 100, longer
};

void draw_frames(void *) {
  constexpr size_t kBytes = panel::kWidth * kRows * 2;
  auto *strip = static_cast<uint16_t *>(heap_caps_aligned_alloc(64, kBytes, MALLOC_CAP_INTERNAL));
  // What each buffer holds, so that only changed parts are copied.
  struct {
    int background = -1;
    face::Canvas::Columns drawn[panel::kHeight / kRows];
  } held[2];
  int back = 1;
  Stats stats;
  int64_t last = esp_timer_get_time(), section = last;
  for (;;) {
    const int64_t now = esp_timer_get_time();
    const float t = static_cast<float>(now) / 1e6f;
    const face::Scene &scene = face::kScenes[(now / 1000000 / kSceneSeconds) % std::size(face::kScenes)];
    face::Pose pose = scene.pose;
    apply_motion(pose, scene, t);
    face::draw(canvas, scene.character, pose, t);
    int64_t mark = esp_timer_get_time();
    stats.record += mark - now;
    for (int y = 0; y < panel::kHeight; y += kRows) {
      const face::Canvas::Columns now_drawn = canvas.touched_columns(y, kRows);
      auto &before = held[back].drawn[y / kRows];
      int from = std::min(now_drawn.from, before.from), to = std::max(now_drawn.to, before.to);
      before = now_drawn;
      if (held[back].background != canvas.background()) from = 0, to = panel::kWidth;
      if (from >= to) continue;
      from &= ~31;  // whole cache lines
      to = std::min((to + 31) & ~31, panel::kWidth);
      canvas.render(strip, y, kRows);
      // A one-pixel frame makes any shift of the picture visible.
      for (int row = 0; row < kRows; row++) strip[row * panel::kWidth] = strip[(row + 1) * panel::kWidth - 1] = 0x07E0;
      if (y == 0) std::fill_n(strip, panel::kWidth, 0x07E0);
      if (y + kRows == panel::kHeight) std::fill_n(strip + (kRows - 1) * panel::kWidth, panel::kWidth, 0x07E0);
      const int64_t a = esp_timer_get_time();
      stats.render += a - mark;
      for (int row = 0; row < kRows; row++)
        std::memcpy(panel::buffer(back) + (y + row) * panel::kWidth + from, strip + row * panel::kWidth + from,
                    (to - from) * 2);
      mark = esp_timer_get_time();
      stats.copy += mark - a;
    }
    held[back].background = canvas.background();
    stats.worst_draw = std::max(stats.worst_draw, mark - now);
    panel::show(back, kRefreshesPerFrame);
    back ^= 1;
    const int64_t shown = esp_timer_get_time(), gap = shown - last;
    last = shown;
    stats.frames++;
    stats.worst_frame = std::max(stats.worst_frame, gap);
    const int limits[] = {34000, 42000, 50000, 67000, 100000};
    stats.spread[std::upper_bound(limits, limits + 5, gap) - limits]++;
    if (shown - section > kLoadSeconds * 1000000LL) {
      const int n = stats.frames;
      const int current = static_cast<int>(load.load());
      ESP_LOGI(kTag, "%s: %.1f fps | record %lld, render %lld, copy %lld us | worst draw %lld, worst frame %lld us",
               kLoadNames[current], n * 1e6 / static_cast<double>(shown - section), stats.record / n, stats.render / n,
               stats.copy / n, stats.worst_draw, stats.worst_frame);
      ESP_LOGI(kTag, "  frames by gap (ms): <=34 %d, <=42 %d, <=50 %d, <=67 %d, <=100 %d, more %d | least free %u KB%s",
               stats.spread[0], stats.spread[1], stats.spread[2], stats.spread[3], stats.spread[4], stats.spread[5],
               static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024),
               canvas.complete() ? "" : " | INCOMPLETE");
      stats = Stats();
      section = last = esp_timer_get_time();
      static int sections = 0;  // one round only, so the flash is not worn by a board left running
      load = ++sections < 3 ? static_cast<Load>(current + 1) : Load::kNone;
    }
  }
}

}  // namespace

void start_bench() {
  xTaskCreatePinnedToCore(draw_frames, "draw", 8192, nullptr, 5, nullptr, 1);
  xTaskCreatePinnedToCore(write_flash, "flash", 6144, nullptr, 4, nullptr, 0);
}
