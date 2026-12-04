#include "stage.h"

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
DRAM_ATTR face::Canvas canvas;

double now() { return static_cast<double>(esp_timer_get_time()) / 1e6; }

void draw(void *) {
  screen::init();
  for (;;) {
    face::Pose pose;
    face::Character character;
    std::string caption;
    const double t = now();
    {
      const std::lock_guard guard(lock);
      pose = director->step(t);
      character = director->character();
      caption = director->caption();
    }
    face::draw(canvas, character, pose, t);
    face::draw_caption(canvas, character, caption);
    screen::show(canvas);
  }
}

}  // namespace

void start(const Characters &characters, std::string_view id) {
  director = new Director(esp_random(), characters, id);
  xTaskCreatePinnedToCore(draw, "draw", 8192, nullptr, 5, nullptr, 1);
}

void with_director(const std::function<void(Director &, double now)> &work) {
  const std::lock_guard guard(lock);
  work(*director, now());
}

}  // namespace stage
