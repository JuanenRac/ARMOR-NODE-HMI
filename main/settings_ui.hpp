// ARMOR-NODE-HMI - the Settings menu of the screen (main/settings_ui.cpp): its PIN, and the settings by section.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#pragma once
#include <functional>

#include "lvgl.h"
#include "ui_network.hpp"

namespace armor::settings_ui {

struct Host {
  ui_network::Look look;
  lv_obj_t* network_page = nullptr;            // the page of main/ui_network.cpp, opened over this one
  std::function<void()> restart;               // restarts the panel after a save that needs it
  std::function<void()> about;                 // opens the About page (over this one)
  std::function<void()> install_started;       // an install was asked for: the screen covers itself and restarts when it is done
};

// Opens it on `page` (a hidden object that covers the screen): the PIN first unless a session is open. Call with the screen's lock held.
void open(lv_obj_t* page, Host host);
// Closes it at once and forgets what was typed. Never from an event of a widget of the page.
void close();
bool is_open();

}  // namespace armor::settings_ui
