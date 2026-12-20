// ARMOR-NODE-HMI - the small things of the board that are not the screen itself: the I2C bus, the backlight and the speaker's amplifier.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#pragma once

#include "driver/i2c_master.h"

namespace armor::boardio {

// Starts the I2C bus (SDA 7, SCL 8) and leaves the backlight and the amplifier off. False when the bus could not be started.
bool init();

// The bus the touch controller, the audio codec and the clock share (nullptr before init()).
i2c_master_bus_handle_t bus();

// 0 switches the backlight off; 1..100 is the brightness (never below 5 %).
void set_backlight(int percent);

// The speaker's power amplifier: on only while there is something to play (it hisses when left on).
void set_amplifier(bool on);

}  // namespace armor::boardio
