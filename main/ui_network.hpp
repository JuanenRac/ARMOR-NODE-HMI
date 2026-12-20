// ARMOR-NODE-HMI - the pages of the screen that need a keyboard: the network (sign in, Wi-Fi search, automatic or fixed address), the web access and the first account. They work with no network.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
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

// What the page is for: the network, the web access (its two switches, addresses and certificate; always asks for an administrator) or the first account of a panel that has none.
enum class Purpose { kNetwork, kWeb, kAccount, kAdmin };

// Opens the page on `page` (a hidden object that covers the screen). `ask_password`: an administrator of this panel signs in first. `restart` restarts the panel after a save that needs it.
// Call with the screen's lock held (from an event or a timer of LVGL).
// Purpose::kAdmin only signs an administrator in: `signed_in` is then called and the page closes (it is how the settings PIN is first made, or made again).
void open(lv_obj_t* page, const Look& look, bool ask_password, std::function<void()> restart, Purpose purpose = Purpose::kNetwork, std::function<void()> signed_in = {});
// Closes it at once and forgets what was typed. Never from an event of a widget of the page.
void close();
bool is_open();

}  // namespace armor::ui_network
