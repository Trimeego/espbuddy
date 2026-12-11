#include "touch.h"

#include <algorithm>
#include <initializer_list>

#include "driver/i2c_master.h"
#include "esp_lcd_touch_gt911.h"
#include "esp_log.h"
#include "panel.h"

namespace touch {
namespace {
constexpr char kTag[] = "touch";
esp_lcd_touch_handle_t handle;
}  // namespace

bool init() {
  i2c_master_bus_config_t bus_config = {};
  bus_config.i2c_port = I2C_NUM_0;
  bus_config.sda_io_num = static_cast<gpio_num_t>(board::kBoard.touch.sda);
  bus_config.scl_io_num = static_cast<gpio_num_t>(board::kBoard.touch.scl);
  bus_config.clk_source = I2C_CLK_SRC_DEFAULT;
  bus_config.glitch_ignore_cnt = 7;
  bus_config.flags.enable_internal_pullup = true;
  i2c_master_bus_handle_t bus;
  if (esp_err_t err = i2c_new_master_bus(&bus_config, &bus); err != ESP_OK) {
    ESP_LOGE(kTag, "I2C bus: %s", esp_err_to_name(err));
    return false;
  }

  uint32_t address = 0;
  for (uint32_t candidate : {0x5D, 0x14}) {
    if (i2c_master_probe(bus, candidate, 100) == ESP_OK) {
      address = candidate;
      break;
    }
  }
  if (address == 0) {
    ESP_LOGW(kTag, "no touchscreen found");
    return false;
  }
  ESP_LOGI(kTag, "found at 0x%02X", static_cast<unsigned>(address));

  // The component's macro for these values does not compile as C++.
  esp_lcd_panel_io_i2c_config_t io_config = {};
  io_config.dev_addr = address;
  io_config.scl_speed_hz = 400000;
  io_config.control_phase_bytes = 1;
  io_config.lcd_cmd_bits = 16;
  io_config.flags.disable_control_phase = true;
  esp_lcd_panel_io_handle_t io;
  if (esp_err_t err = esp_lcd_new_panel_io_i2c(bus, &io_config, &io); err != ESP_OK) {
    ESP_LOGE(kTag, "I2C device: %s", esp_err_to_name(err));
    return false;
  }

  esp_lcd_touch_config_t config = {};
  config.x_max = panel::kWidth;
  config.y_max = panel::kHeight;
  config.rst_gpio_num = GPIO_NUM_NC;
  config.int_gpio_num = GPIO_NUM_NC;
  if (esp_err_t err = esp_lcd_touch_new_i2c_gt911(io, &config, &handle); err != ESP_OK) {
    ESP_LOGE(kTag, "GT911: %s", esp_err_to_name(err));
    return false;
  }
  return true;
}

bool found() { return handle != nullptr; }

int read(face::Point (&fingers)[2]) {
  if (handle == nullptr || esp_lcd_touch_read_data(handle) != ESP_OK) return 0;
  esp_lcd_touch_point_data_t points[2];
  uint8_t count = 0;
  if (esp_lcd_touch_get_data(handle, points, &count, 2) != ESP_OK) return 0;
  for (int i = 0; i < count; i++) {
    const int x = std::min<int>(points[i].x, panel::kWidth - 1), y = std::min<int>(points[i].y, panel::kHeight - 1);
    fingers[i] = board::kBoard.touch.turned ? face::Point{static_cast<float>(panel::kWidth - 1 - x), static_cast<float>(panel::kHeight - 1 - y)}
                                            : face::Point{static_cast<float>(x), static_cast<float>(y)};
  }
  return count;
}

}  // namespace touch
