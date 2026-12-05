#include "stage.h"

#include <algorithm>
#include <atomic>
#include <mutex>

#include "esp_attr.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "panel.h"
#include "screen.h"

namespace stage {
namespace {

std::mutex lock;
Director *director;
std::vector<std::string> notice;
std::atomic<int> quarter_turns, brightness;
std::atomic<uint32_t> drawn;
DRAM_ATTR face::Canvas canvas;

double now() { return static_cast<double>(esp_timer_get_time()) / 1e6; }

void draw(void *) {
  constexpr int kAsleep = 10;
  int light = 0;
  screen::init();
  for (;;) {
    face::Pose pose;
    face::Character character;
    std::string caption;
    std::vector<std::string> lines;
    const double t = now();
    bool asleep, shut;
    {
      const std::lock_guard guard(lock);
      if (!notice.empty()) director->keep_awake(t);  // people need to read it
      pose = director->step(t);
      asleep = director->asleep();
      shut = director->shut();
      character = director->character();
      caption = director->caption();
      lines = notice;
    }
    if (shut && light == 0) {  // nothing to see
      vTaskDelay(pdMS_TO_TICKS(33));
      continue;
    }
    if (lines.empty()) {
      face::draw(canvas, character, pose, t, quarter_turns);
      face::draw_caption(canvas, character, caption);
    } else {
      face::draw_notice(canvas, character, pose, t, lines, quarter_turns);
    }
    screen::show(canvas);
    const int wanted = shut ? 0 : asleep ? std::min<int>(kAsleep, brightness) : brightness.load();
    if (light != wanted) panel::set_brightness(light += std::clamp(wanted - light, -2, 12));  // fades out slowly and in quickly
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

void set_brightness(int percent) { brightness = percent; }

void set_orientation(int degrees) { quarter_turns = degrees / 90; }

void touch(std::optional<face::Point> finger, std::optional<face::Point> second) {
  const std::lock_guard guard(lock);
  director->touch(finger, quarter_turns, now(), second);
}

uint32_t frames() { return drawn; }

void with_director(const std::function<void(Director &, double now)> &work) {
  const std::lock_guard guard(lock);
  work(*director, now());
}

}  // namespace stage
