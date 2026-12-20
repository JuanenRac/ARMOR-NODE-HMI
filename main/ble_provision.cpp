// ARMOR-NODE-HMI - no Bluetooth set-up in this version: the ESP32-P4 has no radio of its own. The panel is set up from its web page (cable, its own access point) or over the USB
// cable (Improv). The interface is the one the shared firmware of the nodes declares, so that the rest of the program does not change.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include "ble_provision.hpp"

#include "esp_log.h"

namespace armor::ble_provision {

bool start(const config::Settings& settings, bool setup_mode) {
  (void)settings;
  (void)setup_mode;
  ESP_LOGI("armor-ble", "this version has no Bluetooth set-up: use the web page of the panel or Improv over USB");
  return false;
}

bool running() { return false; }

}  // namespace armor::ble_provision
