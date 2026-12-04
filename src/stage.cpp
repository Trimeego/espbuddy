#include "stage.h"

#include <atomic>
#include <mutex>

#include "esp_attr.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "screen.h"

namespace stage {
namespace {

std::mutex lock;
Director *director;
std::vector<std::string> notice;
std::atomic<int> quarter_turns;
std::atomic<uint32_t> drawn;
DRAM_ATTR face::Canvas canvas;

double now() { return static_cast<double>(esp_timer_get_time()) / 1e6; }

void draw(void *) {
  screen::init();
  for (;;) {
    face::Pose pose;
    face::Character character;
    std::string caption;
    std::vector<std::string> lines;
    const double t = now();
    {
      const std::lock_guard guard(lock);
      pose = director->step(t);
      character = director->character();
      caption = director->caption();
      lines = notice;
    }
    if (lines.empty()) {
      face::draw(canvas, character, pose, t, quarter_turns);
      face::draw_caption(canvas, character, caption);
    } else {
      face::draw_notice(canvas, character, pose, t, lines, quarter_turns);
    }
    screen::show(canvas);
    drawn++;
  }
}

}  // namespace

void start(const Characters &characters, std::string_view id) {
  director = new Director(esp_random(), characters, id);
  xTaskCreatePinnedToCore(draw, "draw", 8192, nullptr, 5, nullptr, 1);
}

void set_notice(const std::vector<std::string> &lines) {
  const std::lock_guard guard(lock);
  notice = lines;
}

void set_orientation(int degrees) { quarter_turns = degrees / 90; }

uint32_t frames() { return drawn; }

void with_director(const std::function<void(Director &, double now)> &work) {
  const std::lock_guard guard(lock);
  work(*director, now());
}

}  // namespace stage
