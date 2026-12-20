// ARMOR-NODE-HMI - the battery of the panel: the voltage on the divider of GPIO53, read every few seconds, and the charge estimated from it (core/battery_level.hpp). The board's charger
// (IP5306) has no gauge and is not wired to the processor, so whether it is charging cannot be told and is not said. Off by default (setting power.enabled). NOT VERIFIED ON A BOARD.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#pragma once
#include "core/hmi_config.hpp"

namespace armor::power_watch {

// What the screen shows of the battery.
struct View {
  bool have = false;   // there is a battery and it has been read
  bool low = false;
  int percent = 0;
  int millivolts = 0;
};

// Starts the task that reads it; it reads the settings at every turn, so the option can be changed while the panel runs.
void start();

View view();

}  // namespace armor::power_watch
