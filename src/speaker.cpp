#include "speaker.h"

#include <atomic>
#include <cstdio>
#include <cstring>

#include "board.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

namespace speaker {
namespace {

struct Request {
  bool stop;
  sound::Name name;
  sound::Voice voice;
  int volume;  // or -1 for the everyday one
  char character[33];  // whose recording to look for, or ""
};

QueueHandle_t requests;
std::atomic<int> volume{85};
constexpr int kChunk = 240;            // one DMA buffer: 15 ms
constexpr int kQuietAfterMs = 300;     // the amplifier stays on this long after a sound, so sounds close together don't pop

void run(void *) {
  sound::Player player;
  FILE *clip = nullptr;  // a recording playing, in place of the player
  int16_t buffer[kChunk];
  auto playing = [&] { return clip || player.playing(); };
  auto stop = [&] {
    player.stop();
    if (clip) fclose(clip), clip = nullptr;
  };
  for (;;) {
    Request r;
    // Waits for a sound; while one plays, only checks for the next between buffers.
    auto start = [&] {
      stop();
      board::set_volume(r.volume >= 0 ? r.volume : volume.load());
      if (r.character[0]) clip = fopen(clip_path(r.character, r.name).c_str(), "rb");
      if (!clip) player.play(r.name, r.voice);
    };
    if (xQueueReceive(requests, &r, playing() ? 0 : pdMS_TO_TICKS(kQuietAfterMs)) == pdTRUE) {
      if (r.stop) stop(); else start();
    } else if (!playing()) {
      board::quiet();
      xQueueReceive(requests, &r, portMAX_DELAY);
      if (r.stop) continue;
      start();
    }
    if (!playing()) continue;
    size_t n;
    if (clip) {
      n = fread(buffer, sizeof(int16_t), kChunk, clip);
      if (n < kChunk) fclose(clip), clip = nullptr;
    } else {
      n = player.render(buffer, kChunk);
    }
    for (size_t i = n; i < kChunk; i++) buffer[i] = 0;
    board::play(buffer, kChunk);
  }
}

}  // namespace

void start() {
  // Known when the firmware is built, so a board without a speaker keeps none of this code.
  if constexpr (!board::kBoard.features.sound) return;
  if (requests) return;
  if (!board::start_speaker(sound::kRate)) return;
  requests = xQueueCreate(4, sizeof(Request));
  xTaskCreatePinnedToCore(run, "speaker", 4096, nullptr, 5, nullptr, 0);
}

void play(sound::Name name, const sound::Voice &voice, int volume, std::string_view character) {
  if (!requests) return;
  Request r = {false, name, voice, volume, {}};
  if (character.size() < sizeof r.character) std::memcpy(r.character, character.data(), character.size());
  xQueueSend(requests, &r, 0);
}

std::string clip_path(std::string_view character, sound::Name name) {
  return std::string(kClipFolder) + "/" + std::string(character) + "." + std::string(sound::name_of(name)) + ".pcm";
}

// Applied by the task as each sound starts, so the codec is only ever touched from there.
void set_volume(int percent) { volume = percent; }

void hush() {
  if (!requests) return;
  const Request r = {true, {}, {}, -1, {}};
  xQueueSend(requests, &r, 0);  // the task turns the amplifier off once it's quiet
}

}  // namespace speaker
