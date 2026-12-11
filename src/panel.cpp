#include "panel.h"

#include <atomic>

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_attr.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_rgb.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace panel {
namespace {

const board::Description &kBoard = board::kBoard;
const gpio_num_t kBacklight = static_cast<gpio_num_t>(kBoard.backlight);

esp_lcd_panel_handle_t handle;
void *buffers[kBuffers];
std::atomic<uint32_t> refreshes{0};
TaskHandle_t waiting_task;

// Runs when the driver has read a whole frame and picks the buffer for the next one.
IRAM_ATTR bool on_frame_read(esp_lcd_panel_handle_t, const esp_lcd_rgb_panel_event_data_t *, void *) {
  refreshes.fetch_add(1, std::memory_order_relaxed);
  BaseType_t woken = pdFALSE;
  if (waiting_task) vTaskNotifyGiveFromISR(waiting_task, &woken);
  return woken == pdTRUE;
}

}  // namespace

// Full duty is bright, unless the board's backlight is inverted.
uint32_t duty(int percent) {
  const uint32_t on = percent * 1024 / 100;
  return kBoard.backlight_inverted ? 1024 - on : on;
}

void init() {
  gpio_hold_dis(kBacklight);  // after a doze
  ledc_timer_config_t timer = {};
  timer.speed_mode = LEDC_LOW_SPEED_MODE;
  timer.duty_resolution = LEDC_TIMER_10_BIT;
  timer.freq_hz = 1000;
  ESP_ERROR_CHECK(ledc_timer_config(&timer));
  ledc_channel_config_t light = {};
  light.gpio_num = kBacklight;
  light.speed_mode = LEDC_LOW_SPEED_MODE;
  light.duty = duty(0);
  ESP_ERROR_CHECK(ledc_channel_config(&light));  // off until the first picture
  board::start_panel_controller();

  esp_lcd_rgb_panel_config_t config = {};
  config.clk_src = LCD_CLK_SRC_DEFAULT;
  config.data_width = 16;
  config.num_fbs = kBuffers;
  const board::Rgb &rgb = kBoard.rgb;
  config.bounce_buffer_size_px = rgb.bounce_rows * kWidth;
  config.dma_burst_size = 64;
  config.hsync_gpio_num = rgb.hsync;
  config.vsync_gpio_num = rgb.vsync;
  config.de_gpio_num = rgb.de;
  config.pclk_gpio_num = rgb.pclk;
  config.disp_gpio_num = -1;
  for (int i = 0; i < 16; i++) config.data_gpio_nums[i] = rgb.data[i];
  config.timings.pclk_hz = rgb.pclk_hz;
  config.timings.h_res = kWidth;
  config.timings.v_res = kHeight;
  config.timings.hsync_front_porch = rgb.hsync_front_porch;
  config.timings.hsync_pulse_width = rgb.hsync_pulse_width;
  config.timings.hsync_back_porch = rgb.hsync_back_porch;
  config.timings.vsync_front_porch = rgb.vsync_front_porch;
  config.timings.vsync_pulse_width = rgb.vsync_pulse_width;
  config.timings.vsync_back_porch = rgb.vsync_back_porch;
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
  board::sleep_panel_controller();
  ESP_ERROR_CHECK(esp_lcd_panel_del(handle));
  handle = nullptr;
  buffers[0] = buffers[1] = nullptr;
  // The backlight stays off while the chip sleeps lightly, when the dimmer's clock stops.
  const uint32_t dark = kBoard.backlight_inverted ? 1 : 0;
  ledc_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, dark);
  gpio_reset_pin(kBacklight);
  gpio_set_direction(kBacklight, GPIO_MODE_OUTPUT);
  gpio_set_level(kBacklight, dark);
  gpio_hold_en(kBacklight);
}

void set_brightness(int percent) {
  ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty(percent));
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
