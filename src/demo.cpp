// Shows every character in every state, with gestures and speech, and reports how fast they draw.
#include <algorithm>
#include <cstdio>
#include <iterator>

#include "animator.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "screen.h"

namespace {

constexpr char kTag[] = "demo";
// The first two rounds are quick, one upright and one turned, to measure every face. Then it slows down to watch.
constexpr double kQuick = 1, kSlow = 3;

DRAM_ATTR face::Canvas canvas;

void run(void *) {
  screen::init();
  face::Animator animator(esp_random());
  int64_t last = esp_timer_get_time();
  for (int round = 0;; round++) {
    const int turns = round == 1 ? 1 : 0;
    const double seconds = round < 2 ? kQuick : kSlow;
    int slowest_ever = 0, late_ever = 0, frames_ever = 0;
    for (const face::BuiltIn &who : face::kCharacters) {
      int slowest = 0, late = 0, frames = 0;
      int64_t total = 0;
      const char *slowest_state = "";
      animator.set_character(who.character);
      for (size_t s = 0; s < std::size(face::kStates); s++) {
        double t = static_cast<double>(esp_timer_get_time()) / 1e6;
        const double end = t + seconds;
        animator.set_state(static_cast<face::State>(s), 1);
        animator.set_speaking(s % 4 == 3);
        animator.play(static_cast<face::Gesture>(s % std::size(face::kGestureMs)), t + seconds / 3);
        char caption[64];
        std::snprintf(caption, sizeof caption, "%s: %s", who.name, face::kStateNames[s]);
        while (t < end) {
          const int64_t start = esp_timer_get_time();
          face::draw(canvas, animator.character(), animator.step(t), t, turns);
          face::draw_caption(canvas, animator.character(), caption);
          const int recorded = static_cast<int>(esp_timer_get_time() - start);
          const int took = recorded + screen::show(canvas);
          const int64_t now = esp_timer_get_time();
          if (now - last > 34000 && frames_ever + frames > 0) late++;
          last = now;
          frames++;
          total += took;
          if (took > slowest) slowest = took, slowest_state = face::kStateNames[s];
          t = static_cast<double>(now) / 1e6;
        }
        if (!canvas.complete()) ESP_LOGE(kTag, "%s does not fit the canvas", caption);
      }
      ESP_LOGI(kTag, "%-20s turned %d: average %2d ms, slowest %2d ms (%s), late %d of %d", who.id, turns * 90,
               static_cast<int>(total / frames / 1000), slowest / 1000, slowest_state, late, frames);
      slowest_ever = std::max(slowest_ever, slowest);
      late_ever += late;
      frames_ever += frames;
    }
    ESP_LOGI(kTag, "round %d done: slowest %d us, late %d of %d, least free memory %u KB", round, slowest_ever, late_ever,
             frames_ever, static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024));
  }
}

}  // namespace

void start_demo() { xTaskCreatePinnedToCore(run, "draw", 8192, nullptr, 5, nullptr, 1); }
