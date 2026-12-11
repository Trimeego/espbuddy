#include "board.h"

#ifdef BUDDY_BOARD_S3_LCD_4B

#include <algorithm>
#include <initializer_list>
#include <mutex>

#include "driver/i2s_std.h"
#include "es8311_codec.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// The 4B keeps much of its hardware behind I2C: a TCA9554 expander carries the display controller's 3-wire SPI, the
// reset of the display and touchscreen, and the amplifier's switch; a PCF85063 keeps time; an AXP2101 manages power
// and reads the power key. Pins and the controller's commands come from Waveshare's board package,
// waveshare/esp32_s3_touch_lcd_4b 2.0.0; registers from the chips' datasheets.
namespace board {
namespace {

constexpr char kTag[] = "board";

i2c_master_dev_handle_t add(uint16_t address) {
  i2c_master_bus_handle_t bus = i2c_bus();
  if (!bus || i2c_master_probe(bus, address, 100) != ESP_OK) return nullptr;
  i2c_device_config_t config = {};
  config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
  config.device_address = address;
  config.scl_speed_hz = 400000;
  i2c_master_dev_handle_t device = nullptr;
  i2c_master_bus_add_device(bus, &config, &device);
  return device;
}

bool write(i2c_master_dev_handle_t device, std::initializer_list<uint8_t> bytes) {
  return device && i2c_master_transmit(device, bytes.begin(), bytes.size(), 100) == ESP_OK;
}

bool read(i2c_master_dev_handle_t device, uint8_t reg, uint8_t *out, size_t size) {
  return device && i2c_master_transmit_receive(device, &reg, 1, out, size, 100) == ESP_OK;
}

// The expander: register 1 holds the outputs' levels, register 3 which pins are inputs. The display's set-up and the
// speaker's amplifier share its outputs from different tasks, so each change holds `pins` throughout.
i2c_master_dev_handle_t expander, clock_chip, power_chip;
uint8_t levels = 0xFF, inputs = 0xFF;
std::recursive_mutex pins;
enum Pin : uint8_t { kCs = 1 << 0, kSda = 1 << 1, kScl = 1 << 2, kAmplifier = 1 << 3, kReset = 1 << 5, kTouchInt = 1 << 6 };

void set(uint8_t which, bool high) {
  std::lock_guard hold(pins);
  levels = high ? (levels | which) : (levels & ~which);
  write(expander, {0x01, levels});
}

void make_outputs(uint8_t which, bool output) {
  inputs = output ? (inputs & ~which) : (inputs | which);
  write(expander, {0x03, inputs});
}

// The controller takes 9-bit words, a command/data bit then 8 bits, sampled as the clock rises. Each edge is one
// I2C write to the expander, so the set-up takes about a second.
void write_word(bool is_data, uint8_t value) {
  const uint16_t word = (is_data ? 0x100 : 0) | value;
  set(kCs, false);
  for (int bit = 8; bit >= 0; bit--) {
    const uint8_t data = ((word >> bit) & 1) ? kSda : 0;
    levels = (levels & ~(kScl | kSda)) | data;
    write(expander, {0x01, levels});
    levels |= kScl;
    write(expander, {0x01, levels});
  }
  levels &= ~kScl;
  set(kCs, true);
}

void command(std::initializer_list<uint8_t> bytes, int delay_ms = 0) {
  std::unique_lock hold(pins);
  bool is_data = false;
  for (uint8_t b : bytes) {
    write_word(is_data, b);
    is_data = true;
  }
  hold.unlock();
  if (delay_ms) vTaskDelay(pdMS_TO_TICKS(delay_ms));
}

uint8_t bcd(uint8_t value) { return static_cast<uint8_t>(((value / 10) << 4) | (value % 10)); }
int from_bcd(uint8_t value) { return (value >> 4) * 10 + (value & 0x0F); }

// Days from 1970-01-01 to a date, without the time zone mktime() would apply.
int64_t days_from_civil(int y, int m, int d) {
  y -= m <= 2;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const int64_t yoe = y - era * 400;
  const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

// The speaker: the ES8311 codec, fed over I2S, and an amplifier switched by the expander.
constexpr gpio_num_t kMclk = GPIO_NUM_5, kBclk = GPIO_NUM_16, kWs = GPIO_NUM_7, kDout = GPIO_NUM_6;
esp_codec_dev_handle_t speaker;
esp_codec_dev_sample_info_t format;
bool speaker_open;  // only the speaker task opens and closes it
int volume = 85;  // the owner's ear on the 4B's own speaker: 85 for everyday sounds, 100 for emphasis
SpeakerReport report;

}  // namespace

void start() {
  expander = add(0x20);
  clock_chip = add(0x51);
  power_chip = add(0x34);
  ESP_LOGI(kTag, "expander %s, clock %s, power chip %s", expander ? "found" : "missing", clock_chip ? "found" : "missing",
           power_chip ? "found" : "missing");
  if (expander) {
    // The amplifier stays off until there is sound; the controller's lines idle with the clock low.
    levels = static_cast<uint8_t>(~(kAmplifier | kScl | kTouchInt));
    write(expander, {0x01, levels});
    make_outputs(kCs | kSda | kScl | kAmplifier | kReset | kTouchInt, true);
    // Resets the display and touchscreen together, with the touchscreen's interrupt line low so that it answers at 0x5D.
    vTaskDelay(pdMS_TO_TICKS(20));
    set(kReset, false);
    vTaskDelay(pdMS_TO_TICKS(20));
    set(kReset, true);
    vTaskDelay(pdMS_TO_TICKS(120));
    make_outputs(kTouchInt, false);
  }
  if (power_chip) {
    // The power key's short and long presses (interrupt enable 2, bits 3 and 2), from a clean slate.
    uint8_t enabled = 0;
    if (read(power_chip, 0x41, &enabled, 1)) write(power_chip, {0x41, static_cast<uint8_t>(enabled | 0x0C)});
    write(power_chip, {0x49, 0x0C});
  }
}

void start_panel_controller() {
  if (!expander) {
    ESP_LOGE(kTag, "no expander: the display can't be set up");
    return;
  }
  command({0x11}, 120);  // out of sleep
  command({0xFF, 0x77, 0x01, 0x00, 0x00, 0x10});
  command({0xC0, 0x3B, 0x00});
  command({0xC1, 0x0D, 0x02});
  command({0xC2, 0x21, 0x08});
  command({0xCD, 0x08});
  command({0xC7, 0x04});  // source direction reversed: with ML below, the picture turns 180 degrees
  command({0xB0, 0x00, 0x11, 0x18, 0x0E, 0x11, 0x06, 0x07, 0x08, 0x07, 0x22, 0x04, 0x12, 0x0F, 0xAA, 0x31, 0x18});
  command({0xB1, 0x00, 0x11, 0x19, 0x0E, 0x12, 0x07, 0x08, 0x08, 0x08, 0x22, 0x04, 0x11, 0x11, 0xA9, 0x32, 0x18});
  command({0xFF, 0x77, 0x01, 0x00, 0x00, 0x11});
  command({0xB0, 0x60});
  command({0xB1, 0x30});
  command({0xB2, 0x87});
  command({0xB3, 0x80});
  command({0xB5, 0x49});
  command({0xB7, 0x85});
  command({0xB8, 0x21});
  command({0xC1, 0x78});
  command({0xC2, 0x78}, 20);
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
  command({0xFF, 0x77, 0x01, 0x00, 0x00, 0x00});
  command({0x36, 0x10});  // ML: lines in reverse order
  command({0x3A, 0x66});
  command({0x21}, 120);  // colours inverted, as this panel needs
  command({0x29});       // display on
}

void sleep_panel_controller() {
  if (!expander) return;
  command({0x28});  // display off
  command({0x10}, 120);  // sleep
}

std::optional<std::time_t> read_clock() {
  uint8_t r[7];
  // Seconds' top bit: the oscillator stopped, so the time is lost.
  if (!read(clock_chip, 0x04, r, sizeof r) || (r[0] & 0x80)) return {};
  const int year = 2000 + from_bcd(r[6]), month = from_bcd(r[5] & 0x1F), day = from_bcd(r[3] & 0x3F);
  if (year < 2024 || month < 1 || month > 12 || day < 1 || day > 31) return {};
  return static_cast<std::time_t>(days_from_civil(year, month, day) * 86400 + from_bcd(r[2] & 0x3F) * 3600 +
                                  from_bcd(r[1] & 0x7F) * 60 + from_bcd(r[0] & 0x7F));
}

void set_clock(std::time_t now) {
  std::tm t;
  gmtime_r(&now, &t);
  write(clock_chip, {0x04, bcd(t.tm_sec), bcd(t.tm_min), bcd(t.tm_hour), bcd(t.tm_mday), static_cast<uint8_t>(t.tm_wday),
                     bcd(t.tm_mon + 1), bcd(t.tm_year % 100)});
}

Press read_power_key() {
  uint8_t status = 0;
  if (!read(power_chip, 0x49, &status, 1) || !(status & 0x0C)) return Press::none;
  write(power_chip, {0x49, static_cast<uint8_t>(status & 0x0C)});  // cleared by writing ones
  return (status & 0x04) ? Press::long_press : Press::short_press;
}

void power_off() {
  uint8_t config = 0;
  if (read(power_chip, 0x10, &config, 1)) write(power_chip, {0x10, static_cast<uint8_t>(config | 0x01)});
}

bool start_speaker(int rate) {
  if (speaker) return true;
  if (!expander) return false;
  // Few, short DMA buffers: they live in internal memory, which is scarce. 4 x 240 samples is 60 ms of sound.
  i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  channel.dma_desc_num = 4;
  channel.dma_frame_num = 240;
  channel.auto_clear = true;  // silence, not the last buffer again, when nothing is sent
  i2s_chan_handle_t tx = nullptr;
  if (esp_err_t err = i2s_new_channel(&channel, &tx, nullptr); err != ESP_OK) {
    ESP_LOGE(kTag, "speaker: I2S: %s", esp_err_to_name(err));
    return false;
  }
  i2s_std_config_t config = {
      .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(static_cast<uint32_t>(rate)),
      .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
      .gpio_cfg = {.mclk = kMclk, .bclk = kBclk, .ws = kWs, .dout = kDout, .din = GPIO_NUM_NC},
  };
  i2s_channel_init_std_mode(tx, &config);

  audio_codec_i2s_cfg_t i2s = {};
  i2s.port = I2S_NUM_0;
  i2s.tx_handle = tx;
  audio_codec_i2c_cfg_t i2c = {};
  i2c.port = I2C_NUM_0;
  i2c.addr = ES8311_CODEC_DEFAULT_ADDR;
  i2c.bus_handle = i2c_bus();
  es8311_codec_cfg_t es8311 = {};
  es8311.ctrl_if = audio_codec_new_i2c_ctrl(&i2c);
  es8311.gpio_if = audio_codec_new_gpio();
  es8311.codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC;
  es8311.pa_pin = GPIO_NUM_NC;  // the amplifier is on the expander, switched here
  es8311.use_mclk = true;
  es8311.hw_gain = {.pa_voltage = 5.0, .codec_dac_voltage = 3.3};
  esp_codec_dev_cfg_t device = {};
  device.dev_type = ESP_CODEC_DEV_TYPE_OUT;
  device.codec_if = es8311_codec_new(&es8311);
  device.data_if = audio_codec_new_i2s_data(&i2s);
  if (device.codec_if) speaker = esp_codec_dev_new(&device);
  // Closing stops only the I2S channel, not the codec: the ES8311 put to sleep by a close comes back silent (its clock
  // set-up isn't restored), and the amplifier being off is what keeps it quiet between sounds.
  if (speaker) esp_codec_set_disable_when_closed(speaker, false);
  format = {};
  format.bits_per_sample = 16;
  format.channel = 1;
  format.sample_rate = static_cast<uint32_t>(rate);
  // Opened once here to see that the codec answers; closed between sounds, since an open I2S channel keeps the chip
  // out of light sleep.
  if (!speaker || esp_codec_dev_open(speaker, &format) != ESP_CODEC_DEV_OK) {
    ESP_LOGE(kTag, "speaker: the ES8311 doesn't answer");
    speaker = nullptr;
    return false;
  }
  esp_codec_dev_close(speaker);
  ESP_LOGI(kTag, "speaker ready, %d Hz", rate);
  return true;
}

void play(const int16_t *samples, size_t count) {
  if (!speaker) return;
  if (!speaker_open) {
    if (const int err = esp_codec_dev_open(speaker, &format); err != ESP_CODEC_DEV_OK) {
      report.open_failures++;
      report.last_error = err;
      return;
    }
    report.opened++;
    esp_codec_dev_set_out_vol(speaker, volume);
    speaker_open = true;
    set(kAmplifier, true);  // after the codec is up, so it doesn't pop
    // 60 ms of silence first: the amplifier takes a moment to come up, and would swallow the start of the sound.
    static const int16_t kSilence[240] = {};
    for (int i = 0; i < 4; i++) esp_codec_dev_write(speaker, const_cast<int16_t *>(kSilence), sizeof kSilence);
  }
  const int err = esp_codec_dev_write(speaker, const_cast<int16_t *>(samples), static_cast<int>(count * sizeof *samples));
  report.writes++;
  if (err != ESP_CODEC_DEV_OK) report.write_failures++, report.last_error = err;
}

SpeakerReport speaker_report() { return report; }

void quiet() {
  if (!speaker_open) return;
  set(kAmplifier, false);
  esp_codec_dev_close(speaker);
  speaker_open = false;
}

void set_volume(int percent) {
  volume = std::clamp(percent, 0, 100);
  if (speaker_open) esp_codec_dev_set_out_vol(speaker, volume);
}

}  // namespace board

#endif
