// Phase 0: proves the panel, its timing and touch. Over serial, a number sets the pixel clock in MHz.
#include <cstdio>
#include <cstdlib>

#include "driver/uart.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "panel.h"
#include "test_screen.h"
#include "touch.h"

namespace {
constexpr char kTag[] = "main";

// Returns a new clock in MHz once a whole line has arrived, else 0.
int read_clock_command() {
  static char line[8];
  static size_t length = 0;
  uint8_t c;
  while (uart_read_bytes(UART_NUM_0, &c, 1, 0) == 1) {
    if (c == '\n' || c == '\r') {
      line[length] = 0;
      length = 0;
      const int mhz = std::atoi(line);
      if (mhz >= 6 && mhz <= 24) return mhz;
    } else if (length < sizeof(line) - 1) {
      line[length++] = c;
    }
  }
  return 0;
}
}  // namespace

extern "C" void app_main() {
  ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 256, 0, 0, nullptr, 0));
  int mhz = 16;
  panel::init(mhz * 1000000);
  uint16_t *pixels = panel::buffer(0);
  test_screen::draw(pixels);
  panel::show(0);
  const bool has_touch = touch::init();
  ESP_LOGI(kTag, "touch %s, free internal %u, free PSRAM %u", has_touch ? "found" : "missing",
           static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
           static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
  test_screen::text(pixels, 20, 440, 2, has_touch ? "TOUCH THE SCREEN TO DRAW" : "NO TOUCHSCREEN FOUND", 0xFFFF, 0);

  int64_t last_report = esp_timer_get_time();
  uint32_t last_count = panel::refresh_count();
  bool was_down = false;
  while (true) {
    if (const int requested = read_clock_command()) {
      mhz = requested;
      panel::set_pixel_clock(mhz * 1000000);
    }
    uint16_t x, y;
    const bool down = touch::read(x, y);
    if (down) {
      test_screen::dot(pixels, x, y);
      if (!was_down) ESP_LOGI(kTag, "touch at %u, %u", x, y);
    }
    was_down = down;

    const int64_t now = esp_timer_get_time();
    if (now - last_report >= 2000000) {
      const uint32_t count = panel::refresh_count();
      const double hz = (count - last_count) * 1e6 / (now - last_report);
      char status[40];
      std::snprintf(status, sizeof(status), "CLOCK %2d MHZ  REFRESH %4.1f HZ ", mhz, hz);
      for (char *c = status; *c; c++)
        if (*c >= 'a' && *c <= 'z') *c -= 32;
      test_screen::text(pixels, 20, 410, 2, status, 0xFFFF, 0);
      ESP_LOGI(kTag, "%s", status);
      last_report = now;
      last_count = count;
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
