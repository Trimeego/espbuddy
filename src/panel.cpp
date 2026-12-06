#include "panel.h"

#include <atomic>
#include <initializer_list>

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_attr.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_rgb.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace panel {
namespace {

constexpr gpio_num_t kSpiCs = GPIO_NUM_39, kSpiClk = GPIO_NUM_48, kSpiData = GPIO_NUM_47;
constexpr gpio_num_t kBacklight = GPIO_NUM_38;

esp_lcd_panel_handle_t handle;
void *buffers[kBuffers];
std::atomic<uint32_t> refreshes{0};
TaskHandle_t waiting_task;

// The panel takes 9-bit words at startup only: a command/data bit, then 8 bits.
void write_word(bool is_data, uint8_t value) {
  const uint16_t word = (is_data ? 0x100 : 0) | value;
  gpio_set_level(kSpiCs, 0);
  for (int bit = 8; bit >= 0; bit--) {
    gpio_set_level(kSpiClk, 0);
    gpio_set_level(kSpiData, (word >> bit) & 1);
    esp_rom_delay_us(1);
    gpio_set_level(kSpiClk, 1);
    esp_rom_delay_us(1);
  }
  gpio_set_level(kSpiCs, 1);
}

void command(std::initializer_list<uint8_t> bytes) {
  bool is_data = false;
  for (uint8_t b : bytes) {
    write_word(is_data, b);
    is_data = true;
  }
}

// Register values from ESPHome's ST7701S and GUITION-4848S040 models (MIT, see THIRD_PARTY.md).
void start_controller() {
  gpio_config_t pins = {};
  pins.pin_bit_mask = (1ULL << kSpiCs) | (1ULL << kSpiClk) | (1ULL << kSpiData);
  pins.mode = GPIO_MODE_OUTPUT;
  ESP_ERROR_CHECK(gpio_config(&pins));
  gpio_set_level(kSpiCs, 1);
  gpio_set_level(kSpiClk, 1);

  command({0x01});  // software reset
  vTaskDelay(pdMS_TO_TICKS(120));
  command({0xFF, 0x77, 0x01, 0x00, 0x00, 0x10});
  command({0xC0, 0x3B, 0x00});
  command({0xC1, 0x0D, 0x02});
  command({0xC2, 0x31, 0x05});
  command({0xB0, 0x00, 0x11, 0x18, 0x0E, 0x11, 0x06, 0x07, 0x08, 0x07, 0x22, 0x04, 0x12, 0x0F, 0xAA, 0x31, 0x18});
  command({0xB1, 0x00, 0x11, 0x19, 0x0E, 0x12, 0x07, 0x08, 0x08, 0x08, 0x22, 0x04, 0x11, 0x11, 0xA9, 0x32, 0x18});
  command({0xFF, 0x77, 0x01, 0x00, 0x00, 0x11});
  command({0xB0, 0x60});
  command({0xB1, 0x32});
  command({0xB2, 0x07});
  command({0xB3, 0x80});
  command({0xB5, 0x49});
  command({0xB7, 0x85});
  command({0xB8, 0x21});
  command({0xC1, 0x78});
  command({0xC2, 0x78});
  command({0xE0, 0x00, 0x1B, 0x02});
  command({0xE1, 0x08, 0xA0, 0x00, 0x00, 0x07, 0xA0, 0x00, 0x00, 0x00, 0x44, 0x44});
  command({0xE2, 0x11, 0x11, 0x44, 0x44, 0xED, 0xA0, 0x00, 0x00, 0xEC, 0xA0, 0x00, 0x00});
  command({0xE3, 0x00, 0x00, 0x11, 0x11});
  command({0xE4, 0x44, 0x44});
  command({0xE5, 0x0A, 0xE9, 0xD8, 0xA0, 0x0C, 0xEB, 0xD8, 0xA0, 0x0E, 0xED, 0xD8, 0xA0, 0x10, 0xEF, 0xD8, 0xA0});
  command({0xE6, 0x00, 0x00, 0x11, 0x11});
  command({0xE7, 0x44, 0x44});
  command({0xE8, 0x09, 0xE8, 0xD8, 0xA0, 0x0B, 0xEA, 0xD8, 0xA0, 0x0D, 0xEC, 0xD8, 0xA0, 0x0F, 0xEE, 0xD8, 0xA0});
  command({0xEB, 0x02, 0x00, 0xE4, 0xE4, 0x88, 0x00, 0x40});
  command({0xEC, 0x3C, 0x00});
  command({0xED, 0xAB, 0x89, 0x76, 0x54, 0x02, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x20, 0x45, 0x67, 0x98, 0xBA});
  command({0xFF, 0x77, 0x01, 0x00, 0x00, 0x13});
  command({0xE5, 0xE4});
  command({0xFF, 0x77, 0x01, 0x00, 0x00, 0x10});
  command({0xCD, 0x00});
  command({0x3A, 0x66});  // 18-bit pixel format over the 16 connected lines
  command({0x36, 0x10});  // refresh bottom to top, with 0xC7: turned 180 degrees
  command({0xC7, 0x04});
  command({0x20});  // normal colors
  vTaskDelay(pdMS_TO_TICKS(120));
  command({0x11});  // wake
  vTaskDelay(pdMS_TO_TICKS(120));
  command({0x29});  // display on
  vTaskDelay(pdMS_TO_TICKS(20));
}

// Runs when the driver has read a whole frame and picks the buffer for the next one.
IRAM_ATTR bool on_frame_read(esp_lcd_panel_handle_t, const esp_lcd_rgb_panel_event_data_t *, void *) {
  refreshes.fetch_add(1, std::memory_order_relaxed);
  BaseType_t woken = pdFALSE;
  if (waiting_task) vTaskNotifyGiveFromISR(waiting_task, &woken);
  return woken == pdTRUE;
}

}  // namespace

void init(uint32_t pclk_hz) {
  gpio_hold_dis(kBacklight);  // after a doze
  ledc_timer_config_t timer = {};
  timer.speed_mode = LEDC_LOW_SPEED_MODE;
  timer.duty_resolution = LEDC_TIMER_10_BIT;
  timer.freq_hz = 1000;
  ESP_ERROR_CHECK(ledc_timer_config(&timer));
  ledc_channel_config_t light = {};
  light.gpio_num = kBacklight;
  light.speed_mode = LEDC_LOW_SPEED_MODE;
  ESP_ERROR_CHECK(ledc_channel_config(&light));  // off until the first picture
  start_controller();

  esp_lcd_rgb_panel_config_t config = {};
  config.clk_src = LCD_CLK_SRC_DEFAULT;
  config.data_width = 16;
  config.num_fbs = kBuffers;
  config.bounce_buffer_size_px = 20 * kWidth;
  config.dma_burst_size = 64;
  config.hsync_gpio_num = 16;
  config.vsync_gpio_num = 17;
  config.de_gpio_num = 18;
  config.pclk_gpio_num = 21;
  config.disp_gpio_num = -1;
  constexpr int kData[16] = {4,  5,  6, 7, 15,         // blue, lowest bit first
                             8,  20, 3, 46, 9, 10,     // green
                             11, 12, 13, 14, 0};       // red
  for (int i = 0; i < 16; i++) config.data_gpio_nums[i] = kData[i];
  config.timings.pclk_hz = pclk_hz;
  config.timings.h_res = kWidth;
  config.timings.v_res = kHeight;
  config.timings.hsync_front_porch = 10;
  config.timings.hsync_pulse_width = 8;
  config.timings.hsync_back_porch = 20;
  config.timings.vsync_front_porch = 10;
  config.timings.vsync_pulse_width = 8;
  config.timings.vsync_back_porch = 10;
  config.flags.fb_in_psram = true;
  ESP_ERROR_CHECK(esp_lcd_new_rgb_panel(&config, &handle));

  esp_lcd_rgb_panel_event_callbacks_t callbacks = {};
  callbacks.on_frame_buf_complete = on_frame_read;
  ESP_ERROR_CHECK(esp_lcd_rgb_panel_register_event_callbacks(handle, &callbacks, nullptr));
  ESP_ERROR_CHECK(esp_lcd_panel_reset(handle));
  ESP_ERROR_CHECK(esp_lcd_panel_init(handle));
  ESP_ERROR_CHECK(esp_lcd_rgb_panel_get_frame_buffer(handle, kBuffers, &buffers[0], &buffers[1]));
}

void stop() {
  set_brightness(0);
  command({0x28});  // display off
  command({0x10});  // sleep
  vTaskDelay(pdMS_TO_TICKS(120));
  ESP_ERROR_CHECK(esp_lcd_panel_del(handle));
  handle = nullptr;
  buffers[0] = buffers[1] = nullptr;
  // The backlight stays off while the chip sleeps lightly, when the dimmer's clock stops.
  ledc_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0);
  gpio_reset_pin(kBacklight);
  gpio_set_direction(kBacklight, GPIO_MODE_OUTPUT);
  gpio_set_level(kBacklight, 0);
  gpio_hold_en(kBacklight);
}

void set_brightness(int percent) {
  ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, percent * 1024 / 100);
  ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

uint16_t *buffer(int index) { return static_cast<uint16_t *>(buffers[index]); }

void show(int index, int refreshes_apart) {
  static uint32_t last = 0;
  waiting_task = xTaskGetCurrentTaskHandle();
  const uint32_t requested = refresh_count();
  ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(handle, 0, 0, kWidth, kHeight, buffers[index]));
  while (refresh_count() == requested || refresh_count() - last < static_cast<uint32_t>(refreshes_apart))
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(100));
  last = refresh_count();
}

void set_pixel_clock(uint32_t pclk_hz) { ESP_ERROR_CHECK(esp_lcd_rgb_panel_set_pclk(handle, pclk_hz)); }

uint32_t refresh_count() { return refreshes.load(std::memory_order_relaxed); }

}  // namespace panel
