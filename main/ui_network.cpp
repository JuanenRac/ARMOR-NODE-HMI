// ARMOR-NODE-HMI - the network page of the screen, drawn with LVGL 9 (1024x600). The rules of the form are core/screen_net.hpp's and the work is main/screen_net.cpp's.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
//
//   +------------------------------------------------------------------------------+
//   | Network settings                                   [ Back ] [ Save ]         |
//   | Now: 192.168.1.50  gateway 192.168.1.1                                       |
//   | [ Cable ] [ Wi-Fi ]                 [ Automatic (DHCP) ] [ Fixed address ]   |
//   | name      [..........] [Search]     address  [...............]               |
//   | password  [.................]       mask, gateway, DNS ...                   |
//   |                        the keyboard, when a field is touched                 |
//   +------------------------------------------------------------------------------+
//
// A button of the page never rebuilds or removes it from inside its own event: it asks, and the page's timer does it.
#include "ui_network.hpp"

#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

#include "core/screen_net.hpp"
#include "core/screen_text.hpp"
#include "display.hpp"
#include "screen_net.hpp"

namespace armor::ui_network {
namespace {
constexpr std::uint32_t kBackground = 0x07111e, kPanel = 0x101d30, kBorder = 0x294965, kText = 0xedf7ff, kMuted = 0x91a8bd, kCyan = 0x38d4e6, kGreen = 0x43db9b, kAmber = 0xf3ba55, kDark = 0x06121c;
constexpr int kWidth = 1024, kKeyboardHeight = 260;

enum class View { kNone, kSignIn, kForm, kWeb, kAccount };

struct Page {
  lv_obj_t* root = nullptr;
  lv_timer_t* timer = nullptr;
  Look look;
  std::function<void()> restart;
  std::function<void()> signed_in;
  Purpose purpose = Purpose::kNetwork;
  View shown = View::kNone;
  std::string web_shown;   // what the Web page last drew: it is built again when that changes
  View next = View::kNone;
  bool close_asked = false;
  screennet::Form form;
  screennet::Stored stored;
  std::string now_ip, now_gateway;
  std::string user = "admin";
  screen_net::Job asked = screen_net::Job::kNone;
  std::uint32_t seen = 0;
  lv_obj_t *keyboard = nullptr, *message = nullptr, *networks = nullptr, *focused = nullptr;
  lv_obj_t *user_field = nullptr, *password_field = nullptr, *ssid_field = nullptr, *address_field = nullptr, *netmask_field = nullptr, *gateway_field = nullptr, *dns_field = nullptr;
  std::vector<std::string> found;
};
Page g_page;

std::string text_of(std::string_view key) { return std::string(screen::text(g_page.look.language, key)); }

lv_obj_t* label(lv_obj_t* parent, int x, int y, int width, const std::string& text, const lv_font_t* font, std::uint32_t colour) {
  lv_obj_t* object = lv_label_create(parent);
  lv_obj_set_pos(object, x, y);
  lv_obj_set_width(object, width);
  lv_label_set_long_mode(object, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_font(object, font, 0);
  lv_obj_set_style_text_color(object, lv_color_hex(colour), 0);
  lv_label_set_text(object, text.c_str());
  return object;
}

lv_obj_t* button(lv_obj_t* parent, int x, int y, int w, int h, std::uint32_t colour, std::uint32_t ink, const std::string& text, const lv_font_t* font, lv_event_cb_t callback, std::intptr_t data = 0) {
  lv_obj_t* object = lv_button_create(parent);
  lv_obj_set_pos(object, x, y);
  lv_obj_set_size(object, w, h);
  lv_obj_set_style_bg_color(object, lv_color_hex(colour), 0);
  lv_obj_set_style_radius(object, 10, 0);
  lv_obj_set_style_shadow_width(object, 0, 0);
  lv_obj_add_event_cb(object, callback, LV_EVENT_CLICKED, reinterpret_cast<void*>(data));
  lv_obj_t* words = lv_label_create(object);
  lv_obj_set_width(words, w - 12);
  lv_label_set_long_mode(words, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(words, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(words, font, 0);
  lv_obj_set_style_text_color(words, lv_color_hex(ink), 0);
  lv_label_set_text(words, text.c_str());
  lv_obj_center(words);
  return object;
}

void say(const std::string& text, std::uint32_t colour = kAmber) {
  if (g_page.message == nullptr) return;
  lv_obj_set_style_text_color(g_page.message, lv_color_hex(colour), 0);
  lv_label_set_text(g_page.message, text.c_str());
}

void hide_keyboard() {
  if (g_page.keyboard != nullptr) lv_obj_add_flag(g_page.keyboard, LV_OBJ_FLAG_HIDDEN);
  if (g_page.focused != nullptr) lv_obj_remove_state(g_page.focused, LV_STATE_FOCUSED);
  g_page.focused = nullptr;
}

// The keyboard goes to the field: digits and dots for an address, letters for the rest.
void focus(lv_obj_t* field) {
  if (g_page.keyboard == nullptr || field == nullptr) return;
  if (g_page.focused != nullptr) lv_obj_remove_state(g_page.focused, LV_STATE_FOCUSED);
  g_page.focused = field;
  lv_obj_add_state(field, LV_STATE_FOCUSED);
  lv_keyboard_set_mode(g_page.keyboard, lv_obj_get_user_data(field) != nullptr ? LV_KEYBOARD_MODE_NUMBER : LV_KEYBOARD_MODE_TEXT_LOWER);
  lv_keyboard_set_textarea(g_page.keyboard, field);
  lv_obj_remove_flag(g_page.keyboard, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(g_page.keyboard);
}

void on_field(lv_event_t* event) { focus(lv_event_get_target_obj(event)); }

// The eye of a secret field: shows what is being typed and hides it again. A password the node keeps is never in the field.
void on_eye(lv_event_t* event) {
  lv_obj_t* area = static_cast<lv_obj_t*>(lv_event_get_user_data(event));
  const bool hidden = lv_textarea_get_password_mode(area);
  lv_textarea_set_password_mode(area, !hidden);
  lv_label_set_text(lv_obj_get_child(lv_event_get_target_obj(event), 0), hidden ? LV_SYMBOL_EYE_CLOSE : LV_SYMBOL_EYE_OPEN);
}

lv_obj_t* field(int x, int y, int width, const std::string& value, std::uint32_t longest, bool numeric, bool secret) {
  lv_obj_t* object = lv_textarea_create(g_page.root);
  lv_textarea_set_one_line(object, true);
  lv_textarea_set_password_mode(object, secret);
  lv_textarea_set_max_length(object, longest);
  if (numeric) lv_textarea_set_accepted_chars(object, "0123456789.");
  lv_textarea_set_text(object, value.c_str());
  lv_obj_set_pos(object, x, y);
  lv_obj_set_width(object, secret ? width - 62 : width);
  lv_obj_set_style_text_font(object, g_page.look.typed, 0);
  lv_obj_set_style_text_color(object, lv_color_hex(kText), 0);
  lv_obj_set_style_bg_color(object, lv_color_hex(kPanel), 0);
  lv_obj_set_style_border_color(object, lv_color_hex(kBorder), 0);
  lv_obj_set_user_data(object, numeric ? reinterpret_cast<void*>(1) : nullptr);
  lv_obj_add_event_cb(object, on_field, LV_EVENT_CLICKED, nullptr);
  if (secret) {
    lv_obj_t* eye = lv_button_create(g_page.root);
    lv_obj_set_pos(eye, x + width - 56, y);
    lv_obj_set_size(eye, 56, 42);
    lv_obj_set_style_bg_color(eye, lv_color_hex(kBorder), 0);
    lv_obj_set_style_radius(eye, 10, 0);
    lv_obj_set_style_shadow_width(eye, 0, 0);
    lv_obj_add_event_cb(eye, on_eye, LV_EVENT_CLICKED, object);
    lv_obj_t* symbol = lv_label_create(eye);
    lv_obj_set_style_text_font(symbol, &lv_font_montserrat_24, 0);   // the built-in font has the symbol; the screen's own fonts do not
    lv_obj_set_style_text_color(symbol, lv_color_hex(kText), 0);
    lv_label_set_text(symbol, LV_SYMBOL_EYE_OPEN);
    lv_obj_center(symbol);
  }
  return object;
}

// What is in the fields goes into the form, so that building the page again loses nothing.
void keep_typed() {
  const auto read = [](lv_obj_t* object, std::string& out) { if (object != nullptr) out = lv_textarea_get_text(object); };
  read(g_page.user_field, g_page.user);
  read(g_page.ssid_field, g_page.form.ssid);
  if (g_page.ssid_field != nullptr) read(g_page.password_field, g_page.form.password);
  read(g_page.address_field, g_page.form.address);
  read(g_page.netmask_field, g_page.form.netmask);
  read(g_page.gateway_field, g_page.form.gateway);
  read(g_page.dns_field, g_page.form.dns1);
}

// Everything of the page goes, what was typed first.
void clear_widgets() {
  if (g_page.password_field != nullptr) lv_textarea_set_text(g_page.password_field, "");
  g_page.keyboard = g_page.message = g_page.networks = g_page.focused = nullptr;
  g_page.user_field = g_page.password_field = g_page.ssid_field = g_page.address_field = g_page.netmask_field = g_page.gateway_field = g_page.dns_field = nullptr;
  if (g_page.root != nullptr) lv_obj_clean(g_page.root);
}

void submit_sign_in() {
  if (g_page.user_field == nullptr || g_page.password_field == nullptr) return;
  if (!screen_net::sign_in(lv_textarea_get_text(g_page.user_field), lv_textarea_get_text(g_page.password_field))) return;
  g_page.asked = screen_net::Job::kSignIn;
  say(text_of("net_checking"), kMuted);
}

void submit_account() {
  if (g_page.user_field == nullptr || g_page.password_field == nullptr) return;
  if (!screen_net::create_account(lv_textarea_get_text(g_page.user_field), lv_textarea_get_text(g_page.password_field))) return;
  g_page.asked = screen_net::Job::kAccount;
  say(text_of("net_saving"), kMuted);
}
void on_create(lv_event_t*) { submit_account(); }

// The two switches of the Web page: the data of a button is which one (0: the web access, 1: changes from the web); touching it turns it over.
void on_web_switch(lv_event_t* event) {
  const screen_net::Web now = screen_net::web();
  const bool second = lv_event_get_user_data(event) != nullptr;
  if (!screen_net::set_web(second ? now.enabled : !now.enabled, second ? !now.edit : now.edit)) return;
  g_page.asked = screen_net::Job::kWeb;
  say(text_of("net_saving"), kMuted);
}

void on_back(lv_event_t*) { g_page.close_asked = true; }
void on_sign_in(lv_event_t*) { submit_sign_in(); }
void on_keyboard_ready(lv_event_t*) {
  const bool last = g_page.ssid_field == nullptr && g_page.focused == g_page.password_field && g_page.password_field != nullptr;
  const View shown = g_page.shown;
  hide_keyboard();
  if (!last) return;
  if (shown == View::kAccount) submit_account();
  else submit_sign_in();
}
void on_keyboard_cancel(lv_event_t*) { hide_keyboard(); }

void on_connection(lv_event_t* event) {
  keep_typed();
  g_page.form.cable = lv_event_get_user_data(event) != nullptr;
  g_page.next = View::kForm;
}
void on_address_mode(lv_event_t* event) {
  keep_typed();
  g_page.form.dhcp = lv_event_get_user_data(event) != nullptr;
  g_page.next = View::kForm;
}

void on_search(lv_event_t*) {
  hide_keyboard();
  if (!screen_net::search()) return;
  g_page.asked = screen_net::Job::kSearch;
  say(text_of("net_searching"), kMuted);
}

void close_networks() {
  if (g_page.networks != nullptr) lv_obj_delete_async(g_page.networks);
  g_page.networks = nullptr;
}
void on_networks_close(lv_event_t*) { close_networks(); }
void on_network(lv_event_t* event) {
  const std::size_t index = static_cast<std::size_t>(reinterpret_cast<std::intptr_t>(lv_event_get_user_data(event)));
  if (index >= g_page.found.size() || g_page.ssid_field == nullptr) return;
  lv_textarea_set_text(g_page.ssid_field, g_page.found[index].c_str());
  lv_textarea_set_text(g_page.password_field, "");
  close_networks();
  focus(g_page.password_field);
}

void on_save(lv_event_t*) {
  hide_keyboard();
  keep_typed();
  const char* wrong = screennet::problem(g_page.form);
  if (wrong[0] != '\0') {
    say(text_of(wrong));
    return;
  }
  if (!screen_net::save(screennet::document(g_page.form, g_page.stored))) return;
  g_page.asked = screen_net::Job::kSave;
  say(text_of("net_saving"), kMuted);
}

void show_keyboard_object() {
  g_page.keyboard = lv_keyboard_create(g_page.root);
  lv_obj_set_size(g_page.keyboard, kWidth, kKeyboardHeight);
  lv_obj_align(g_page.keyboard, LV_ALIGN_BOTTOM_MID, 0, 0);
  // the built-in font has the symbols of the keys; the screen's own fonts do not
  lv_obj_set_style_text_font(g_page.keyboard, &lv_font_montserrat_24, 0);
  lv_obj_set_style_text_font(g_page.keyboard, &lv_font_montserrat_24, LV_PART_ITEMS);
  lv_obj_add_event_cb(g_page.keyboard, on_keyboard_ready, LV_EVENT_READY, nullptr);
  lv_obj_add_event_cb(g_page.keyboard, on_keyboard_cancel, LV_EVENT_CANCEL, nullptr);
  lv_obj_add_flag(g_page.keyboard, LV_OBJ_FLAG_HIDDEN);
}

void build_sign_in() {
  clear_widgets();
  const Look& look = g_page.look;
  g_page.shown = View::kSignIn;
  label(g_page.root, 20, 18, 590, text_of(g_page.purpose == Purpose::kWeb ? "web_title" : g_page.purpose == Purpose::kAdmin ? "set_title" : "net_title"), look.normal, kCyan);
  button(g_page.root, 628, 8, 180, 48, kBorder, kText, text_of("back"), look.small, on_back);
  button(g_page.root, 824, 8, 180, 48, kGreen, kDark, text_of("net_sign_in"), look.small, on_sign_in);
  label(g_page.root, 20, 76, 980, text_of("net_sign_hint"), look.small, kMuted);
  label(g_page.root, 20, 130, 280, text_of("net_user"), look.small, kText);
  g_page.user_field = field(310, 118, 420, g_page.user, 32, false, false);
  label(g_page.root, 20, 196, 280, text_of("net_password"), look.small, kText);
  g_page.password_field = field(310, 184, 420, "", 64, false, true);
  g_page.message = label(g_page.root, 20, 262, 980, "", look.small, kAmber);
  show_keyboard_object();
  focus(g_page.password_field);
}

// The first account of the panel: no sign-in, there is nobody to sign in as.
void build_account() {
  clear_widgets();
  g_page.shown = View::kAccount;
  const Look& look = g_page.look;
  label(g_page.root, 20, 18, 590, text_of("account_title"), look.normal, kCyan);
  button(g_page.root, 628, 8, 180, 48, kBorder, kText, text_of("back"), look.small, on_back);
  button(g_page.root, 824, 8, 180, 48, kGreen, kDark, text_of("account_create"), look.small, on_create);
  label(g_page.root, 20, 76, 980, text_of("account_hint"), look.small, kMuted);
  label(g_page.root, 20, 130, 280, text_of("net_user"), look.small, kText);
  g_page.user_field = field(310, 118, 420, g_page.user, 32, false, false);
  label(g_page.root, 20, 196, 280, text_of("net_password"), look.small, kText);
  g_page.password_field = field(310, 184, 420, "", 64, false, true);
  g_page.message = label(g_page.root, 20, 262, 980, "", look.small, kAmber);
  show_keyboard_object();
  focus(g_page.user_field);
}

std::string web_picture(const screen_net::Web& web) {
  return std::string(web.enabled ? "1" : "0") + (web.edit ? "1" : "0") + (web.http ? "1" : "0") + (web.https ? "1" : "0") + std::to_string(static_cast<int>(web.state)) + web.address + web.fingerprint;
}

void build_web() {
  clear_widgets();
  g_page.shown = View::kWeb;
  const Look& look = g_page.look;
  const screen_net::Web web = screen_net::web();
  g_page.web_shown = web_picture(web);
  label(g_page.root, 20, 18, 780, text_of("web_title"), look.normal, kCyan);
  button(g_page.root, 824, 8, 180, 48, kBorder, kText, text_of("back"), look.small, on_back);
  label(g_page.root, 20, 92, 400, text_of("web_switch"), look.normal, kText);
  button(g_page.root, 440, 80, 220, 52, web.enabled ? kGreen : kBorder, web.enabled ? kDark : kText, text_of(web.enabled ? "web_on" : "web_switched_off"), look.small, on_web_switch, 0);
  label(g_page.root, 20, 164, 400, text_of("web_edit"), look.normal, kText);
  button(g_page.root, 440, 152, 220, 52, web.edit ? kAmber : kBorder, web.edit ? kDark : kText, text_of(web.edit ? "web_on" : "web_switched_off"), look.small, on_web_switch, 1);
  lv_obj_t* hint = label(g_page.root, 20, 216, 984, text_of("web_edit_hint"), look.small, kMuted);
  lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);
  std::string where;
  if (!web.address.empty()) {
    if (web.https) where = "https://" + web.address;
    if (web.http) where += (where.empty() ? "http://" : "     http://") + web.address;
  }
  if (web.http || web.https) {
    label(g_page.root, 20, 296, 984, text_of(where.empty() ? "web_no_address" : "web_address"), look.small, kMuted);
    label(g_page.root, 20, 326, 984, where, look.typed, kText);
  }
  const char* why = webaccess::state_word(web.state);
  if (why[0] != '\0') {
    lv_obj_t* reason = label(g_page.root, 20, 366, 984, text_of(why), look.small, web.enabled ? kAmber : kMuted);
    lv_label_set_long_mode(reason, LV_LABEL_LONG_WRAP);
  }
  if (!web.fingerprint.empty()) {
    label(g_page.root, 20, 426, 984, text_of("web_fingerprint"), look.small, kMuted);
    const std::size_t half = web.fingerprint.size() / 2;
    label(g_page.root, 20, 456, 984, web.fingerprint.substr(0, half), look.typed, kText);
    label(g_page.root, 20, 484, 984, web.fingerprint.substr(half), look.typed, kText);
  }
  g_page.message = label(g_page.root, 20, 540, 984, "", look.small, kAmber);
}

void build_form() {
  clear_widgets();
  g_page.shown = View::kForm;
  const Look& look = g_page.look;
  const screennet::Form& f = g_page.form;
  label(g_page.root, 20, 18, 590, text_of("net_title"), look.normal, kCyan);
  button(g_page.root, 628, 8, 180, 48, kBorder, kText, text_of("back"), look.small, on_back);
  button(g_page.root, 824, 8, 180, 48, kGreen, kDark, text_of("net_save"), look.small, on_save);
  const std::string now = text_of("net_now") + ": " + (g_page.now_ip.empty() ? std::string("-") : g_page.now_ip) + "   " + text_of("net_gateway") + ": " + (g_page.now_gateway.empty() ? std::string("-") : g_page.now_gateway);
  label(g_page.root, 20, 66, 984, now, look.small, kMuted);

  if (f.cable_available) {
    button(g_page.root, 20, 92, 238, 40, f.cable ? kCyan : kBorder, f.cable ? kDark : kText, text_of("net_cable"), look.small, on_connection, 1);
    button(g_page.root, 270, 92, 238, 40, f.cable ? kBorder : kCyan, f.cable ? kText : kDark, "Wi-Fi", look.small, on_connection, 0);
  }
  button(g_page.root, 522, 92, 236, 40, f.dhcp ? kCyan : kBorder, f.dhcp ? kDark : kText, text_of("net_dhcp"), look.small, on_address_mode, 1);
  button(g_page.root, 768, 92, 236, 40, f.dhcp ? kBorder : kCyan, f.dhcp ? kText : kDark, text_of("net_fixed"), look.small, on_address_mode, 0);

  if (!f.cable) {
    label(g_page.root, 20, 150, 146, text_of("net_ssid"), look.small, kText);
    g_page.ssid_field = field(170, 140, 222, f.ssid, 32, false, false);
    button(g_page.root, 398, 140, 110, 42, kCyan, kDark, text_of("net_search"), look.small, on_search);
    label(g_page.root, 20, 198, 146, text_of("net_password"), look.small, kText);
    g_page.password_field = field(170, 188, 338, f.password, 64, false, true);
    if (g_page.stored.password_set) label(g_page.root, 170, 238, 338, text_of("net_key_hint"), look.small, kMuted);
  }
  if (!f.dhcp) {
    const struct { const char* key; const std::string* value; lv_obj_t** out; } rows[] = {
        {"net_address", &f.address, &g_page.address_field}, {"net_mask", &f.netmask, &g_page.netmask_field}, {"net_gateway", &f.gateway, &g_page.gateway_field}, {"net_dns", &f.dns1, &g_page.dns_field}};
    int y = 140;
    for (const auto& row : rows) {
      label(g_page.root, 522, y + 10, 176, text_of(row.key), look.small, kText);
      *row.out = field(704, y, 300, *row.value, 15, true, false);
      y += 48;
    }
  }
  g_page.message = label(g_page.root, 20, 282, 488, "", look.small, kAmber);
  lv_label_set_long_mode(g_page.message, LV_LABEL_LONG_WRAP);
  show_keyboard_object();
}

void show_networks(const std::vector<screen_net::Network>& networks) {
  close_networks();
  say("");
  g_page.found.clear();
  g_page.networks = lv_obj_create(g_page.root);
  lv_obj_set_pos(g_page.networks, 20, 136);
  lv_obj_set_size(g_page.networks, 488, 456);
  lv_obj_set_style_bg_color(g_page.networks, lv_color_hex(kPanel), 0);
  lv_obj_set_style_border_color(g_page.networks, lv_color_hex(kCyan), 0);
  lv_obj_set_style_pad_all(g_page.networks, 8, 0);
  button(g_page.networks, 0, 0, 466, 44, kBorder, kText, text_of("back"), g_page.look.small, on_networks_close);
  if (networks.empty()) label(g_page.networks, 0, 60, 466, text_of("net_none"), g_page.look.small, kMuted);
  int y = 52;
  for (const screen_net::Network& network : networks) {
    const std::intptr_t index = static_cast<std::intptr_t>(g_page.found.size());
    g_page.found.push_back(network.ssid);
    button(g_page.networks, 0, y, 466, 44, kBackground, kText, network.ssid + "   " + std::to_string(network.rssi) + " dBm", g_page.look.typed, on_network, index);
    y += 50;
  }
}

void load_current() {
  const screen_net::Current now = screen_net::current();
  g_page.form = now.form;
  g_page.stored = now.stored;
  g_page.now_ip = now.ip;
  g_page.now_gateway = now.gateway;
}

void take_result() {
  const screen_net::Result result = screen_net::result();
  if (result.serial == g_page.seen) return;
  g_page.seen = result.serial;
  if (result.job != g_page.asked) return;   // of an earlier visit to the page
  g_page.asked = screen_net::Job::kNone;
  switch (result.job) {
    case screen_net::Job::kSignIn:
      if (result.ok && g_page.purpose == Purpose::kAdmin) {
        g_page.close_asked = true;
        if (g_page.signed_in) g_page.signed_in();
      } else if (result.ok) {
        if (g_page.purpose == Purpose::kNetwork) load_current();
        g_page.next = g_page.purpose == Purpose::kWeb ? View::kWeb : View::kForm;
      } else {
        if (g_page.password_field != nullptr) lv_textarea_set_text(g_page.password_field, "");
        say(result.wait_s > 0 ? text_of("net_locked") + " (" + std::to_string(result.wait_s) + " s)" : text_of("net_wrong"));
      }
      break;
    case screen_net::Job::kSearch:
      if (g_page.ssid_field == nullptr) break;
      if (result.ok) show_networks(result.networks);
      else say(text_of("net_search_failed"));
      break;
    case screen_net::Job::kSave:
      if (!result.ok) say(text_of("net_failed") + " (" + result.error + ")");
      else if (!result.restart_needed) g_page.close_asked = true;
      else {
        say(text_of("net_saved"), kGreen);
        if (g_page.restart) g_page.restart();
      }
      break;
    case screen_net::Job::kWeb:
      if (result.ok) g_page.next = View::kWeb;
      else say(text_of("net_failed") + " (" + result.error + ")");
      break;
    case screen_net::Job::kAccount:
      if (g_page.password_field != nullptr) lv_textarea_set_text(g_page.password_field, "");
      if (result.ok) {
        say(text_of("account_done"), kGreen);
        if (g_page.restart) g_page.restart();
      } else {
        say(result.error.rfind("account_", 0) == 0 ? text_of(result.error) : text_of("net_failed") + " (" + result.error + ")");
      }
      break;
    default: break;   // kNone, and the jobs of the Settings menu
  }
}

void tick(lv_timer_t*) {
  take_result();
  // left alone, or the screen went to sleep: nothing typed stays on it
  if (g_page.close_asked || display::asleep() || lv_display_get_inactive_time(nullptr) > screennet::kIdleCloseMs) {
    close();
    return;
  }
  // the Web page follows what the servers do (the switch applies a moment after it is saved)
  if (g_page.next == View::kNone && g_page.shown == View::kWeb && g_page.asked == screen_net::Job::kNone && web_picture(screen_net::web()) != g_page.web_shown) g_page.next = View::kWeb;
  if (g_page.next == View::kNone) return;
  const View next = g_page.next;
  g_page.next = View::kNone;
  if (next == View::kSignIn) build_sign_in();
  else if (next == View::kWeb) build_web();
  else if (next == View::kAccount) build_account();
  else build_form();
}
}  // namespace

void open(lv_obj_t* page, const Look& look, bool ask_password, std::function<void()> restart, Purpose purpose, std::function<void()> signed_in) {
  close();
  g_page.root = page;
  g_page.look = look;
  g_page.restart = std::move(restart);
  g_page.signed_in = std::move(signed_in);
  g_page.seen = screen_net::result().serial;
  lv_obj_remove_flag(page, LV_OBJ_FLAG_HIDDEN);
  g_page.purpose = purpose;
  if (purpose == Purpose::kAccount) {
    build_account();
  } else if (purpose == Purpose::kAdmin || ask_password) {
    build_sign_in();
  } else if (purpose == Purpose::kWeb) {
    build_web();   // from the Settings menu: the PIN has been asked
  } else {
    load_current();
    build_form();
  }
  g_page.timer = lv_timer_create(tick, 200, nullptr);
}

void close() {
  if (g_page.timer != nullptr) lv_timer_delete(g_page.timer);
  clear_widgets();
  if (g_page.root != nullptr) lv_obj_add_flag(g_page.root, LV_OBJ_FLAG_HIDDEN);
  for (char& c : g_page.form.password) c = 0;
  g_page = Page{};
}

bool is_open() { return g_page.timer != nullptr; }

}  // namespace armor::ui_network
