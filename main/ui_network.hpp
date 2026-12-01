// ARMOR-NODE-HMI - the network page of the screen: sign in, Wi-Fi search, automatic or fixed address, with a keyboard on the screen. It works with no network at all.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D). GPL-3.0-or-later.
#pragma once
#include <functional>
#include <string>

#include "lvgl.h"

namespace armor::ui_network {

struct Look {
  std::string language;
  const lv_font_t* small = nullptr;    // the fonts of the language
  const lv_font_t* normal = nullptr;
  const lv_font_t* typed = nullptr;    // for what is typed and for the names of the networks: the Latin font
};

// Opens the page on `page` (a hidden object that covers the screen). `ask_password`: an administrator of this panel signs in first. `restart` restarts the panel after a save that needs it.
// Call with the screen's lock held (from an event or a timer of LVGL).
void open(lv_obj_t* page, const Look& look, bool ask_password, std::function<void()> restart);
// Closes it at once and forgets what was typed. Never from an event of a widget of the page.
void close();
bool is_open();

}  // namespace armor::ui_network
