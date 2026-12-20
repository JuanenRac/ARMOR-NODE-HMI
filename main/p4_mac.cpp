// ARMOR-NODE-HMI - the identity of a chip with no radio of its own: where the ESP32-P4 has no MAC address of the kind asked for (the Wi-Fi ones: the radio is the ESP32-C6), the
// factory address of the chip itself is given, so that each panel keeps its own identifier and set-up code. Linked in place of esp_read_mac (--wrap, main/CMakeLists.txt).
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include "esp_mac.h"

extern "C" esp_err_t __real_esp_read_mac(uint8_t* mac, esp_mac_type_t type);

extern "C" esp_err_t __wrap_esp_read_mac(uint8_t* mac, esp_mac_type_t type) {
  const esp_err_t error = __real_esp_read_mac(mac, type);
  return error == ESP_OK ? error : esp_efuse_mac_get_default(mac);
}
