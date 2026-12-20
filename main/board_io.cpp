// ARMOR-NODE-HMI - see board_io.hpp. The bus and the backlight are the ones of components/p4_board; the amplifier is a pin of its own.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include "board_io.hpp"

#include "driver/gpio.h"
#include "esp_log.h"
#include "p4_board.h"
#include "core/board_s3.hpp"

namespace armor::boardio {
namespace {
constexpr char kTag[] = "armor-board";
}  // namespace

bool init() {
  if (board_i2c_bus() != nullptr) return true;
  board_backlight(0);
  gpio_config_t amplifier{};
  amplifier.pin_bit_mask = 1ULL << P4_PIN_AMPLIFIER;
  amplifier.mode = GPIO_MODE_OUTPUT;
  gpio_config(&amplifier);
  set_amplifier(false);
  char found[128];
  const esp_err_t error = board_i2c_start(found, sizeof found);
  if (error != ESP_OK) {
    ESP_LOGE(kTag, "the I2C bus could not be started: %s", esp_err_to_name(error));
    return false;
  }
  ESP_LOGI(kTag, "I2C devices: %s", found);
  return true;
}

i2c_master_bus_handle_t bus() { return board_i2c_bus(); }

void set_backlight(int percent) {
  if (percent > 0 && percent < 5) percent = 5;
  board_backlight(percent < 0 ? 0 : percent);
}

void set_amplifier(bool on) { gpio_set_level(static_cast<gpio_num_t>(P4_PIN_AMPLIFIER), on ? 1 : 0); }

}  // namespace armor::boardio
