// A.R.M.O.R. screens - the board: screen, backlight, touch and the I2C bus of the Guition JC1060P470C. Every step answers with an error instead of stopping the program, so that a wrong
// guess about the board still leaves a log and whatever else works.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#pragma once
#include <stddef.h>

#include "driver/i2c_master.h"
#include "esp_err.h"
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

// The MIPI-DSI bus and the JD9165 panel. Draws the colour bars of the interface when the build asks for them.
esp_err_t board_display_start(void);
// 0..100.
void board_backlight(int percent);
// LVGL on the panel that board_display_start made.
esp_err_t board_lvgl_start(lv_display_t** display);
// The I2C bus the touch, the audio codec and the clock share. Writes the addresses that answered, as "0x14 0x18", or "none".
esp_err_t board_i2c_start(char* found, size_t size);
// The bus board_i2c_start made, NULL before.
i2c_master_bus_handle_t board_i2c_bus(void);
// The GT911 on that bus, joined to the screen. `address` gets the one it answered at and `input` (may be NULL) the input device of LVGL.
esp_err_t board_touch_start(lv_display_t* display, int* address, lv_indev_t** input);

#ifdef __cplusplus
}
#endif
