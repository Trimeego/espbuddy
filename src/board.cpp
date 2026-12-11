#include "board.h"

#include "esp_log.h"

namespace board {

i2c_master_bus_handle_t i2c_bus() {
  static i2c_master_bus_handle_t bus = [] {
    i2c_master_bus_config_t config = {};
    config.i2c_port = I2C_NUM_0;
    config.sda_io_num = static_cast<gpio_num_t>(kBoard.i2c.sda);
    config.scl_io_num = static_cast<gpio_num_t>(kBoard.i2c.scl);
    config.clk_source = I2C_CLK_SRC_DEFAULT;
    config.glitch_ignore_cnt = 7;
    config.flags.enable_internal_pullup = true;
    i2c_master_bus_handle_t made = nullptr;
    if (esp_err_t err = i2c_new_master_bus(&config, &made); err != ESP_OK) ESP_LOGE("board", "I2C bus: %s", esp_err_to_name(err));
    return made;
  }();
  return bus;
}

}  // namespace board
