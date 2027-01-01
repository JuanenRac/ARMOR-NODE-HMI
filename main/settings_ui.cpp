// ARMOR-NODE-HMI - the Settings menu of the screen, drawn with LVGL 9 (1024x600). The PIN is asked once when it is opened; the sections are on the left and the one chosen on the
// right. What is changed is saved through the same checks as the web page (main/screen_net.cpp). Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
//
// A button of the page never rebuilds or removes it from inside its own event: it asks, and the page's timer does it.
#include "settings_ui.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "audio.hpp"
#include "core/audio_test.hpp"
#include "core/json.hpp"
#include "core/screen_net.hpp"
#include "core/screen_text.hpp"
#include "core/settings_pin.hpp"
#include "display.hpp"
#include "github_update.hpp"
#include "local_update.hpp"
#include "screen_net.hpp"
#include "sd_card.hpp"

namespace armor::settings_ui {
namespace {
constexpr std::uint32_t kPanel = 0x101d30, kBorder = 0x294965, kText = 0xedf7ff, kMuted = 0x91a8bd, kCyan = 0x38d4e6, kGreen = 0x43db9b, kAmber = 0xf3ba55, kRed = 0xee6b80, kDark = 0x06121c;
constexpr std::uint32_t kIdleCloseMs = 120000;

enum class View { kPin, kNoPin, kNewPin, kAgainPin, kMenu };
enum Section { kNetwork, kSound, kAlarms, kCameras, kServer, kCard, kUpdates, kSystem, kSections };
constexpr const char* kSectionKeys[kSections] = {"sec_network", "sec_sound", "sec_alarms", "sec_cameras", "sec_server", "sec_card", "sec_updates", "sec_system"};

enum class Act {
  kBack, kForgot, kSection, kOpenNetwork, kOpenWeb, kAbout, kChangePin,
  kBrightnessDown, kBrightnessUp, kVolumeDown, kVolumeUp, kSleep, kSoundTest, kMicTest,
  kAlarmSound, kFloor, kRepeat,
  kCameraOn, kCameraRefresh, kCameraSave,
  kServerOn, kPublicOn, kServerSave,
  kCardOn, kCardPasswords, kExport, kImport,
  kLook, kInstallServer, kInstallCard,
  kMinutes, kBattery,
};

struct Page {
  lv_obj_t* root = nullptr;
  lv_timer_t* timer = nullptr;
  Host host;
  View view = View::kPin;
  Section section = kNetwork;
  bool rebuild = false, close_asked = false, admin_ok = false, mic_on = false;
  audiotest::MicTrial mic_trial;   // the peak of the microphone test that is running
  screen_net::Prefs prefs;
  screen_net::Job asked = screen_net::Job::kNone;
  std::uint32_t seen = 0;
  std::string typed, first;       // the digits of the PIN
  std::string note;               // kept across a rebuild of the content
  std::uint32_t note_colour = kAmber;
  std::string shown_state;        // what of the card or the updates was last drawn
  int confirm_install = -1;       // the install asked for once: -1 none, 0 the server's, 1.. an image of the card
  std::vector<std::string> images;
  lv_obj_t *content = nullptr, *keyboard = nullptr, *message = nullptr, *dots = nullptr, *mic_bar = nullptr, *focused = nullptr;
  lv_obj_t *field_a = nullptr, *field_b = nullptr, *field_c = nullptr, *field_d = nullptr, *passphrase = nullptr;
};
Page g_page;

std::string text_of(std::string_view key) { return std::string(screen::text(g_page.host.look.language, key)); }

lv_obj_t* label(lv_obj_t* parent, int x, int y, int width, const std::string& text, const lv_font_t* font, std::uint32_t colour, bool wrap = false) {
  lv_obj_t* object = lv_label_create(parent);
  lv_obj_set_pos(object, x, y);
  lv_obj_set_width(object, width);
  lv_label_set_long_mode(object, wrap ? LV_LABEL_LONG_WRAP : LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_font(object, font, 0);
  lv_obj_set_style_text_color(object, lv_color_hex(colour), 0);
  lv_label_set_text(object, text.c_str());
  return object;
}

// A button with its event; `data` is what the event is given.
lv_obj_t* raw_button(lv_obj_t* parent, int x, int y, int w, int h, std::uint32_t colour, std::uint32_t ink, const std::string& text, const lv_font_t* font, lv_event_cb_t callback, std::intptr_t data) {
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

void on_action(lv_event_t* event);

lv_obj_t* button(lv_obj_t* parent, int x, int y, int w, int h, std::uint32_t colour, std::uint32_t ink, const std::string& text, const lv_font_t* font, Act act, int value = 0) {
  return raw_button(parent, x, y, w, h, colour, ink, text, font, on_action, static_cast<std::intptr_t>(act) * 1000 + value);
}

void say(const std::string& text, std::uint32_t colour = kAmber) {
  g_page.note = text;
  g_page.note_colour = colour;
  if (g_page.message == nullptr) return;
  lv_obj_set_style_text_color(g_page.message, lv_color_hex(colour), 0);
  lv_label_set_text(g_page.message, text.c_str());
}

void hide_keyboard() {
  if (g_page.keyboard != nullptr) lv_obj_add_flag(g_page.keyboard, LV_OBJ_FLAG_HIDDEN);
  if (g_page.focused != nullptr) lv_obj_remove_state(g_page.focused, LV_STATE_FOCUSED);
  g_page.focused = nullptr;
}

void on_field(lv_event_t* event) {
  lv_obj_t* field = lv_event_get_target_obj(event);
  if (g_page.keyboard == nullptr) return;
  if (g_page.focused != nullptr) lv_obj_remove_state(g_page.focused, LV_STATE_FOCUSED);
  g_page.focused = field;
  lv_obj_add_state(field, LV_STATE_FOCUSED);
  lv_keyboard_set_mode(g_page.keyboard, lv_obj_get_user_data(field) != nullptr ? LV_KEYBOARD_MODE_NUMBER : LV_KEYBOARD_MODE_TEXT_LOWER);
  lv_keyboard_set_textarea(g_page.keyboard, field);
  lv_obj_remove_flag(g_page.keyboard, LV_OBJ_FLAG_HIDDEN);
  lv_obj_move_foreground(g_page.keyboard);
}

void on_keyboard_done(lv_event_t*) { hide_keyboard(); }

lv_obj_t* field(int x, int y, int width, const std::string& value, std::uint32_t longest, bool numeric, bool secret) {
  lv_obj_t* object = lv_textarea_create(g_page.content);
  lv_textarea_set_one_line(object, true);
  lv_textarea_set_password_mode(object, secret);
  lv_textarea_set_max_length(object, longest);
  if (numeric) lv_textarea_set_accepted_chars(object, "0123456789");
  lv_textarea_set_text(object, value.c_str());
  lv_obj_set_pos(object, x, y);
  lv_obj_set_width(object, width);
  lv_obj_set_style_text_font(object, g_page.host.look.typed, 0);
  lv_obj_set_style_text_color(object, lv_color_hex(kText), 0);
  lv_obj_set_style_bg_color(object, lv_color_hex(kPanel), 0);
  lv_obj_set_style_border_color(object, lv_color_hex(kBorder), 0);
  lv_obj_set_user_data(object, numeric ? reinterpret_cast<void*>(1) : nullptr);
  lv_obj_add_event_cb(object, on_field, LV_EVENT_CLICKED, nullptr);
  return object;
}

std::string typed_of(lv_obj_t* object) { return object == nullptr ? std::string() : std::string(lv_textarea_get_text(object)); }

void clear_widgets() {
  if (g_page.passphrase != nullptr) lv_textarea_set_text(g_page.passphrase, "");
  g_page.content = g_page.keyboard = g_page.message = g_page.dots = g_page.mic_bar = g_page.focused = nullptr;
  g_page.field_a = g_page.field_b = g_page.field_c = g_page.field_d = g_page.passphrase = nullptr;
  if (g_page.root != nullptr) lv_obj_clean(g_page.root);
}

void stop_mic() {
  if (g_page.mic_on) audio::stop_microphone_test();
  g_page.mic_on = false;
}

// ---- the PIN ------------------------------------------------------------------------------------------------------------------------------------------------
void new_pin_again() {
  g_page.typed.clear();
  g_page.first.clear();
  g_page.view = View::kNewPin;
  g_page.rebuild = true;
}

void pin_done() {
  if (g_page.view == View::kPin) {
    if (screen_net::pin_enter(g_page.typed)) {
      g_page.asked = screen_net::Job::kPinEnter;
      say(text_of("net_checking"), kMuted);
    }
    g_page.typed.clear();
  } else if (!settingspin::well_formed(g_page.typed)) {
    say(text_of("pin_bad"));
    g_page.typed.clear();
  } else if (g_page.view == View::kNewPin) {
    g_page.first = g_page.typed;
    g_page.typed.clear();
    g_page.note.clear();
    g_page.view = View::kAgainPin;
    g_page.rebuild = true;
  } else if (g_page.typed != g_page.first) {
    say(text_of("pin_differs"));
    new_pin_again();
  } else {
    if (screen_net::pin_set(g_page.typed)) {
      g_page.asked = screen_net::Job::kPinSet;
      say(text_of("net_saving"), kMuted);
    }
    g_page.typed.clear();
    g_page.first.clear();
  }
}

void on_digit(lv_event_t* event) {
  const char key = static_cast<char>(reinterpret_cast<std::intptr_t>(lv_event_get_user_data(event)));
  if (g_page.asked != screen_net::Job::kNone) return;
  if (key == 'C') g_page.typed.clear();
  else if (key == '<') { if (!g_page.typed.empty()) g_page.typed.pop_back(); }
  else if (key == 'K') pin_done();
  else if (g_page.typed.size() < settingspin::kMaxDigits) g_page.typed.push_back(key);
  if (g_page.dots != nullptr) lv_label_set_text(g_page.dots, std::string(g_page.typed.size(), '*').c_str());
}

void build_pin() {
  clear_widgets();
  const ui_network::Look& look = g_page.host.look;
  label(g_page.root, 20, 18, 780, text_of("set_title"), look.normal, kCyan);
  button(g_page.root, 824, 8, 180, 48, kBorder, kText, text_of("back"), look.small, Act::kBack);
  if (g_page.view == View::kNoPin) {
    label(g_page.root, 20, 120, 984, text_of("pin_needs_admin"), look.normal, kText, true);
    button(g_page.root, 362, 260, 300, 70, kGreen, kDark, text_of("net_sign_in"), look.normal, Act::kForgot);
    g_page.message = label(g_page.root, 20, 360, 984, g_page.note, look.small, g_page.note_colour);
    return;
  }
  label(g_page.root, 20, 80, 290, text_of(g_page.view == View::kPin ? "pin_prompt" : g_page.view == View::kNewPin ? "pin_new" : "pin_again"), look.small, kMuted, true);
  g_page.dots = label(g_page.root, 332, 80, 360, std::string(g_page.typed.size(), '*'), look.normal, kText);
  lv_obj_set_style_text_align(g_page.dots, LV_TEXT_ALIGN_CENTER, 0);
  g_page.message = label(g_page.root, 20, 180, 290, g_page.note, look.small, g_page.note_colour, true);
  const char keys[4][3] = {{'1', '2', '3'}, {'4', '5', '6'}, {'7', '8', '9'}, {'C', '0', '<'}};
  for (int row = 0; row < 4; ++row) {
    for (int column = 0; column < 3; ++column) {
      const char shown[2] = {keys[row][column], 0};
      raw_button(g_page.root, 332 + column * 125, 130 + row * 90, 110, 80, kBorder, kText, shown, look.typed, on_digit, keys[row][column]);
    }
  }
  raw_button(g_page.root, 720, 400, 180, 80, kGreen, kDark, "OK", look.typed, on_digit, 'K');
  if (g_page.view == View::kPin) button(g_page.root, 720, 150, 284, 56, kBorder, kText, text_of("pin_forgot"), look.small, Act::kForgot);
}

// ---- the sections -------------------------------------------------------------------------------------------------------------------------------------------
void on_off(int y, const char* key, bool value, Act act) {
  const ui_network::Look& look = g_page.host.look;
  label(g_page.content, 0, y + 12, 420, text_of(key), look.small, kText);
  button(g_page.content, 440, y, 240, 46, value ? kGreen : kBorder, value ? kDark : kText, text_of(value ? "web_on" : "web_switched_off"), look.small, act);
}

void stepper(int y, const char* key, const std::string& value, Act down, Act up) {
  const ui_network::Look& look = g_page.host.look;
  label(g_page.content, 0, y + 12, 420, text_of(key), look.small, kText);
  button(g_page.content, 440, y, 60, 46, kBorder, kText, "-", look.typed, down);
  lv_obj_t* shown = label(g_page.content, 504, y + 12, 112, value, look.typed, kText);
  lv_obj_set_style_text_align(shown, LV_TEXT_ALIGN_CENTER, 0);
  button(g_page.content, 620, y, 60, 46, kBorder, kText, "+", look.typed, up);
}

void choice(int y, const char* key, const std::string& value, Act act) {
  const ui_network::Look& look = g_page.host.look;
  label(g_page.content, 0, y + 12, 420, text_of(key), look.small, kText);
  button(g_page.content, 440, y, 240, 46, kBorder, kText, value, look.small, act);
}

std::string duration_text(int seconds) {
  if (seconds == 0) return text_of("set_never");
  return seconds % 60 == 0 ? std::to_string(seconds / 60) + " min" : std::to_string(seconds) + " s";
}

// What of the card and of the updates changes on its own: the content is drawn again when this does.
std::string state_of_section() {
  if (g_page.section == kCard) {
    const sdcard::Status card = sdcard::status();
    return std::to_string(static_cast<int>(card.state)) + ":" + std::to_string(card.free >> 20);
  }
  if (g_page.section == kUpdates) {
    const local_update::Status update = local_update::status();
    return update.state + update.version + update.error + std::to_string(static_cast<int>(sdcard::status().state));
  }
  return {};
}

void build_server() {
  const ui_network::Look& look = g_page.host.look;
  const screen_net::Prefs& p = g_page.prefs;
  on_off(0, "srv_enabled", p.server_enabled, Act::kServerOn);
  label(g_page.content, 0, 64, 200, text_of("srv_host"), look.small, kText);
  g_page.field_a = field(210, 52, 330, p.server_host, 64, false, false);
  g_page.field_b = field(560, 52, 120, std::to_string(p.server_port), 5, true, false);
  on_off(108, "srv_public", p.public_enabled, Act::kPublicOn);
  label(g_page.content, 0, 172, 200, text_of("srv_host"), look.small, kText);
  g_page.field_c = field(210, 160, 330, p.public_host, 64, false, false);
  g_page.field_d = field(560, 160, 120, std::to_string(p.public_port), 5, true, false);
  button(g_page.content, 440, 216, 240, 50, kGreen, kDark, text_of("net_save"), look.small, Act::kServerSave);
  label(g_page.content, 0, 290, 700, text_of("set_web_hint"), look.small, kMuted, true);
}

void build_card() {
  const ui_network::Look& look = g_page.host.look;
  const screen_net::Prefs& p = g_page.prefs;
  on_off(0, "card_enabled", p.card_enabled, Act::kCardOn);
  const sdcard::Status card = sdcard::status();
  std::string now = text_of(card.state == sdcard::State::kReady ? "card_ready" : card.state == sdcard::State::kNoCard ? "card_none" : "card_off");
  if (card.state == sdcard::State::kReady) now += "   " + std::to_string(card.free >> 20) + " / " + std::to_string(card.total >> 20) + " MB";
  label(g_page.content, 0, 58, 700, now, look.small, card.state == sdcard::State::kReady ? kGreen : kMuted);
  on_off(92, "card_passwords", p.card_passwords, Act::kCardPasswords);
  label(g_page.content, 0, 160, 420, text_of("card_pass"), look.small, kText);
  g_page.passphrase = field(440, 148, 240, "", 64, false, true);
  button(g_page.content, 0, 204, 330, 54, kBorder, kText, text_of("card_export"), look.small, Act::kExport);
  button(g_page.content, 350, 204, 330, 54, kBorder, kText, text_of("card_import"), look.small, Act::kImport);
}

void build_updates() {
  const ui_network::Look& look = g_page.host.look;
  const local_update::Status update = local_update::status();
  button(g_page.content, 0, 0, 330, 54, kCyan, kDark, text_of("upd_look"), look.small, Act::kLook);
  std::string now;
  if (update.state == "looking") now = text_of("upd_looking");
  else if (update.state == "none") now = text_of("upd_none");
  else if (update.state == "found") now = text_of("upd_found") + " " + update.version;
  else if (update.state == "failed") now = text_of("net_failed") + " (" + update.error + ")";
  label(g_page.content, 0, 66, 700, now, look.small, kText);
  if (update.state == "found") button(g_page.content, 350, 0, 330, 54, kAmber, kDark, text_of(g_page.confirm_install == 0 ? "upd_confirm" : "upd_install"), look.small, Act::kInstallServer);
  label(g_page.content, 0, 106, 700, text_of("sec_card"), look.small, kMuted);
  // an install holds the card for as long as it writes: asking for the list then would stop the screen until it ends
  const std::string installing = github_update::progress().state;
  if (installing == "downloading" || installing == "verifying") { g_page.images.clear(); label(g_page.content, 0, 140, 700, text_of("upd_busy"), look.small, kAmber); return; }
  g_page.images = local_update::card_images();
  if (g_page.images.empty()) label(g_page.content, 0, 140, 700, text_of("upd_card_none"), look.small, kMuted);
  for (std::size_t i = 0; i < g_page.images.size() && i < 4; ++i) {
    const int n = static_cast<int>(i);
    label(g_page.content, 0, 148 + n * 60, 470, g_page.images[i], look.typed, kText);
    button(g_page.content, 480, 136 + n * 60, 200, 50, kBorder, kText, text_of(g_page.confirm_install == n + 1 ? "upd_confirm" : "upd_install"), look.small, Act::kInstallCard, n);
  }
}

void build_content() {
  const ui_network::Look& look = g_page.host.look;
  const screen_net::Prefs& p = g_page.prefs;
  switch (g_page.section) {
    case kNetwork:
      button(g_page.content, 0, 0, 320, 60, kCyan, kDark, text_of("net_title"), look.small, Act::kOpenNetwork);
      label(g_page.content, 0, 90, 700, text_of("set_web_hint"), look.small, kMuted, true);
      break;
    case kSound:
      stepper(0, "set_brightness", std::to_string(p.brightness) + " %", Act::kBrightnessDown, Act::kBrightnessUp);
      choice(56, "set_sleep", duration_text(p.sleep_s), Act::kSleep);
      stepper(112, "set_volume", std::to_string(p.volume) + " %", Act::kVolumeDown, Act::kVolumeUp);
      button(g_page.content, 0, 180, 320, 56, kBorder, kText, text_of("snd_test"), look.small, Act::kSoundTest);
      button(g_page.content, 360, 180, 320, 56, g_page.mic_on ? kRed : kBorder, g_page.mic_on ? kDark : kText, text_of(g_page.mic_on ? "mic_stop" : "mic_test"), look.small, Act::kMicTest);
      if (g_page.mic_on) {
        g_page.mic_bar = lv_bar_create(g_page.content);
        lv_obj_set_pos(g_page.mic_bar, 0, 256);
        lv_obj_set_size(g_page.mic_bar, 680, 24);
        lv_bar_set_range(g_page.mic_bar, 0, 100);
        lv_bar_set_value(g_page.mic_bar, 0, LV_ANIM_OFF);
      }
      break;
    case kAlarms:
      on_off(0, "alm_sound", p.alarm_sound, Act::kAlarmSound);
      choice(56, "alm_floor", text_of("floor_" + p.min_severity), Act::kFloor);
      choice(112, "alm_repeat", duration_text(p.siren_repeat_s), Act::kRepeat);
      break;
    case kCameras:
      on_off(0, "cam_enabled", p.camera_enabled, Act::kCameraOn);
      label(g_page.content, 0, 68, 420, text_of("cam_id"), look.small, kText);
      g_page.field_a = field(440, 56, 240, p.camera_id, 40, false, false);
      choice(112, "cam_refresh", std::to_string(p.camera_refresh_s) + " s", Act::kCameraRefresh);
      button(g_page.content, 440, 176, 240, 50, kGreen, kDark, text_of("net_save"), look.small, Act::kCameraSave);
      break;
    case kServer: build_server(); break;
    case kCard: build_card(); break;
    case kUpdates: build_updates(); break;
    case kSystem: {
      label(g_page.content, 0, 12, 420, text_of("sys_pin_time"), look.small, kText);
      const int choices[3] = {1, 5, 60};
      for (int i = 0; i < 3; ++i) {
        const bool chosen = p.pin_unlock_min == choices[i];
        button(g_page.content, 440 + i * 84, 0, 76, 46, chosen ? kCyan : kBorder, chosen ? kDark : kText, std::to_string(choices[i]) + " min", look.typed, Act::kMinutes, choices[i]);
      }
      on_off(56, "sys_battery", p.power_enabled, Act::kBattery);
      button(g_page.content, 0, 124, 330, 54, kBorder, kText, text_of("sys_change_pin"), look.small, Act::kChangePin);
      button(g_page.content, 350, 124, 330, 54, kBorder, kText, text_of("web_title"), look.small, Act::kOpenWeb);
      button(g_page.content, 0, 190, 330, 54, kBorder, kText, text_of("about_button"), look.small, Act::kAbout);
      break;
    }
    case kSections: break;
  }
}

void build_menu() {
  clear_widgets();
  const ui_network::Look& look = g_page.host.look;
  label(g_page.root, 20, 18, 780, text_of("set_title"), look.normal, kCyan);
  button(g_page.root, 824, 8, 180, 48, kBorder, kText, text_of("back"), look.small, Act::kBack);
  for (int i = 0; i < kSections; ++i) {
    const bool chosen = g_page.section == i;
    button(g_page.root, 12, 68 + i * 65, 260, 58, chosen ? kCyan : kBorder, chosen ? kDark : kText, text_of(kSectionKeys[i]), look.small, Act::kSection, i);
  }
  g_page.content = lv_obj_create(g_page.root);
  lv_obj_remove_style_all(g_page.content);
  lv_obj_set_pos(g_page.content, 296, 72);
  lv_obj_set_size(g_page.content, 712, 480);
  lv_obj_clear_flag(g_page.content, LV_OBJ_FLAG_SCROLLABLE);
  g_page.message = label(g_page.root, 296, 560, 712, g_page.note, look.small, g_page.note_colour);
  g_page.shown_state = state_of_section();
  build_content();
  g_page.keyboard = lv_keyboard_create(g_page.root);
  lv_obj_set_size(g_page.keyboard, 1024, 240);
  lv_obj_align(g_page.keyboard, LV_ALIGN_BOTTOM_MID, 0, 0);
  // the built-in font has the symbols of the keys; the screen's own fonts do not
  lv_obj_set_style_text_font(g_page.keyboard, &lv_font_montserrat_24, 0);
  lv_obj_set_style_text_font(g_page.keyboard, &lv_font_montserrat_24, LV_PART_ITEMS);
  lv_obj_add_event_cb(g_page.keyboard, on_keyboard_done, LV_EVENT_READY, nullptr);
  lv_obj_add_event_cb(g_page.keyboard, on_keyboard_done, LV_EVENT_CANCEL, nullptr);
  lv_obj_add_flag(g_page.keyboard, LV_OBJ_FLAG_HIDDEN);
}

void build() {
  if (g_page.view == View::kMenu) build_menu();
  else build_pin();
}

// ---- what a touch does --------------------------------------------------------------------------------------------------------------------------------------
// A change of the settings: saved at once through the same checks as the web page.
void save(const std::string& document) {
  if (g_page.asked != screen_net::Job::kNone || !screen_net::save(document)) return;
  g_page.asked = screen_net::Job::kSave;
  say(text_of("net_saving"), kMuted);
}

template <class Value>
void save_one(const char* group, const char* name, const Value& value) {
  json::Writer w;
  w.begin_object().key(group).begin_object().field(name, value).end_object().end_object();
  save(w.str());
}

int next_of(int now, std::initializer_list<int> list) {
  for (const int value : list)
    if (value > now) return value;
  return *list.begin();
}

int number_of(lv_obj_t* object) { return std::atoi(typed_of(object).c_str()); }

void open_admin() {
  ui_network::open(g_page.host.network_page, g_page.host.look, true, g_page.host.restart, ui_network::Purpose::kAdmin, [] { g_page.admin_ok = true; });
}

// An install is asked twice: the first touch says so on the button.
void install_asked(int which) {
  if (g_page.confirm_install != which) {
    g_page.confirm_install = which;
    g_page.rebuild = true;
    return;
  }
  g_page.confirm_install = -1;
  bool started = false;
  if (which == 0) started = local_update::install_server();
  else if (which - 1 < static_cast<int>(g_page.images.size())) started = local_update::install_card(g_page.images[static_cast<std::size_t>(which - 1)]);
  if (started && g_page.host.install_started) g_page.host.install_started();
  g_page.rebuild = true;
}

void card_copy(bool out) {
  hide_keyboard();
  if (g_page.asked != screen_net::Job::kNone) return;
  const std::string passphrase = typed_of(g_page.passphrase);
  if (out ? !screen_net::card_export(passphrase) : !screen_net::card_import(passphrase)) return;
  g_page.asked = out ? screen_net::Job::kCardExport : screen_net::Job::kCardImport;
  lv_textarea_set_text(g_page.passphrase, "");
  say(text_of("net_checking"), kMuted);
}

void open_section(int value) {
  stop_mic();
  g_page.section = static_cast<Section>(value);
  g_page.note.clear();
  g_page.confirm_install = -1;
  if (g_page.section == kCard || g_page.section == kUpdates) sdcard::ask();
  g_page.rebuild = true;
}

void save_server() {
  hide_keyboard();
  json::Writer w;
  w.begin_object().key("server").begin_object().field("host", typed_of(g_page.field_a)).field("port", number_of(g_page.field_b));
  w.key("public").begin_object().field("host", typed_of(g_page.field_c)).field("port", number_of(g_page.field_d)).end_object().end_object().end_object();
  save(w.str());
}

void on_action(lv_event_t* event) {
  const std::intptr_t packed = reinterpret_cast<std::intptr_t>(lv_event_get_user_data(event));
  const Act act = static_cast<Act>(packed / 1000);
  const int value = static_cast<int>(packed % 1000);
  const screen_net::Prefs& p = g_page.prefs;
  switch (act) {
    case Act::kBack: g_page.close_asked = true; break;
    case Act::kForgot: open_admin(); break;
    case Act::kSection: open_section(value); break;
    case Act::kOpenNetwork: ui_network::open(g_page.host.network_page, g_page.host.look, false, g_page.host.restart, ui_network::Purpose::kNetwork); break;
    case Act::kOpenWeb: ui_network::open(g_page.host.network_page, g_page.host.look, false, g_page.host.restart, ui_network::Purpose::kWeb); break;
    case Act::kAbout: if (g_page.host.about) g_page.host.about(); break;
    case Act::kChangePin:
      g_page.note.clear();
      new_pin_again();
      break;
    case Act::kBrightnessDown: save_one("display", "brightness", std::max(5, p.brightness - 10)); break;
    case Act::kBrightnessUp: save_one("display", "brightness", std::min(100, p.brightness + 10)); break;
    case Act::kSleep: save_one("display", "sleep_s", next_of(p.sleep_s, {0, 60, 120, 300, 600, 1800, 3600})); break;
    case Act::kVolumeDown: save_one("audio", "volume", std::max(0, p.volume - 10)); break;
    case Act::kVolumeUp: save_one("audio", "volume", std::min(100, p.volume + 10)); break;
    case Act::kSoundTest:
      if (!audio::ready()) say(text_of("snd_none"));
      else audio::beep(audio::Tone::kAlarm);
      break;
    case Act::kMicTest:
      if (g_page.mic_on) {
        const char* key = audiotest::verdict_key(g_page.mic_trial.verdict(p.mic_silent_level, p.mic_loud_level));
        stop_mic();
        if (key[0] != '\0') say(text_of(key), kMuted);   // what the microphone heard: nothing, a sound, or too much
      } else if (audio::ready()) {
        g_page.mic_trial.start();
        g_page.mic_on = true;
      } else say(text_of("snd_none"));
      g_page.rebuild = true;
      break;
    case Act::kAlarmSound: save_one("audio", "alarm_sound", !p.alarm_sound); break;
    case Act::kFloor: save_one("audio", "min_severity", std::string(p.min_severity == "warning" ? "high" : p.min_severity == "high" ? "critical" : "warning")); break;
    case Act::kRepeat: save_one("audio", "siren_repeat_s", next_of(p.siren_repeat_s, {0, 30, 60, 120, 300, 600})); break;
    case Act::kCameraOn: save_one("camera", "enabled", !p.camera_enabled); break;
    case Act::kCameraRefresh: save_one("camera", "refresh_s", next_of(p.camera_refresh_s, {2, 5, 10, 30, 60})); break;
    case Act::kCameraSave: hide_keyboard(); save_one("camera", "id", typed_of(g_page.field_a)); break;
    case Act::kServerOn: save_one("server", "enabled", !p.server_enabled); break;
    case Act::kPublicOn: {
      json::Writer w;
      w.begin_object().key("server").begin_object().key("public").begin_object().field("enabled", !p.public_enabled).end_object().end_object().end_object();
      save(w.str());
      break;
    }
    case Act::kServerSave: save_server(); break;
    case Act::kCardOn: save_one("card", "enabled", !p.card_enabled); break;
    case Act::kCardPasswords: save_one("card", "passwords", !p.card_passwords); break;
    case Act::kExport: card_copy(true); break;
    case Act::kImport: card_copy(false); break;
    case Act::kLook:
      g_page.confirm_install = -1;
      local_update::look_server();
      break;
    case Act::kInstallServer: install_asked(0); break;
    case Act::kInstallCard: install_asked(value + 1); break;
    case Act::kMinutes: save_one("controls", "pin_unlock_min", value); break;
    case Act::kBattery: save_one("power", "enabled", !p.power_enabled); break;
  }
}

void take_result() {
  const screen_net::Result result = screen_net::result();
  if (result.serial == g_page.seen) return;
  g_page.seen = result.serial;
  if (result.job != g_page.asked) return;   // of the network page, or of an earlier visit
  g_page.asked = screen_net::Job::kNone;
  switch (result.job) {
    case screen_net::Job::kPinEnter:
    case screen_net::Job::kPinSet:
      if (result.ok) {
        g_page.note.clear();
        g_page.view = View::kMenu;
        g_page.prefs = screen_net::prefs();
      } else if (result.wait_s > 0) {
        say(text_of("net_locked") + " (" + std::to_string(result.wait_s) + " s)");
      } else {
        say(text_of("pin_wrong"));
      }
      g_page.rebuild = true;
      break;
    case screen_net::Job::kSave:
      g_page.prefs = screen_net::prefs();
      if (!result.ok) say(text_of("net_failed") + " (" + result.error + ")");
      else if (result.restart_needed) {
        say(text_of("net_saved"), kGreen);
        if (g_page.host.restart) g_page.host.restart();
      } else {
        g_page.note.clear();
      }
      g_page.rebuild = true;
      break;
    case screen_net::Job::kCardExport:
    case screen_net::Job::kCardImport:
      if (!result.ok) say(text_of("net_failed") + " (" + result.error + ")");
      else say(text_of(result.job == screen_net::Job::kCardExport ? "card_exported" : "net_saved"), kGreen);
      if (result.restart_needed && g_page.host.restart) g_page.host.restart();
      break;
    default: break;
  }
}

void tick(lv_timer_t*) {
  if (g_page.close_asked || display::asleep() || lv_display_get_inactive_time(nullptr) > kIdleCloseMs) {
    if (ui_network::is_open()) ui_network::close();
    close();
    return;
  }
  if (g_page.admin_ok) {   // an administrator signed in: a new PIN
    g_page.admin_ok = false;
    g_page.note.clear();
    new_pin_again();
  }
  take_result();
  // the session ended: the PIN again, and nothing of the settings stays on the screen
  if (g_page.view == View::kMenu && !screen_net::pin_state().unlocked) {
    stop_mic();
    if (ui_network::is_open()) ui_network::close();
    g_page.view = View::kPin;
    g_page.note.clear();
    g_page.rebuild = true;
  }
  if (g_page.view == View::kMenu) {
    if (g_page.mic_on && g_page.mic_bar != nullptr) {
      const int level = audio::microphone_level();
      g_page.mic_trial.add(level);
      lv_bar_set_value(g_page.mic_bar, level < 0 ? 0 : level, LV_ANIM_OFF);
    }
    // the card and the updates change on their own; not while something is being typed
    if (g_page.focused == nullptr && state_of_section() != g_page.shown_state) g_page.rebuild = true;
  }
  if (!g_page.rebuild) return;
  g_page.rebuild = false;
  build();
}
}  // namespace

void open(lv_obj_t* page, Host host) {
  close();
  g_page.root = page;
  g_page.host = std::move(host);
  g_page.seen = screen_net::result().serial;
  g_page.prefs = screen_net::prefs();
  const screen_net::PinState pin = screen_net::pin_state();
  g_page.view = pin.unlocked ? View::kMenu : pin.set ? View::kPin : View::kNoPin;
  lv_obj_remove_flag(page, LV_OBJ_FLAG_HIDDEN);
  build();
  g_page.timer = lv_timer_create(tick, 200, nullptr);
  if (g_page.view == View::kNoPin) open_admin();
}

void close() {
  stop_mic();
  if (g_page.timer != nullptr) lv_timer_delete(g_page.timer);
  clear_widgets();
  if (g_page.root != nullptr) lv_obj_add_flag(g_page.root, LV_OBJ_FLAG_HIDDEN);
  g_page = Page{};
}

bool is_open() { return g_page.timer != nullptr; }

}  // namespace armor::settings_ui
