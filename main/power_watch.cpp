// ARMOR-NODE-HMI - the battery of the panel (see power_watch.hpp). The Guition JC1060P470C has a charger (IP5306) with no gauge the program can ask, so nothing is read: the
// settings of the battery are kept and nothing is drawn. The rules of core/power_gauge.hpp stay tested for a board that has a gauge.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D). GPL-3.0-or-later.
#include "power_watch.hpp"

#include "esp_log.h"

namespace armor::power_watch {

bool start(const config::Settings& settings) {
  if (settings.power.enabled) ESP_LOGW("armor-power", "this board has no battery gauge: the battery is not read");
  return false;
}

View view() { return View{}; }

}  // namespace armor::power_watch
