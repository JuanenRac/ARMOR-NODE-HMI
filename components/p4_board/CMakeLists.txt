# A.R.M.O.R. screens: the board of the Guition JC1060P470C (ESP32-P4). Copyright (C) 2026 JuanenRac (Electro Hobby 3D). GPL-3.0-or-later.
idf_component_register(SRCS "p4_board.c"
                       INCLUDE_DIRS "include"
                       PRIV_INCLUDE_DIRS "."
                       REQUIRES driver esp_lcd lvgl
                       PRIV_REQUIRES esp_driver_gpio esp_driver_i2c esp_driver_ledc esp_hw_support log freertos)
