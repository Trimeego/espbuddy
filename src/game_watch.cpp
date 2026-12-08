#include "game_watch.h"

#include <atomic>
#include <string>
#include <vector>

#include "director.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"
#include "game.h"
#include "game_show.h"
#include "stage.h"

extern const char recording_start[] asm("_binary_nfl_comeback_json_start");
extern const char recording_end[] asm("_binary_nfl_comeback_json_end");

namespace game_watch {
namespace {

constexpr char kTag[] = "games";

// ArduinoJson's memory from PSRAM: internal memory is short (docs/measurements).
struct Spiram : ArduinoJson::Allocator {
  void *allocate(size_t n) override { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM); }
  void deallocate(void *p) override { heap_caps_free(p); }
  void *reallocate(void *p, size_t n) override { return heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM); }
} spiram;

std::atomic<uint32_t> rehearsal{0};  // the newest; an older one stops at its next step

struct Job {
  uint32_t n;
  bool home;
  std::vector<games::Game> polls;
};

void replay(void *arg) {
  Job *job = static_cast<Job *>(arg);
  game_show::Watch watch(job->home ? job->polls[0].home.id : job->polls[0].away.id, true);
  for (size_t i = 0; i < job->polls.size() && rehearsal == job->n; i++) {
    stage::with_director([&](Director &d, double now) {
      games::Game g = job->polls[i];
      g.id = "rehearsal";
      game_show::play(watch.update(g, now), d, now);
    });
    vTaskDelay(pdMS_TO_TICKS(static_cast<uint32_t>((i == 0 ? kRehearsalLead : kRehearsalStep) * 1000)));
  }
  delete job;
  vTaskDeleteWithCaps(nullptr);
}

}  // namespace

double rehearse(bool home) {
  JsonDocument doc(&spiram);
  if (deserializeJson(doc, recording_start, recording_end - recording_start)) return 0;
  Job *job = new Job{++rehearsal, home, {}};
  stage::with_director([&](Director &, double now) {
    job->polls = games::read_recording(doc.as<JsonVariantConst>(), now + kRehearsalLead);
  });
  if (job->polls.empty()) {
    delete job;
    return 0;
  }
  const double seconds = kRehearsalLead + kRehearsalStep * static_cast<double>(job->polls.size() - 1) + game_show::kLinger;
  if (xTaskCreatePinnedToCoreWithCaps(replay, "game_rehearsal", 6144, job, 1, nullptr, 0, MALLOC_CAP_SPIRAM) != pdPASS) {
    ESP_LOGW(kTag, "no memory for the rehearsal");
    delete job;
    return 0;
  }
  return seconds;
}

}  // namespace game_watch
