// ARMOR-NODE-HMI - the screen, drawn with LVGL 9 (1024x600).
//
//   +------------------------------------------------------------------------------+
//   | ARMOR              [ ARMED / DISARMED ]                       link   12:34   |
//   +--------------------------------+---------------------------------------------+
//   |  [ Arm / Disarm ]              |  Alarms (n)                                 |
//   |  Nodes online 3 / 4            |   * what happened                           |
//   |  (mic)  Say "armor"            |   * ...                                     |
//   |                                |  [ Acknowledge all ]                        |
//   +--------------------------------+---------------------------------------------+
//   | hint: how to set the panel up, or that the server is not answering      v0.0.2 |
//   +------------------------------------------------------------------------------+
//
// Arming and disarming ask for a confirmation on the screen first (the same rule as Studio and the Android app). The words are core/screen_text.hpp (eight languages); the
// fonts are generated from Inter, Noto Sans JP and Noto Sans SC (main/fonts, see docs/FONTS.md) so that accents, Japanese and Chinese are drawn properly.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include "ui.hpp"

#include "emblem.hpp"

#include <cstdio>
#include <ctime>
#include <string>
#include <string_view>
#include <vector>
#include "esp_log.h"
#include "esp_timer.h"
#include "lvgl.h"
#include "core/ack_flow.hpp"
#include "core/countdown.hpp"
#include "core/install_watch.hpp"
#include "core/preflight_view.hpp"
#include "core/still_view.hpp"
#include "core/pin_entry.hpp"
#include "core/screen_text.hpp"
#include "core/server_view.hpp"
#include "core/wifi_cover.hpp"
#include "core/zone_label.hpp"
#include "core/view_model.hpp"
#include "audio.hpp"
#include "display.hpp"
#include "github_update.hpp"
#include "node_control.hpp"
#include "power_watch.hpp"
#include "screen_net.hpp"
#include "server_link.hpp"
#include "settings_ui.hpp"
#include "ui_network.hpp"
#include "voice.hpp"

LV_FONT_DECLARE(hmi_font_latin_s)
LV_FONT_DECLARE(hmi_font_latin_m)
LV_FONT_DECLARE(hmi_font_latin_l)
LV_FONT_DECLARE(hmi_font_ja_s)
LV_FONT_DECLARE(hmi_font_ja_m)
LV_FONT_DECLARE(hmi_font_ja_l)
LV_FONT_DECLARE(hmi_font_zh_s)
LV_FONT_DECLARE(hmi_font_zh_m)
LV_FONT_DECLARE(hmi_font_zh_l)

namespace armor::ui {
namespace {
constexpr char kTag[] = "armor-ui";
constexpr int kAlarmRows = 6;
constexpr int kScreenWidth = 1024, kScreenHeight = 600;
constexpr std::uint32_t kOrderDoneShowMs = 4000;   // how long the footer says an order went through

enum class Size { kSmall, kNormal, kLarge };

// the colours of the family: dark blue, cyan, green, amber, red
constexpr std::uint32_t kBackground = 0x07111e, kPanel = 0x101d30, kBorder = 0x294965, kOutline = 0x2a3b57, kText = 0xedf7ff, kMuted = 0x91a8bd, kCyan = 0x38d4e6, kGreen = 0x43db9b, kAmber = 0xf3ba55, kRed = 0xee6b80;

struct Labelled {
  lv_obj_t* object = nullptr;
  Size size = Size::kNormal;
};

struct Screen {
  std::function<Context()> context;
  std::string language;                 // the language the fonts were last set for
  std::vector<Labelled> labels;
  lv_obj_t *battery = nullptr;   // the battery of the panel, under the clock (only while power.enabled and the gauge answered)
  lv_obj_t *mode = nullptr, *link = nullptr, *clock = nullptr, *zone = nullptr, *arm_button = nullptr, *arm_label = nullptr, *nodes = nullptr, *energy = nullptr, *mic_button = nullptr, *voice_label = nullptr;
  lv_obj_t *alarms_title = nullptr, *ack_button = nullptr, *ack_label = nullptr, *footer = nullptr, *version = nullptr, *none = nullptr;
  lv_obj_t *wifi_icon = nullptr, *refresh_icon = nullptr;   // the Wi-Fi coverage icon and the refresh icon of the header (drawn again by themselves, never with the page)
  hmi::cover::Cover wifi_drawn;
  bool wifi_icon_drawn = false;
  int shown_bars = -1;           // the bars the coverage icon showed last (-1: none yet), for its margin
  hmi::refresh::Phase refresh_drawn = hmi::refresh::Phase::kIdle;
  bool refresh_icon_drawn = false;
  lv_obj_t* alarm_row[kAlarmRows] = {};
  lv_obj_t* alarm_dot[kAlarmRows] = {};
  lv_obj_t* alarm_text[kAlarmRows] = {};
  lv_obj_t *confirm = nullptr, *confirm_text = nullptr, *confirm_yes = nullptr, *confirm_no = nullptr, *confirm_yes_label = nullptr, *confirm_no_label = nullptr;
  hmi::Mode confirm_for = hmi::Mode::kUnknown;
  bool confirm_ack = false;      // the question is "acknowledge all the alarms?" and not arm or disarm
  bool ack_pin_asked = false;    // ... and it asks for the PIN
  hmi::AckMode ack_mode = hmi::AckMode::kPin;   // what a touch on "Acknowledge all" asks first (controls.ack)
  hmi::PinEntry pin;
  lv_obj_t *pin_prompt = nullptr, *pin_dots = nullptr;
  std::vector<lv_obj_t*> keys;   // the keypad of the PIN, shown only to disarm
  lv_obj_t *cover = nullptr, *cover_title = nullptr, *cover_hint = nullptr, *identify_bar = nullptr, *identify_text = nullptr;   // the screen of a panel that is paused or in standby, and the bar of "identify"
  bool identify_blink = false;
  lv_obj_t *ota_cover = nullptr, *ota_title = nullptr, *ota_bar = nullptr, *ota_figure = nullptr, *ota_note = nullptr;   // an install of a new firmware: how far it is, or why it ended
  hmi::InstallWatch install;
  hmi::UpdateLook look;
  std::string newer;             // the version of a newer release ("": none known)
  lv_obj_t *update_button = nullptr, *update_label = nullptr;
  bool confirm_update = false;   // the question is "install the new version?"
  bool own_install = false;      // the install was started from the screen: the screen restarts the panel when it is done
  bool restart_asked = false;
  lv_obj_t *about_panel = nullptr, *about_button = nullptr, *about_button_label = nullptr;   // the About page: a cover built when it is opened
  lv_obj_t *net_panel = nullptr, *set_panel = nullptr, *set_button = nullptr, *set_button_label = nullptr;   // the Settings menu (main/settings_ui.cpp) and the keyboard pages over it
  int set_offered = -1;          // what the button says (the first account while the panel has no user); -1: not decided
  std::string error_seen;        // the last refusal shown in the footer, and since when
  std::uint32_t serial_seen = 0; // the answer it came with
  bool confirm_anyway = false;   // the question is "arm although no zones are assigned?"
  std::uint32_t error_since_ms = 0;
  hmi::ViewModel view;           // what was last drawn of the server's news, and the generation it had (core/view_model.hpp)
  std::uint32_t view_seen = 0;
  bool drawn = false;            // the first draw has been done
  bool was_pending = false;      // an order of the person was on its way at the last look
  bool done_shown = false;       // an order was answered and went through: the footer says so for a few seconds
  std::uint32_t done_since_ms = 0;
  lv_obj_t *pf_text = nullptr;                  // the check before arming, in the confirmation
  bool pf_wanted = false;                       // the confirmation that is open is an arming with the check
  lv_obj_t *cd_bar = nullptr, *cd_label = nullptr;   // the countdown of the exit and entry delays, over everything
  hmi::Countdown countdown;
  lv_obj_t *cam_button = nullptr, *cam_button_label = nullptr, *cam_panel = nullptr, *cam_image = nullptr, *cam_note = nullptr, *cam_close = nullptr, *cam_close_label = nullptr;   // the camera picture
  bool cam_open = false;
  std::uint32_t cam_seen = 0;
  std::string cam_data;                         // the JPEG on the screen: LVGL reads it from here, so it stays until the next one replaces it
  lv_image_dsc_t cam_dsc{};
  bool cam_have = false;
};
Screen g_screen;

const lv_font_t* font_for(std::string_view language, Size size) {
  const int index = static_cast<int>(size);
  if (language == "ja") { static const lv_font_t* fonts[] = {&hmi_font_ja_s, &hmi_font_ja_m, &hmi_font_ja_l}; return fonts[index]; }
  if (language == "zh") { static const lv_font_t* fonts[] = {&hmi_font_zh_s, &hmi_font_zh_m, &hmi_font_zh_l}; return fonts[index]; }
  static const lv_font_t* fonts[] = {&hmi_font_latin_s, &hmi_font_latin_m, &hmi_font_latin_l};
  return fonts[index];
}

lv_obj_t* make_label(lv_obj_t* parent, Size size, std::uint32_t colour, const char* text = "") {
  lv_obj_t* label = lv_label_create(parent);
  lv_label_set_text(label, text);
  lv_obj_set_style_text_color(label, lv_color_hex(colour), 0);
  lv_obj_set_style_text_font(label, font_for("en", size), 0);
  g_screen.labels.push_back({label, size});
  return label;
}

lv_obj_t* make_panel(lv_obj_t* parent, int x, int y, int w, int h) {
  lv_obj_t* panel = lv_obj_create(parent);
  lv_obj_set_pos(panel, x, y);
  lv_obj_set_size(panel, w, h);
  lv_obj_set_style_bg_color(panel, lv_color_hex(kPanel), 0);
  lv_obj_set_style_border_color(panel, lv_color_hex(kOutline), 0);
  lv_obj_set_style_border_width(panel, 1, 0);
  lv_obj_set_style_radius(panel, 16, 0);
  lv_obj_set_style_pad_all(panel, 12, 0);
  lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
  return panel;
}

// A label that is not kept with the others: the About page is built again each time it opens, and the language does not change while it is open.
lv_obj_t* plain_label(lv_obj_t* parent, int x, int y, int width, const std::string& text, Size size, std::uint32_t colour, lv_text_align_t align = LV_TEXT_ALIGN_LEFT) {
  lv_obj_t* label = lv_label_create(parent);
  lv_obj_set_pos(label, x, y);
  lv_obj_set_width(label, width);
  lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_align(label, align, 0);
  lv_obj_set_style_text_color(label, lv_color_hex(colour), 0);
  lv_obj_set_style_text_font(label, font_for(g_screen.language, size), 0);
  lv_label_set_text(label, text.c_str());
  return label;
}

// A microphone, drawn (the built-in font has only a musical note): the capsule, the cup under it, the stem and the foot.
void draw_microphone(lv_obj_t* parent, std::uint32_t colour) {
  const auto part = [parent, colour](int x, int y, int w, int h, int radius, int border) {
    lv_obj_t* object = lv_obj_create(parent);
    lv_obj_remove_style_all(object);
    lv_obj_set_size(object, w, h);
    lv_obj_align(object, LV_ALIGN_CENTER, x, y);
    lv_obj_set_style_radius(object, radius, 0);
    if (border > 0) {
      lv_obj_set_style_border_width(object, border, 0);
      lv_obj_set_style_border_color(object, lv_color_hex(colour), 0);
      lv_obj_set_style_border_side(object, static_cast<lv_border_side_t>(LV_BORDER_SIDE_BOTTOM | LV_BORDER_SIDE_LEFT | LV_BORDER_SIDE_RIGHT), 0);
    } else {
      lv_obj_set_style_bg_color(object, lv_color_hex(colour), 0);
      lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0);
    }
    lv_obj_clear_flag(object, LV_OBJ_FLAG_CLICKABLE);
  };
  part(0, -9, 16, 26, 8, 0);
  part(0, -3, 28, 24, 14, 3);
  part(0, 16, 3, 8, 0, 0);
  part(0, 21, 16, 3, 1, 0);
}

// A round badge with a symbol of the built-in font, tinted with the colour of what it stands for (the look of the solar screen of the family).
lv_obj_t* make_badge(lv_obj_t* parent, int x, int y, int size, const char* symbol, std::uint32_t colour) {
  lv_obj_t* object = lv_obj_create(parent);
  lv_obj_remove_style_all(object);
  lv_obj_set_pos(object, x, y);
  lv_obj_set_size(object, size, size);
  lv_obj_set_style_radius(object, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(object, lv_color_hex(colour), 0);
  lv_obj_set_style_bg_opa(object, LV_OPA_20, 0);
  lv_obj_clear_flag(object, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t* icon = lv_label_create(object);
  lv_obj_set_style_text_font(icon, &lv_font_montserrat_24, 0);
  lv_obj_set_style_text_color(icon, lv_color_hex(colour), 0);
  lv_label_set_text(icon, symbol);
  lv_obj_center(icon);
  return object;
}

// The sun has no symbol in the built-in font: a ring round a full core.
lv_obj_t* make_sun_badge(lv_obj_t* parent, int x, int y, int size, std::uint32_t colour) {
  lv_obj_t* object = make_badge(parent, x, y, size, "", colour);
  const auto disc = [object, colour](int offset, int diameter, bool ring) {
    lv_obj_t* part = lv_obj_create(object);
    lv_obj_remove_style_all(part);
    lv_obj_set_pos(part, offset, offset);
    lv_obj_set_size(part, diameter, diameter);
    lv_obj_set_style_radius(part, LV_RADIUS_CIRCLE, 0);
    if (ring) { lv_obj_set_style_border_width(part, 2, 0); lv_obj_set_style_border_color(part, lv_color_hex(colour), 0); }
    else { lv_obj_set_style_bg_color(part, lv_color_hex(colour), 0); lv_obj_set_style_bg_opa(part, LV_OPA_COVER, 0); }
  };
  disc(size / 4 - 2, size / 2 + 4, true);
  disc(size * 3 / 8, size / 4, false);
  return object;
}

lv_obj_t* make_button(lv_obj_t* parent, int x, int y, int w, int h, std::uint32_t colour, lv_event_cb_t callback, lv_obj_t** label_out, Size size = Size::kNormal) {
  lv_obj_t* button = lv_button_create(parent);
  lv_obj_set_pos(button, x, y);
  lv_obj_set_size(button, w, h);
  lv_obj_set_style_bg_color(button, lv_color_hex(colour), 0);
  lv_obj_set_style_radius(button, 12, 0);
  lv_obj_set_style_shadow_width(button, 0, 0);
  lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, nullptr);
  lv_obj_t* label = make_label(button, size, 0x06121c);
  lv_obj_center(label);
  if (label_out != nullptr) *label_out = label;
  return button;
}

std::string text_of(std::string_view key) { return std::string(screen::text(g_screen.language, key)); }

// ---- the actions of the person ------------------------------------------------------------------------------------------------------------------------------

void show_pin() {
  lv_label_set_text(g_screen.pin_dots, g_screen.pin.masked().c_str());
}

std::int64_t g_confirm_opened_ms = 0;   // when the confirmation was shown (hmi::confirm_expired closes it when it has been left)

// The question that covers the screen: `text_key` is the words, `with_pin` shows the keypad (disarming and, by default, acknowledging the alarms ask for the PIN).
void open_confirm(const char* text_key, bool with_pin, bool with_findings = false) {
  g_confirm_opened_ms = esp_timer_get_time() / 1000;
  g_screen.pin.clear();
  const bool disarming = with_pin;
  g_screen.pf_wanted = with_findings;
  lv_label_set_text(g_screen.confirm_text, text_of(text_key).c_str());
  // the PIN is asked: the question goes to the top, the keypad under it and the two buttons at the bottom
  const bool top = disarming || with_findings;   // the question goes to the top when the keypad or the findings need the room
  lv_obj_align(g_screen.confirm_text, top ? LV_ALIGN_TOP_MID : LV_ALIGN_CENTER, 0, top ? 20 : -75);
  lv_obj_set_pos(g_screen.confirm_yes, 220, disarming ? 488 : (with_findings ? 450 : 376));
  lv_obj_set_pos(g_screen.confirm_no, 584, disarming ? 488 : (with_findings ? 450 : 376));
  if (with_findings) { lv_label_set_text(g_screen.pf_text, text_of("pf_checking").c_str()); lv_obj_clear_flag(g_screen.pf_text, LV_OBJ_FLAG_HIDDEN); } else lv_obj_add_flag(g_screen.pf_text, LV_OBJ_FLAG_HIDDEN);
  lv_label_set_text(g_screen.confirm_yes_label, text_of("yes").c_str());
  lv_obj_set_height(g_screen.confirm_yes, disarming ? 90 : 110);
  lv_obj_set_height(g_screen.confirm_no, disarming ? 90 : 110);
  for (lv_obj_t* key : g_screen.keys) { if (disarming) lv_obj_clear_flag(key, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(key, LV_OBJ_FLAG_HIDDEN); }
  if (disarming) { lv_obj_clear_flag(g_screen.pin_prompt, LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(g_screen.pin_dots, LV_OBJ_FLAG_HIDDEN); }
  else { lv_obj_add_flag(g_screen.pin_prompt, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(g_screen.pin_dots, LV_OBJ_FLAG_HIDDEN); }
  show_pin();
  lv_obj_clear_flag(g_screen.confirm, LV_OBJ_FLAG_HIDDEN);
}
void show_confirm(hmi::Mode target) {
  g_screen.confirm_ack = false;
  g_screen.confirm_update = false;
  g_screen.confirm_anyway = false;
  g_screen.confirm_for = target;
  // Arming with the check before it (controls.preflight, off by default): the server is asked what would leave the house blind or noisy, and the confirmation shows it. The person decides.
  const Context context = g_screen.context ? g_screen.context() : Context{};
  const bool check = target == hmi::Mode::kArmed && context.preflight;
  if (check) server_link::request_preflight();
  open_confirm(target == hmi::Mode::kArmed ? "confirm_arm" : "confirm_disarm", target == hmi::Mode::kDisarmed, check);
}
// Acknowledging every alarm: with the keypad (the PIN goes to the server with the order) or as a plain question.
void show_confirm_ack(bool with_pin) {
  g_screen.confirm_ack = true;
  g_screen.confirm_update = false;
  g_screen.ack_pin_asked = with_pin;
  g_screen.confirm_for = hmi::Mode::kUnknown;
  open_confirm("confirm_ack", with_pin);
}
void on_update(lv_event_t*) {
  if (g_screen.newer.empty()) return;
  g_screen.confirm_ack = false;
  g_screen.confirm_update = true;
  open_confirm("confirm_update", false);
  lv_label_set_text(g_screen.confirm_text, (text_of("confirm_update") + "\n" + g_screen.newer).c_str());
}
void hide_confirm() { g_screen.pf_wanted = false; g_screen.pin.clear(); show_pin(); lv_obj_add_flag(g_screen.confirm, LV_OBJ_FLAG_HIDDEN); }

void on_arm(lv_event_t*) {
  const server_link::Snapshot snap = server_link::snapshot();
  if (!snap.have_summary || !snap.current || snap.action_pending) return;   // never arm or disarm on what may be old news (no network, a refused login and a stale summary are old news too)
  show_confirm(snap.summary.mode == hmi::Mode::kArmed ? hmi::Mode::kDisarmed : hmi::Mode::kArmed);
}
void on_yes(lv_event_t*) {
  if (g_screen.confirm_update) {
    const Context context = g_screen.context ? g_screen.context() : Context{};
    if (github_update::start_latest(context.board_id)) { g_screen.own_install = true; g_screen.install.started(esp_timer_get_time() / 1000); }
  } else if (g_screen.confirm_ack) server_link::request_acknowledge_all(g_screen.ack_pin_asked ? g_screen.pin.digits() : std::string());
  else server_link::request_mode(g_screen.confirm_for, g_screen.confirm_for == hmi::Mode::kDisarmed ? g_screen.pin.digits() : std::string(), g_screen.confirm_anyway);
  g_screen.confirm_anyway = false;
  g_screen.confirm_ack = false;
  g_screen.confirm_update = false;
  hide_confirm();
}
// the keys of the keypad: a digit, 'C' to clear everything, '<' to erase the last one
void on_key(lv_event_t* event) {
  const char key = static_cast<char>(reinterpret_cast<std::intptr_t>(lv_event_get_user_data(event)));
  if (key == 'C') g_screen.pin.clear();
  else if (key == '<') g_screen.pin.erase_last();
  else g_screen.pin.add(key);
  show_pin();
}
void on_no(lv_event_t*) { hide_confirm(); }
// Anyone who can touch the panel can acknowledge, and acknowledging a critical alarm stops the server from warning people: the panel asks first (core/ack_flow.hpp; the setting controls.ack).
void on_ack(lv_event_t*) {
  if (server_link::snapshot().action_pending) return;   // an order is already on its way
  switch (hmi::ack_step(g_screen.ack_mode)) {
    case hmi::AckStep::kSendNow: server_link::request_acknowledge_all(); break;
    case hmi::AckStep::kAskToConfirm: show_confirm_ack(false); break;
    case hmi::AckStep::kAskForPin: show_confirm_ack(true); break;
  }
}
// The camera picture on demand (camera.enabled, off by default): the link's task asks the server for a JPEG every few seconds while this is open; closing it frees the picture.
void on_camera_open(lv_event_t*) {
  const Context context = g_screen.context ? g_screen.context() : Context{};
  if (!context.camera || context.camera_id.empty()) return;
  g_screen.cam_open = true;
  g_screen.cam_have = false;
  g_screen.cam_seen = 0;
  lv_label_set_text(g_screen.cam_note, text_of("cam_wait").c_str());
  lv_obj_clear_flag(g_screen.cam_note, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(g_screen.cam_image, LV_OBJ_FLAG_HIDDEN);
  lv_obj_clear_flag(g_screen.cam_panel, LV_OBJ_FLAG_HIDDEN);
  server_link::camera_open(context.camera_id, context.camera_refresh_s);
}
void on_camera_close(lv_event_t*) {
  g_screen.cam_open = false;
  server_link::camera_close();
  lv_obj_add_flag(g_screen.cam_panel, LV_OBJ_FLAG_HIDDEN);
  if (g_screen.cam_have) lv_image_cache_drop(&g_screen.cam_dsc);
  lv_obj_add_flag(g_screen.cam_image, LV_OBJ_FLAG_HIDDEN);
  g_screen.cam_have = false;
  g_screen.cam_data.clear();
  g_screen.cam_data.shrink_to_fit();
}
void on_mic(lv_event_t*) { voice_task::press(); }

// ---- the About page: who made the panel, the licences and the facts that tell which image this is ----
void on_about_close(lv_event_t*) { lv_obj_add_flag(g_screen.about_panel, LV_OBJ_FLAG_HIDDEN); }

void on_about(lv_event_t*) {
  lv_obj_t* page = g_screen.about_panel;
  lv_obj_clean(page);
  armor::brand::emblem(page, 170, 170, 424, true, false);
  plain_label(page, 360, 12, 640, "A.R.M.O.R.", Size::kLarge, kCyan);
  plain_label(page, 360, 70, 640, text_of("splash_kind"), Size::kNormal, kAmber);
  plain_label(page, 360, 112, 640, text_of("about_by") + ": JuanenRac (Electro Hobby 3D)", Size::kSmall, kText);
  plain_label(page, 360, 138, 640, "GPL-3.0-or-later", Size::kSmall, kMuted);
  // the licences take the lines they need and what follows moves down; more than fits is reached by scrolling the page
  lv_obj_t* third = plain_label(page, 360, 164, 640, text_of("about_third") + ": LVGL (MIT), Inter, Noto (OFL), ESP-IDF, esp_hosted (Apache-2.0)", Size::kSmall, kMuted);
  lv_label_set_long_mode(third, LV_LABEL_LONG_WRAP);
  lv_obj_update_layout(third);
  int y = 164 + static_cast<int>(lv_obj_get_height(third)) + 8;
  plain_label(page, 360, y, 640, text_of("about_system"), Size::kSmall, kCyan);
  y += 28;
  lv_obj_add_flag(page, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(page, LV_DIR_VER);
  const Context context = g_screen.context ? g_screen.context() : Context{};
  if (context.about) {
    for (const auto& fact : context.about()) {
      plain_label(page, 360, y, 190, text_of(fact.first), Size::kSmall, kMuted);
      lv_obj_t* value = plain_label(page, 560, y, 440, fact.second, Size::kSmall, kText);
      lv_label_set_long_mode(value, LV_LABEL_LONG_WRAP);
      lv_obj_update_layout(value);
      const int tall = static_cast<int>(lv_obj_get_height(value));
      y += tall > 27 ? tall + 4 : 27;
    }
  }
  lv_obj_t* back = lv_button_create(page);
  lv_obj_set_pos(back, 20, 520);
  lv_obj_set_size(back, 300, 60);
  lv_obj_set_style_bg_color(back, lv_color_hex(kBorder), 0);
  lv_obj_set_style_radius(back, 12, 0);
  lv_obj_set_style_shadow_width(back, 0, 0);
  lv_obj_add_event_cb(back, on_about_close, LV_EVENT_CLICKED, nullptr);
  lv_obj_t* label = plain_label(back, 0, 0, 280, text_of("back"), Size::kNormal, kText, LV_TEXT_ALIGN_CENTER);
  lv_obj_center(label);
  lv_obj_clear_flag(page, LV_OBJ_FLAG_HIDDEN);
}

// The Settings menu (its PIN first). The network section of it works with no network, so it is the way back to a panel whose address or Wi-Fi is wrong.
ui_network::Look page_look() {
  ui_network::Look look;
  look.language = g_screen.language;
  look.small = font_for(g_screen.language, Size::kSmall);
  look.normal = font_for(g_screen.language, Size::kNormal);
  look.typed = font_for("en", Size::kSmall);
  return look;
}
// On a panel with no user yet this button makes the first account; afterwards it opens Settings.
void on_settings(lv_event_t*) {
  const Context context = g_screen.context ? g_screen.context() : Context{};
  if (context.setup) {
    ui_network::open(g_screen.net_panel, page_look(), context.network_password, context.restart, ui_network::Purpose::kAccount);
    return;
  }
  settings_ui::Host host;
  host.look = page_look();
  host.network_page = g_screen.net_panel;
  host.restart = context.restart;
  host.about = [] { on_about(nullptr); };
  host.install_started = [] {
    g_screen.own_install = true;
    g_screen.install.started(esp_timer_get_time() / 1000);
  };
  settings_ui::open(g_screen.set_panel, std::move(host));
}

// ---- the content ---------------------------------------------------------------------------------------------------------------------------------------------

const char* link_key(hmi::Link link) {
  switch (link) {
    case hmi::Link::kNotConfigured: return "link_not_configured";
    case hmi::Link::kNoNetwork: return "link_no_network";
    case hmi::Link::kConnecting: return "link_connecting";
    case hmi::Link::kStale: return "link_stale";
    case hmi::Link::kDenied: return "link_denied";
    case hmi::Link::kOnline: return "";
  }
  return "";
}

std::uint32_t severity_colour(hmi::Severity severity) {
  switch (severity) {
    case hmi::Severity::kCritical: return kRed;
    case hmi::Severity::kHigh: return kRed;
    case hmi::Severity::kWarning: return kAmber;
    case hmi::Severity::kInfo: return kCyan;
  }
  return kAmber;
}

// One alarm: what happened, who raised it and since when (the hour; the date too when it is not of today).
std::string alarm_line(const hmi::AlarmRowView& line) {
  std::string text(screen::alarm_text(g_screen.language, line.code));
  if (line.source[0] != '\0') text += std::string("  -  ") + line.source;
  const std::time_t now = std::time(nullptr);
  if (line.raised_s > 0 && now > 1700000000) {
    const std::time_t raised = static_cast<std::time_t>(line.raised_s);
    std::tm then{}, today{};
    localtime_r(&raised, &then);
    localtime_r(&now, &today);
    char when[24];
    if (then.tm_yday == today.tm_yday && then.tm_year == today.tm_year) std::snprintf(when, sizeof when, "%02d:%02d", then.tm_hour, then.tm_min);
    else std::snprintf(when, sizeof when, "%02d/%02d %02d:%02d", then.tm_mday, then.tm_mon + 1, then.tm_hour, then.tm_min);
    text += std::string("  ") + when;
  }
  return text;
}

// True when the words changed: the fonts and the fixed texts follow the language.
bool apply_language(const std::string& language) {
  if (language == g_screen.language) return false;
  g_screen.language = language;
  for (const Labelled& item : g_screen.labels) lv_obj_set_style_text_font(item.object, font_for(language, item.size), 0);
  lv_label_set_text(g_screen.ack_label, text_of("acknowledge_all").c_str());
  lv_label_set_text(g_screen.confirm_yes_label, text_of("yes").c_str());
  lv_label_set_text(g_screen.confirm_no_label, text_of("no").c_str());
  lv_label_set_text(g_screen.pin_prompt, text_of("pin_prompt").c_str());
  lv_label_set_text(g_screen.cam_button_label, text_of("cam_open").c_str());
  lv_label_set_text(g_screen.cam_close_label, text_of("cam_close").c_str());
  lv_label_set_text(g_screen.about_button_label, text_of("about_button").c_str());
  g_screen.set_offered = -1;   // the label of the Settings button
  return true;
}

// A label's text, set only when it is not the text it has: LVGL redraws a label every time its text is set, even to the same words.
void set_text(lv_obj_t* label, const std::string& text) {
  const char* now = lv_label_get_text(label);
  if (now == nullptr || text != now) lv_label_set_text(label, text.c_str());
}

// The findings of the check before arming, in the confirmation: all clear, or the findings that block first, and the button says what the person is about to do.
void update_preflight() {
  const server_link::PreflightState state = server_link::preflight_state();
  const hmi::PreflightShown shown = hmi::preflight_shown(true, state.asking, state.result);
  std::string text;
  std::uint32_t colour = kMuted;
  bool findings = false;
  if (shown == hmi::PreflightShown::kChecking) text = text_of("pf_checking");
  else if (shown == hmi::PreflightShown::kAllClear) { text = text_of("pf_clear"); colour = kGreen; }
  else if (shown == hmi::PreflightShown::kFindings) {
    findings = true;
    colour = state.result.blocking > 0 ? kRed : kAmber;
    text = text_of("pf_title");
    for (std::size_t i = 0; i < state.result.row_count; ++i) {
      const hmi::PreflightRow& row = state.result.rows[i];
      text += "\n- " + text_of(hmi::preflight_key(row.code));
      if (row.id[0] != '\0') text += std::string(": ") + row.id;
    }
    if (state.result.more > 0) text += "\n" + text_of("pf_more");
  }
  set_text(g_screen.pf_text, text);
  lv_obj_set_style_text_color(g_screen.pf_text, lv_color_hex(colour), 0);
  set_text(g_screen.confirm_yes_label, text_of(findings ? "pf_arm_anyway" : "yes"));
}

// The countdown of the exit and entry delays: the seconds the server said, counted on the panel's own clock between two summaries; the beeps are a setting (off by default).
void update_countdown(const Context& context, bool news, const hmi::ViewModel& view) {
  const std::int64_t now = esp_timer_get_time() / 1000;
  if (news) g_screen.countdown.update(view.have_summary && view.current && view.delay.present, view.delay.entry, view.delay.remaining_s, now);
  const int left = g_screen.countdown.remaining_s(now);
  if (left <= 0) { lv_obj_add_flag(g_screen.cd_bar, LV_OBJ_FLAG_HIDDEN); return; }
  const bool entry = g_screen.countdown.kind(now) == hmi::DelayKind::kEntry;
  set_text(g_screen.cd_label, text_of(entry ? "cd_entry" : "cd_exit") + "   " + std::to_string(left) + " s");
  lv_obj_set_style_bg_color(g_screen.cd_bar, lv_color_hex(entry ? kRed : kAmber), 0);
  lv_obj_clear_flag(g_screen.cd_bar, LV_OBJ_FLAG_HIDDEN);
  if (g_screen.countdown.beep_due(now, context.countdown_beeps) && audio::ready()) audio::beep(audio::Tone::kNotice);
}

// The camera: the button is offered only when the setting is on and the link is current; the picture on screen follows what the link's task keeps.
void update_camera(const Context& context, const hmi::ViewModel& view) {
  const bool offer = context.camera && view.current && !g_screen.cam_open;
  if (offer) lv_obj_clear_flag(g_screen.cam_button, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(g_screen.cam_button, LV_OBJ_FLAG_HIDDEN);
  if (!g_screen.cam_open) return;
  std::string jpeg, error;
  std::uint32_t width = 0, height = 0;
  if (!server_link::camera_take(g_screen.cam_seen, jpeg, width, height, error)) return;
  if (g_screen.cam_have) { lv_image_cache_drop(&g_screen.cam_dsc); g_screen.cam_have = false; }
  if (jpeg.empty()) {   // there is no picture: the reason is a short code, the screen says only that there is none
    lv_obj_add_flag(g_screen.cam_image, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(g_screen.cam_note, text_of("cam_none").c_str());
    lv_obj_clear_flag(g_screen.cam_note, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  g_screen.cam_data = std::move(jpeg);
  g_screen.cam_dsc = lv_image_dsc_t{};
  g_screen.cam_dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
  g_screen.cam_dsc.header.cf = LV_COLOR_FORMAT_RAW;
  g_screen.cam_dsc.header.w = width;
  g_screen.cam_dsc.header.h = height;
  g_screen.cam_dsc.data_size = static_cast<std::uint32_t>(g_screen.cam_data.size());
  g_screen.cam_dsc.data = reinterpret_cast<const std::uint8_t*>(g_screen.cam_data.data());
  lv_image_set_src(g_screen.cam_image, &g_screen.cam_dsc);
  lv_obj_align(g_screen.cam_image, LV_ALIGN_CENTER, 0, -20);
  lv_obj_clear_flag(g_screen.cam_image, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(g_screen.cam_note, LV_OBJ_FLAG_HIDDEN);
  g_screen.cam_have = true;
}

void restart_once(const Context& context) {
  if (g_screen.restart_asked || !context.restart) return;
  g_screen.restart_asked = true;
  context.restart();
}

// The daily look for a newer release (system.update_check): the button of the header says which version, and a touch asks before installing it.
void update_notice(const Context& context) {
  const std::int64_t now = esp_timer_get_time() / 1000;
  if (g_screen.look.due(context.update_check, !context.ip.empty(), now) && !github_update::start_check(context.board_id)) g_screen.look.not_started(now);
  const github_update::CheckProgress check = github_update::check_progress();   // the web page's own look counts too
  if (check.state == "done") {
    g_screen.newer = check.result.update_available ? check.result.latest_version : std::string();
    g_screen.look.answered(true, now);
  } else if (check.state == "failed") {
    g_screen.look.answered(false, now);
  }
  if (g_screen.newer.empty()) {
    lv_obj_add_flag(g_screen.update_button, LV_OBJ_FLAG_HIDDEN);
  } else {
    set_text(g_screen.update_label, text_of("update_button") + " " + g_screen.newer);
    lv_obj_clear_flag(g_screen.update_button, LV_OBJ_FLAG_HIDDEN);
  }
}

// An install of a new firmware covers the screen with how far it is, and wakes it: a person must not take a panel that is writing its flash for a frozen one (core/install_watch.hpp).
void update_install(const Context& context) {
  const github_update::Progress update = github_update::progress();
  const hmi::InstallShown shown = g_screen.install.update(update.state, update.got, update.total, esp_timer_get_time() / 1000);
  if (shown.restart) restart_once(context);
  if (shown.phase == hmi::InstallPhase::kHidden) {
    lv_obj_add_flag(g_screen.ota_cover, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  const bool failed = shown.phase == hmi::InstallPhase::kFailed || shown.phase == hmi::InstallPhase::kStalled;
  const char* title = shown.phase == hmi::InstallPhase::kVerify ? "ota_verify" : shown.phase == hmi::InstallPhase::kDone ? "ota_restarting" : failed ? "ota_failed" : "ota_title";
  set_text(g_screen.ota_title, text_of(title));
  lv_obj_set_style_text_color(g_screen.ota_title, lv_color_hex(failed ? kRed : kText), 0);
  std::string note;
  if (shown.phase == hmi::InstallPhase::kStalled) note = text_of("ota_stalled");
  else if (shown.phase == hmi::InstallPhase::kFailed) note = text_of(hmi::install_reason_key(update.error)) + " (" + update.error + ")";
  set_text(g_screen.ota_note, note);
  set_text(g_screen.ota_figure, failed || shown.percent < 0 ? std::string() : std::to_string(shown.percent) + " %");
  if (failed) {
    lv_obj_add_flag(g_screen.ota_bar, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_bar_set_value(g_screen.ota_bar, shown.percent < 0 ? 0 : shown.percent, LV_ANIM_OFF);
    lv_obj_clear_flag(g_screen.ota_bar, LV_OBJ_FLAG_HIDDEN);
  }
  lv_obj_clear_flag(g_screen.ota_cover, LV_OBJ_FLAG_HIDDEN);
  display::wake();
  if (shown.phase == hmi::InstallPhase::kDone && g_screen.own_install) restart_once(context);   // an install from the web page is restarted by the web server
}

// ---- the Wi-Fi coverage icon and the refresh icon of the header ----
// Four bars of growing height; the ones the signal reaches are lit (green from two bars, amber with one or none). Beside the bars a small mark says what the bars alone cannot, so that nothing
// is told by colour alone: a cross for a network that is not set up (grey) or not joined (red) and a warning triangle for a network that is joined while the server does not answer. The
// cable is a small plug box with LAN and replaces the bars. Made of plain LVGL shapes and the symbols of the built-in font, so they need no glyph of the screen's own fonts.
constexpr int kWifiX = 876, kRefreshX = 830, kIconY = 4, kIconW = 40, kIconH = 34;

lv_obj_t* make_shape(lv_obj_t* parent, int x, int y, int w, int h, std::uint32_t colour, int radius) {
  lv_obj_t* shape = lv_obj_create(parent);
  lv_obj_remove_style_all(shape);
  lv_obj_set_pos(shape, x, y);
  lv_obj_set_size(shape, w, h);
  lv_obj_set_style_bg_color(shape, lv_color_hex(colour), 0);
  lv_obj_set_style_bg_opa(shape, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(shape, radius, 0);
  lv_obj_clear_flag(shape, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(shape, LV_OBJ_FLAG_SCROLLABLE);
  return shape;
}

lv_obj_t* make_icon_slot(lv_obj_t* parent, int x) {
  lv_obj_t* slot = lv_obj_create(parent);
  lv_obj_remove_style_all(slot);
  lv_obj_set_pos(slot, x, kIconY);
  lv_obj_set_size(slot, kIconW, kIconH);
  lv_obj_clear_flag(slot, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_clear_flag(slot, LV_OBJ_FLAG_CLICKABLE);
  return slot;
}

void draw_wifi_icon(const hmi::cover::Cover& now) {
  if (g_screen.wifi_icon == nullptr) return;
  lv_obj_clean(g_screen.wifi_icon);
  g_screen.wifi_drawn = now;
  g_screen.wifi_icon_drawn = true;
  if (now.kind == hmi::cover::Kind::kEthernet) {
    lv_obj_t* plug = make_shape(g_screen.wifi_icon, 0, 6, kIconW, 22, kGreen, 5);
    lv_obj_t* text = lv_label_create(plug);
    lv_obj_set_style_text_font(text, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(text, lv_color_hex(kBackground), 0);
    lv_label_set_text(text, "LAN");
    lv_obj_center(text);
    return;
  }
  const int lit = hmi::cover::lit_bars(now);
  const std::uint32_t colour = lit >= 2 ? kGreen : kAmber;
  for (int i = 0; i < hmi::cover::kMostBars; ++i) {
    const int height = 8 + 6 * i;
    make_shape(g_screen.wifi_icon, 7 + 9 * i, 30 - height, 6, height, i < lit ? colour : kOutline, 2);
  }
  if (now.kind == hmi::cover::Kind::kOk) return;
  const bool warning = now.kind == hmi::cover::Kind::kNoServer;
  lv_obj_t* sign = lv_label_create(g_screen.wifi_icon);
  lv_obj_set_pos(sign, 0, 0);
  lv_obj_set_style_text_font(sign, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(sign, lv_color_hex(warning ? kAmber : now.kind == hmi::cover::Kind::kDisconnected ? kRed : kMuted), 0);
  lv_label_set_text(sign, warning ? LV_SYMBOL_WARNING : LV_SYMBOL_CLOSE);
}

// The refresh icon, left of the coverage icon: a touch asks the link to try the server again now. While it tries the arrows are blue; the result stays a few seconds as a tick (the server
// answered) or a cross (it did not), and the icon goes back to rest.
void draw_refresh_icon(hmi::refresh::Phase now) {
  if (g_screen.refresh_icon == nullptr) return;
  lv_obj_clean(g_screen.refresh_icon);
  g_screen.refresh_drawn = now;
  g_screen.refresh_icon_drawn = true;
  lv_obj_t* sign = lv_label_create(g_screen.refresh_icon);
  lv_obj_set_pos(sign, 8, 4);
  lv_obj_set_style_text_font(sign, &lv_font_montserrat_24, 0);
  const std::uint32_t colour = now == hmi::refresh::Phase::kBusy ? kCyan : now == hmi::refresh::Phase::kOk ? kGreen : now == hmi::refresh::Phase::kFailed ? kRed : kMuted;
  lv_obj_set_style_text_color(sign, lv_color_hex(colour), 0);
  lv_label_set_text(sign, now == hmi::refresh::Phase::kOk ? LV_SYMBOL_OK : now == hmi::refresh::Phase::kFailed ? LV_SYMBOL_CLOSE : LV_SYMBOL_REFRESH);
}

void on_refresh_icon(lv_event_t*) {
  server_link::retry_now();
  draw_refresh_icon(server_link::retry_phase());   // the arrows turn blue at once, without waiting for the next look
}

// Twice a second. What comes from the server is drawn from the block of core/view_model.hpp, and only when that block has changed since it was last drawn (or the language has): a
// summary that did not change costs no copy of strings and no redraw. The clock, the voice assistant and the footer are looked at every time, and set only when their text changed.
void refresh(lv_timer_t*) {
  if (!lv_obj_has_flag(g_screen.confirm, LV_OBJ_FLAG_HIDDEN) && hmi::confirm_expired(g_confirm_opened_ms, esp_timer_get_time() / 1000, display::asleep())) hide_confirm();   // the PIN does not wait on a screen nobody is using
  const Context context = g_screen.context ? g_screen.context() : Context{};
  if (!hmi::parse_ack_mode(context.ack, g_screen.ack_mode)) g_screen.ack_mode = hmi::AckMode::kPin;   // a word nobody knows asks for the PIN, the safe way
  const bool words_changed = apply_language(std::string(screen::effective_language(context.language, true)));
  const bool news = server_link::view_changed(g_screen.view_seen, g_screen.view);
  const bool redraw = news || words_changed || !g_screen.drawn;
  g_screen.drawn = true;
  const hmi::ViewModel& view = g_screen.view;
  if (!lv_obj_has_flag(g_screen.confirm, LV_OBJ_FLAG_HIDDEN) && g_screen.pf_wanted) update_preflight();
  update_countdown(context, news, view);
  // the exit and entry delays need the main screen: the person may have to disarm
  if (!lv_obj_has_flag(g_screen.cd_bar, LV_OBJ_FLAG_HIDDEN)) {
    if (ui_network::is_open()) ui_network::close();
    if (settings_ui::is_open()) settings_ui::close();
  }
  if (display::asleep()) screen_net::pin_close();   // a settings session does not outlive the screen
  const int offered = context.setup ? 0 : 1;
  if (offered != g_screen.set_offered) {
    g_screen.set_offered = offered;
    // with no user yet the button is wide and makes the account
    lv_obj_set_pos(g_screen.set_button, offered != 0 ? 608 : 556, 546);
    lv_obj_set_width(g_screen.set_button, offered != 0 ? 160 : 212);
    lv_obj_set_width(g_screen.set_button_label, offered != 0 ? 148 : 200);
    lv_label_set_text(g_screen.set_button_label, text_of(offered != 0 ? "set_button" : "account_button").c_str());
    lv_obj_set_width(g_screen.footer, offered != 0 ? 580 : 528);
  }
  update_camera(context, view);
  // the two icons of the header follow the signal and the try of the link without drawing the page again; the refresh icon has nothing to ask while no server is set up
  {
    const bool asked = view.link != hmi::Link::kNotConfigured;
    const bool answers = view.link == hmi::Link::kOnline || view.link == hmi::Link::kConnecting || view.link == hmi::Link::kDenied;   // a refused login is still an answer
    const hmi::cover::Cover cover = hmi::cover::cover_of(context.wifi_on, context.wifi_joined, context.wifi_rssi, context.ethernet_up, asked, answers, g_screen.shown_bars);
    g_screen.shown_bars = hmi::cover::lit_bars(cover);
    if (!g_screen.wifi_icon_drawn || cover != g_screen.wifi_drawn) draw_wifi_icon(cover);
  }
  if (g_screen.refresh_icon != nullptr) {
    if (view.link == hmi::Link::kNotConfigured) lv_obj_add_flag(g_screen.refresh_icon, LV_OBJ_FLAG_HIDDEN); else lv_obj_clear_flag(g_screen.refresh_icon, LV_OBJ_FLAG_HIDDEN);
    const hmi::refresh::Phase phase = server_link::retry_phase();
    if (!g_screen.refresh_icon_drawn || phase != g_screen.refresh_drawn) draw_refresh_icon(phase);
  }
  const voice_task::View voice = voice_task::view();

  if (redraw) {
    // the mode, in the colour of the worst alarm nobody has seen
    const bool known = view.have_summary;
    set_text(g_screen.mode, !known ? "—" : text_of(view.mode == hmi::Mode::kArmed ? "armed" : "disarmed"));
    std::uint32_t mode_colour = !known || !view.current ? kMuted : view.mode == hmi::Mode::kArmed ? kGreen : kAmber;
    if (known && view.current && view.tone == hmi::Tone::kAlert) mode_colour = kRed;
    lv_obj_set_style_text_color(g_screen.mode, lv_color_hex(mode_colour), 0);

    // the link
    const char* key = link_key(view.link);
    set_text(g_screen.link, *key ? text_of(key) : std::string());
    lv_obj_set_style_text_color(g_screen.link, lv_color_hex(view.link == hmi::Link::kDenied ? kRed : kAmber), 0);

    // the button
    const bool can_act = known && view.current && !view.action_pending;
    set_text(g_screen.arm_label, text_of(!known || view.mode == hmi::Mode::kDisarmed ? "arm" : "disarm"));
    lv_obj_set_style_bg_color(g_screen.arm_button, lv_color_hex(can_act ? (view.mode == hmi::Mode::kArmed ? kAmber : kGreen) : kBorder), 0);

    // the nodes
    char nodes_text[96];
    std::snprintf(nodes_text, sizeof nodes_text, "%s  %d / %d", text_of("nodes").c_str(), view.nodes_online, view.nodes_total);
    set_text(g_screen.nodes, known ? std::string(nodes_text) : std::string());

    // the energy: what the panels make, what the house draws and the battery (nothing until the server sends the block, and a word when no solar equipment reports)
    char energy_text[160] = "";
    if (known && view.energy.reporting) {
      const hmi::EnergyView& e = view.energy;
      int n = std::snprintf(energy_text, sizeof energy_text, "%s %s   %s %s", text_of("energy_solar").c_str(), hmi::power_text(e.pv_w).c_str(), text_of("energy_house").c_str(), hmi::power_text(e.load_w).c_str());
      if (e.has_battery && n > 0 && n < static_cast<int>(sizeof energy_text)) {
        std::snprintf(energy_text + n, sizeof energy_text - static_cast<std::size_t>(n), "\n%s %d %%  %s %s", text_of("energy_battery").c_str(), e.soc_percent,
                      text_of(e.battery_w >= 0 ? "energy_charging" : "energy_discharging").c_str(), hmi::power_text(e.battery_w < 0 ? -e.battery_w : e.battery_w).c_str());
      }
    } else if (known && view.energy.present && !view.energy.reporting && view.link != hmi::Link::kStale) {
      std::snprintf(energy_text, sizeof energy_text, "%s", text_of("energy_none").c_str());
    }
    set_text(g_screen.energy, energy_text);
    lv_obj_set_style_text_color(g_screen.energy, lv_color_hex(view.energy.reporting ? kText : kMuted), 0);

    // the alarms
    char title[96];
    std::snprintf(title, sizeof title, "%s (%d)", text_of("alarms").c_str(), view.alarms_active);
    set_text(g_screen.alarms_title, known ? std::string(title) : text_of("alarms"));
    const bool quiet = known && view.alarm_count == 0;
    if (quiet) lv_obj_clear_flag(g_screen.none, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(g_screen.none, LV_OBJ_FLAG_HIDDEN);
    for (int i = 0; i < kAlarmRows; ++i) {
      if (known && i < static_cast<int>(view.alarm_count)) {
        const hmi::AlarmRowView& line = view.alarms[static_cast<std::size_t>(i)];
        set_text(g_screen.alarm_text[i], alarm_line(line));
        lv_obj_set_style_text_color(g_screen.alarm_text[i], lv_color_hex(line.acknowledged ? kMuted : kText), 0);
        lv_obj_set_style_bg_color(g_screen.alarm_dot[i], lv_color_hex(line.acknowledged ? kMuted : severity_colour(line.severity)), 0);
        lv_obj_clear_flag(g_screen.alarm_row[i], LV_OBJ_FLAG_HIDDEN);
      } else {
        lv_obj_add_flag(g_screen.alarm_row[i], LV_OBJ_FLAG_HIDDEN);
      }
    }
    if (known && view.alarms_unacknowledged > 0) lv_obj_clear_flag(g_screen.ack_button, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(g_screen.ack_button, LV_OBJ_FLAG_HIDDEN);
    set_text(g_screen.version, context.version);
  }

  // the battery of the panel (setting power.enabled, off by default): nothing is drawn while there is no reading
  {
    const power_watch::View power = power_watch::view();
    std::string battery;
    std::uint32_t battery_colour = kMuted;
    if (power.have) {
      battery = text_of("pw_battery") + " " + std::to_string(power.percent) + " %";
      if (power.low) { battery += "  " + text_of("pw_low"); battery_colour = kRed; }
    }
    set_text(g_screen.battery, battery);
    lv_obj_set_style_text_color(g_screen.battery, lv_color_hex(battery_colour), 0);
  }

  std::time_t now = std::time(nullptr);
  char clock_text[16] = "";
  if (now > 1700000000) { std::tm local{}; localtime_r(&now, &local); std::snprintf(clock_text, sizeof clock_text, "%02d:%02d", local.tm_hour, local.tm_min); }
  set_text(g_screen.clock, clock_text);
  set_text(g_screen.zone, clock_text[0] != '\0' ? hmi::zone_label(context.time_zone) : std::string());

  // the voice assistant
  if (!context.voice_enabled) {
    lv_obj_add_flag(g_screen.mic_button, LV_OBJ_FLAG_HIDDEN);
    set_text(g_screen.voice_label, std::string());
  } else {
    lv_obj_clear_flag(g_screen.mic_button, LV_OBJ_FLAG_HIDDEN);
    std::string say;
    switch (voice.state) {
      case voice::State::kListening: say = text_of("voice_listening"); break;
      case voice::State::kThinking: say = text_of("voice_thinking"); break;
      case voice::State::kSpeaking: say = voice.reply.empty() ? text_of("voice_speaking") : voice.reply; break;
      case voice::State::kFailed: say = text_of("voice_failed"); break;
      case voice::State::kOff: say = text_of("voice_off"); break;
      case voice::State::kIdle: say = text_of("voice_idle"); break;
    }
    // The number of the spoken challenge (voice.silence_confirmation = challenge) is shown with its words for as long as the service waits for it, whatever the assistant is doing
    if (!voice.challenge.empty() && voice.state != voice::State::kOff && voice.state != voice::State::kFailed) say = text_of("voice_challenge") + " " + voice.challenge;
    set_text(g_screen.voice_label, say);
    lv_obj_set_style_bg_color(g_screen.mic_button, lv_color_hex(voice.state == voice::State::kListening ? kRed : voice.state == voice::State::kIdle ? kCyan : kAmber), 0);
  }

  // an order that was on its way has been answered: two short notes when it went through, one note when it did not (the footer says why); the volume of the sound settings applies
  if (g_screen.was_pending && !view.action_pending && audio::ready()) audio::beep(view.action_error[0] == '\0' ? audio::Tone::kConfirm : audio::Tone::kNotice);
  if (g_screen.was_pending && !view.action_pending && view.action_error[0] == '\0') { g_screen.done_shown = true; g_screen.done_since_ms = lv_tick_get(); }
  g_screen.was_pending = view.action_pending;

  // the footer: how to set the panel up, or what is wrong
  const std::string action_error(view.action_error);
  std::string footer;
  if (context.setup) {
    footer = text_of("setup_hint");
  } else if (view.link == hmi::Link::kNotConfigured) {
    footer = text_of("server_hint") + " http://" + (context.ip.empty() ? std::string("192.168.4.1") : context.ip) + "/";
  } else if (view.link == hmi::Link::kStale || view.link == hmi::Link::kDenied) {
    footer = text_of(link_key(view.link));
  }
  // a refusal of the PIN stays in the footer for a few seconds, then goes
  if (action_error != g_screen.error_seen || view.action_serial != g_screen.serial_seen) {
    const bool answered = view.action_serial != g_screen.serial_seen;
    g_screen.error_seen = action_error;
    g_screen.serial_seen = view.action_serial;
    g_screen.error_since_ms = lv_tick_get();
    // the server will not arm what defends nothing unless the person says so: it is asked, and the answer goes with the order
    if (answered && action_error == "no_zones") {
      show_confirm(hmi::Mode::kArmed);
      g_screen.confirm_anyway = true;
      lv_label_set_text(g_screen.confirm_text, text_of("confirm_arm_empty").c_str());
    }
  }
  // ... and so does every other reason an order did not go through: a person who gave an order and walked away must know it was not done
  if (!action_error.empty() && lv_tick_elaps(g_screen.error_since_ms) < 8000) {
    const std::string& why = action_error;
    footer = text_of(why == "wrong_pin" ? "pin_wrong" : (why == "pin_locked" || why == "pin_not_set") ? why.c_str() : why == "no_answer" ? "action_no_answer" : why == "remote" ? "action_remote" : why == "no_zones" ? "action_no_zones" : (why == "forbidden" || why == "unauthorized") ? "action_forbidden" : "action_failed");
  }
  // the state of the order the person just gave: on its way, then confirmed for a few seconds (a refusal is the footer above)
  if (view.action_pending) footer = text_of("action_sending");
  else if (g_screen.done_shown && action_error.empty() && lv_tick_elaps(g_screen.done_since_ms) < kOrderDoneShowMs) footer = text_of("action_done");
  set_text(g_screen.footer, footer);


  update_notice(context);
  update_install(context);

  // the server paused the panel or put it in standby: a screen of its own says so (the panel stays connected and answers the server; it shows nothing else and takes no touch), and the bar of
  // "identify" blinks while the server asks the panel to show itself
  const node_control::Status control = node_control::status();
  if (control.state != control::State::kRunning) {
    const bool paused = control.state == control::State::kPaused;
    lv_label_set_text(g_screen.cover_title, text_of(paused ? "node_paused" : "node_standby").c_str());
    lv_label_set_text(g_screen.cover_hint, text_of(paused ? "node_paused_hint" : "node_standby_hint").c_str());
    lv_obj_set_style_text_color(g_screen.cover_title, lv_color_hex(paused ? kAmber : kCyan), 0);
    lv_obj_clear_flag(g_screen.cover, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(g_screen.cover, LV_OBJ_FLAG_HIDDEN);
  }
  g_screen.identify_blink = !g_screen.identify_blink;
  if (control.identifying && g_screen.identify_blink) {
    lv_label_set_text(g_screen.identify_text, text_of("node_identify").c_str());
    lv_obj_clear_flag(g_screen.identify_bar, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(g_screen.identify_bar, LV_OBJ_FLAG_HIDDEN);
  }
}

void build(lv_obj_t* screen_object) {
  lv_obj_set_style_bg_color(screen_object, lv_color_hex(kBackground), 0);
  lv_obj_clear_flag(screen_object, LV_OBJ_FLAG_SCROLLABLE);

  // the top bar
  lv_obj_t* title = make_label(screen_object, Size::kSmall, kCyan, "A.R.M.O.R.");
  lv_obj_set_pos(title, 20, 22);
  g_screen.mode = make_label(screen_object, Size::kLarge, kMuted, "—");
  lv_obj_align(g_screen.mode, LV_ALIGN_TOP_MID, 0, 6);
  g_screen.link = make_label(screen_object, Size::kSmall, kAmber);
  lv_obj_align(g_screen.link, LV_ALIGN_TOP_RIGHT, -230, 22);   // left of the two icons (the refresh and the Wi-Fi coverage icon) that sit before the clock
  lv_label_set_long_mode(g_screen.link, LV_LABEL_LONG_DOT);
  lv_obj_set_width(g_screen.link, 230);
  lv_obj_set_style_text_align(g_screen.link, LV_TEXT_ALIGN_RIGHT, 0);
  g_screen.clock = make_label(screen_object, Size::kNormal, kText);
  lv_obj_align(g_screen.clock, LV_ALIGN_TOP_RIGHT, -20, 6);
  g_screen.zone = make_label(screen_object, Size::kSmall, kMuted);
  lv_obj_set_width(g_screen.zone, 220);
  lv_obj_set_style_text_align(g_screen.zone, LV_TEXT_ALIGN_RIGHT, 0);
  lv_label_set_long_mode(g_screen.zone, LV_LABEL_LONG_DOT);
  lv_obj_align(g_screen.zone, LV_ALIGN_TOP_RIGHT, -20, 40);
  g_screen.battery = make_label(screen_object, Size::kSmall, kMuted);
  lv_obj_set_width(g_screen.battery, 330);
  lv_obj_set_style_text_align(g_screen.battery, LV_TEXT_ALIGN_RIGHT, 0);
  lv_label_set_long_mode(g_screen.battery, LV_LABEL_LONG_DOT);
  lv_obj_align(g_screen.battery, LV_ALIGN_TOP_RIGHT, -250, 48);

  // the refresh icon (a touch asks the link to try the server now) and the Wi-Fi coverage icon, left of the clock
  g_screen.refresh_icon = make_icon_slot(screen_object, kRefreshX);
  lv_obj_add_flag(g_screen.refresh_icon, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_ext_click_area(g_screen.refresh_icon, 6);
  lv_obj_add_event_cb(g_screen.refresh_icon, on_refresh_icon, LV_EVENT_CLICKED, nullptr);
  g_screen.wifi_icon = make_icon_slot(screen_object, kWifiX);
  g_screen.refresh_icon_drawn = false;
  g_screen.wifi_icon_drawn = false;

  // a newer release is out (hidden until one is known)
  g_screen.update_button = make_button(screen_object, 150, 14, 240, 52, kCyan, on_update, &g_screen.update_label, Size::kSmall);
  lv_obj_add_flag(g_screen.update_button, LV_OBJ_FLAG_HIDDEN);

  // the left column: the button, then a card each for the nodes, the energy and the voice assistant
  g_screen.arm_button = make_button(screen_object, 20, 92, 476, 170, kBorder, on_arm, &g_screen.arm_label, Size::kLarge);
  lv_obj_set_style_radius(g_screen.arm_button, 16, 0);
  lv_obj_t* nodes_card = make_panel(screen_object, 20, 274, 476, 70);
  lv_obj_set_style_pad_all(nodes_card, 0, 0);
  make_badge(nodes_card, 12, 10, 48, LV_SYMBOL_LIST, kCyan);
  g_screen.nodes = make_label(nodes_card, Size::kNormal, kText);
  lv_obj_set_pos(g_screen.nodes, 74, 16);
  lv_obj_t* energy_card = make_panel(screen_object, 20, 354, 476, 86);
  lv_obj_set_style_pad_all(energy_card, 0, 0);
  make_sun_badge(energy_card, 12, 16, 52, kAmber);
  g_screen.energy = make_label(energy_card, Size::kSmall, kText);
  lv_obj_set_pos(g_screen.energy, 76, 10);
  lv_obj_set_width(g_screen.energy, 390);
  lv_label_set_long_mode(g_screen.energy, LV_LABEL_LONG_DOT);
  lv_obj_t* voice_card = make_panel(screen_object, 20, 450, 476, 90);
  lv_obj_set_style_pad_all(voice_card, 0, 0);
  g_screen.mic_button = make_button(voice_card, 10, 9, 70, 70, kCyan, on_mic, nullptr, Size::kNormal);
  lv_obj_set_style_radius(g_screen.mic_button, LV_RADIUS_CIRCLE, 0);
  draw_microphone(g_screen.mic_button, 0x06121c);
  g_screen.voice_label = make_label(voice_card, Size::kSmall, kMuted);
  lv_obj_set_pos(g_screen.voice_label, 96, 12);
  lv_obj_set_width(g_screen.voice_label, 370);
  lv_label_set_long_mode(g_screen.voice_label, LV_LABEL_LONG_WRAP);

  // the right column: the alarms
  lv_obj_t* right = make_panel(screen_object, 512, 92, 492, 448);
  make_badge(right, 0, -4, 40, LV_SYMBOL_BELL, kAmber);
  g_screen.alarms_title = make_label(right, Size::kNormal, kText);
  lv_obj_set_pos(g_screen.alarms_title, 52, 0);
  g_screen.none = make_label(right, Size::kNormal, kGreen);
  lv_label_set_text(g_screen.none, "");
  lv_obj_align(g_screen.none, LV_ALIGN_CENTER, 0, -10);
  for (int i = 0; i < kAlarmRows; ++i) {
    lv_obj_t* row = lv_obj_create(right);
    lv_obj_set_pos(row, 0, 44 + i * 49);
    lv_obj_set_size(row, 466, 46);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t* dot = lv_obj_create(row);
    lv_obj_set_size(dot, 12, 12);
    lv_obj_set_pos(dot, 2, 15);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(dot, 0, 0);
    lv_obj_t* label = make_label(row, Size::kSmall, kText);
    lv_obj_set_pos(label, 24, 0);
    lv_obj_set_size(label, 438, 46);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    g_screen.alarm_row[i] = row; g_screen.alarm_dot[i] = dot; g_screen.alarm_text[i] = label;
  }
  g_screen.ack_button = make_button(right, 0, 368, 466, 54, kAmber, on_ack, &g_screen.ack_label, Size::kSmall);
  g_screen.cam_button = make_button(right, 340, 0, 126, 38, kCyan, on_camera_open, &g_screen.cam_button_label, Size::kSmall);   // offered only when camera.enabled is on
  lv_obj_add_flag(g_screen.cam_button, LV_OBJ_FLAG_HIDDEN);

  // the bottom bar
  g_screen.footer = make_label(screen_object, Size::kSmall, kAmber);
  lv_obj_set_pos(g_screen.footer, 20, 548);
  lv_obj_set_width(g_screen.footer, 580);
  lv_label_set_long_mode(g_screen.footer, LV_LABEL_LONG_DOT);
  g_screen.about_button = make_button(screen_object, 780, 546, 140, 44, kBorder, on_about, &g_screen.about_button_label, Size::kSmall);
  lv_obj_set_style_text_color(g_screen.about_button_label, lv_color_hex(kText), 0);
  g_screen.set_button = make_button(screen_object, 608, 546, 160, 44, kBorder, on_settings, &g_screen.set_button_label, Size::kSmall);
  lv_obj_set_style_text_color(g_screen.set_button_label, lv_color_hex(kText), 0);
  lv_obj_set_style_text_align(g_screen.set_button_label, LV_TEXT_ALIGN_CENTER, 0);   // the label is given a width
  g_screen.version = make_label(screen_object, Size::kSmall, kMuted);
  lv_obj_align(g_screen.version, LV_ALIGN_BOTTOM_RIGHT, -20, -12);

  // the camera picture: it covers the screen while it is open
  g_screen.cam_panel = lv_obj_create(screen_object);
  lv_obj_set_size(g_screen.cam_panel, kScreenWidth, kScreenHeight);
  lv_obj_set_pos(g_screen.cam_panel, 0, 0);
  lv_obj_set_style_bg_color(g_screen.cam_panel, lv_color_hex(0x000000), 0);
  lv_obj_set_style_bg_opa(g_screen.cam_panel, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(g_screen.cam_panel, 0, 0);
  lv_obj_set_style_radius(g_screen.cam_panel, 0, 0);
  lv_obj_clear_flag(g_screen.cam_panel, LV_OBJ_FLAG_SCROLLABLE);
  g_screen.cam_image = lv_image_create(g_screen.cam_panel);
  lv_obj_add_flag(g_screen.cam_image, LV_OBJ_FLAG_HIDDEN);
  g_screen.cam_note = make_label(g_screen.cam_panel, Size::kNormal, kMuted);
  lv_obj_align(g_screen.cam_note, LV_ALIGN_CENTER, 0, -20);
  g_screen.cam_close = make_button(g_screen.cam_panel, 760, 510, 240, 70, kBorder, on_camera_close, &g_screen.cam_close_label, Size::kNormal);
  lv_obj_set_style_text_color(g_screen.cam_close_label, lv_color_hex(kText), 0);
  lv_obj_add_flag(g_screen.cam_panel, LV_OBJ_FLAG_HIDDEN);

  // the Settings menu: it covers the screen while it is open (built when it opens), under the About and the keyboard pages
  g_screen.set_panel = lv_obj_create(screen_object);
  lv_obj_set_size(g_screen.set_panel, kScreenWidth, kScreenHeight);
  lv_obj_set_pos(g_screen.set_panel, 0, 0);
  lv_obj_set_style_bg_color(g_screen.set_panel, lv_color_hex(kBackground), 0);
  lv_obj_set_style_bg_opa(g_screen.set_panel, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(g_screen.set_panel, 0, 0);
  lv_obj_set_style_radius(g_screen.set_panel, 0, 0);
  lv_obj_set_style_pad_all(g_screen.set_panel, 0, 0);
  lv_obj_clear_flag(g_screen.set_panel, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(g_screen.set_panel, LV_OBJ_FLAG_HIDDEN);

  // the About page: it covers the screen while it is open (built when it opens)
  g_screen.about_panel = lv_obj_create(screen_object);
  lv_obj_set_size(g_screen.about_panel, kScreenWidth, kScreenHeight);
  lv_obj_set_pos(g_screen.about_panel, 0, 0);
  lv_obj_set_style_bg_color(g_screen.about_panel, lv_color_hex(kBackground), 0);
  lv_obj_set_style_bg_opa(g_screen.about_panel, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(g_screen.about_panel, 0, 0);
  lv_obj_set_style_radius(g_screen.about_panel, 0, 0);
  lv_obj_clear_flag(g_screen.about_panel, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(g_screen.about_panel, LV_OBJ_FLAG_HIDDEN);

  // the network page: it covers the screen while it is open (built when it opens)
  g_screen.net_panel = lv_obj_create(screen_object);
  lv_obj_set_size(g_screen.net_panel, kScreenWidth, kScreenHeight);
  lv_obj_set_pos(g_screen.net_panel, 0, 0);
  lv_obj_set_style_bg_color(g_screen.net_panel, lv_color_hex(kBackground), 0);
  lv_obj_set_style_bg_opa(g_screen.net_panel, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(g_screen.net_panel, 0, 0);
  lv_obj_set_style_radius(g_screen.net_panel, 0, 0);
  lv_obj_set_style_pad_all(g_screen.net_panel, 0, 0);
  lv_obj_clear_flag(g_screen.net_panel, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(g_screen.net_panel, LV_OBJ_FLAG_HIDDEN);

  // the question before arming or disarming: it covers everything
  g_screen.confirm = lv_obj_create(screen_object);
  lv_obj_set_size(g_screen.confirm, kScreenWidth, kScreenHeight);
  lv_obj_set_pos(g_screen.confirm, 0, 0);
  lv_obj_set_style_bg_color(g_screen.confirm, lv_color_hex(0x000000), 0);
  lv_obj_set_style_bg_opa(g_screen.confirm, LV_OPA_80, 0);
  lv_obj_set_style_border_width(g_screen.confirm, 0, 0);
  lv_obj_clear_flag(g_screen.confirm, LV_OBJ_FLAG_SCROLLABLE);
  g_screen.confirm_text = make_label(g_screen.confirm, Size::kLarge, kText);
  lv_obj_align(g_screen.confirm_text, LV_ALIGN_CENTER, 0, -60);
  g_screen.confirm_yes = make_button(g_screen.confirm, 220, 376, 220, 110, kGreen, on_yes, &g_screen.confirm_yes_label, Size::kNormal);
  g_screen.confirm_no = make_button(g_screen.confirm, 584, 376, 220, 110, kBorder, on_no, &g_screen.confirm_no_label, Size::kNormal);
  lv_obj_set_style_text_color(g_screen.confirm_no_label, lv_color_hex(kText), 0);
  g_screen.pf_text = make_label(g_screen.confirm, Size::kSmall, kText);   // the check before arming, under the question
  lv_obj_set_width(g_screen.pf_text, 880);
  lv_label_set_long_mode(g_screen.pf_text, LV_LABEL_LONG_WRAP);
  lv_obj_align(g_screen.pf_text, LV_ALIGN_TOP_MID, 0, 90);
  lv_obj_add_flag(g_screen.pf_text, LV_OBJ_FLAG_HIDDEN);
  g_screen.pin_prompt = make_label(g_screen.confirm, Size::kSmall, kMuted);
  lv_obj_align(g_screen.pin_prompt, LV_ALIGN_TOP_MID, 0, 66);
  g_screen.pin_dots = make_label(g_screen.confirm, Size::kLarge, kText);
  lv_obj_align(g_screen.pin_dots, LV_ALIGN_TOP_MID, 0, 98);
  {
    const char layout[4][3] = {{'1', '2', '3'}, {'4', '5', '6'}, {'7', '8', '9'}, {'C', '0', '<'}};
    for (int row = 0; row < 4; ++row) {
      for (int column = 0; column < 3; ++column) {
        lv_obj_t* button = lv_button_create(g_screen.confirm);
        lv_obj_set_pos(button, 332 + column * 125, 148 + row * 82);
        lv_obj_set_size(button, 110, 74);
        lv_obj_set_style_bg_color(button, lv_color_hex(kBorder), 0);
        lv_obj_set_style_radius(button, 10, 0);
        lv_obj_set_style_shadow_width(button, 0, 0);
        lv_obj_add_event_cb(button, on_key, LV_EVENT_CLICKED, reinterpret_cast<void*>(static_cast<std::intptr_t>(layout[row][column])));
        const char shown[2] = {layout[row][column], 0};
        lv_obj_t* label = make_label(button, Size::kNormal, kText, shown);
        lv_obj_center(label);
        g_screen.keys.push_back(button);
      }
    }
  }
  lv_obj_add_flag(g_screen.confirm, LV_OBJ_FLAG_HIDDEN);

  // the countdown of the exit and entry delays: a bar over everything but the screens of a paused panel
  g_screen.cd_bar = lv_obj_create(screen_object);
  lv_obj_set_size(g_screen.cd_bar, kScreenWidth, 62);
  lv_obj_set_pos(g_screen.cd_bar, 0, 0);
  lv_obj_set_style_bg_color(g_screen.cd_bar, lv_color_hex(kAmber), 0);
  lv_obj_set_style_bg_opa(g_screen.cd_bar, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(g_screen.cd_bar, 0, 0);
  lv_obj_set_style_radius(g_screen.cd_bar, 0, 0);
  lv_obj_clear_flag(g_screen.cd_bar, LV_OBJ_FLAG_SCROLLABLE);
  g_screen.cd_label = make_label(g_screen.cd_bar, Size::kLarge, 0x06121c);
  lv_obj_center(g_screen.cd_label);
  lv_obj_add_flag(g_screen.cd_bar, LV_OBJ_FLAG_HIDDEN);

  // the screen of a paused panel or one in standby: it covers everything, including the question above
  g_screen.cover = lv_obj_create(screen_object);
  lv_obj_set_size(g_screen.cover, kScreenWidth, kScreenHeight);
  lv_obj_set_pos(g_screen.cover, 0, 0);
  lv_obj_set_style_bg_color(g_screen.cover, lv_color_hex(kBackground), 0);
  lv_obj_set_style_bg_opa(g_screen.cover, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(g_screen.cover, 0, 0);
  lv_obj_set_style_radius(g_screen.cover, 0, 0);
  lv_obj_clear_flag(g_screen.cover, LV_OBJ_FLAG_SCROLLABLE);
  g_screen.cover_title = make_label(g_screen.cover, Size::kLarge, kAmber);
  lv_obj_align(g_screen.cover_title, LV_ALIGN_CENTER, 0, -70);
  g_screen.cover_hint = make_label(g_screen.cover, Size::kNormal, kMuted);
  lv_obj_set_width(g_screen.cover_hint, 860);
  lv_label_set_long_mode(g_screen.cover_hint, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_align(g_screen.cover_hint, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(g_screen.cover_hint, LV_ALIGN_CENTER, 0, 30);
  lv_obj_add_flag(g_screen.cover, LV_OBJ_FLAG_HIDDEN);

  // the cover of an install of a new firmware (only while one runs)
  g_screen.ota_cover = lv_obj_create(screen_object);
  lv_obj_set_size(g_screen.ota_cover, kScreenWidth, kScreenHeight);
  lv_obj_set_pos(g_screen.ota_cover, 0, 0);
  lv_obj_set_style_bg_color(g_screen.ota_cover, lv_color_hex(kBackground), 0);
  lv_obj_set_style_bg_opa(g_screen.ota_cover, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(g_screen.ota_cover, 0, 0);
  lv_obj_set_style_radius(g_screen.ota_cover, 0, 0);
  lv_obj_clear_flag(g_screen.ota_cover, LV_OBJ_FLAG_SCROLLABLE);
  g_screen.ota_title = make_label(g_screen.ota_cover, Size::kNormal, kText);
  lv_obj_set_width(g_screen.ota_title, 940);
  lv_obj_set_style_text_align(g_screen.ota_title, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(g_screen.ota_title, LV_ALIGN_CENTER, 0, -130);
  g_screen.ota_figure = make_label(g_screen.ota_cover, Size::kLarge, kCyan);
  lv_obj_align(g_screen.ota_figure, LV_ALIGN_CENTER, 0, -50);
  g_screen.ota_bar = lv_bar_create(g_screen.ota_cover);
  lv_obj_set_size(g_screen.ota_bar, 700, 26);
  lv_bar_set_range(g_screen.ota_bar, 0, 100);
  lv_obj_set_style_bg_color(g_screen.ota_bar, lv_color_hex(kBorder), LV_PART_MAIN);
  lv_obj_set_style_bg_color(g_screen.ota_bar, lv_color_hex(kCyan), LV_PART_INDICATOR);
  lv_obj_align(g_screen.ota_bar, LV_ALIGN_CENTER, 0, 30);
  g_screen.ota_note = make_label(g_screen.ota_cover, Size::kSmall, kAmber);
  lv_obj_set_width(g_screen.ota_note, 860);
  lv_label_set_long_mode(g_screen.ota_note, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_align(g_screen.ota_note, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(g_screen.ota_note, LV_ALIGN_CENTER, 0, 100);
  lv_obj_add_flag(g_screen.ota_cover, LV_OBJ_FLAG_HIDDEN);

  // the bar of "identify": blinks at the top of everything for the seconds the server asked (never a sound)
  g_screen.identify_bar = lv_obj_create(screen_object);
  lv_obj_set_size(g_screen.identify_bar, kScreenWidth, 70);
  lv_obj_set_pos(g_screen.identify_bar, 0, 0);
  lv_obj_set_style_bg_color(g_screen.identify_bar, lv_color_hex(kAmber), 0);
  lv_obj_set_style_bg_opa(g_screen.identify_bar, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(g_screen.identify_bar, 0, 0);
  lv_obj_set_style_radius(g_screen.identify_bar, 0, 0);
  lv_obj_clear_flag(g_screen.identify_bar, LV_OBJ_FLAG_SCROLLABLE);
  g_screen.identify_text = make_label(g_screen.identify_bar, Size::kNormal, 0x06121c);
  lv_obj_center(g_screen.identify_text);
  lv_obj_add_flag(g_screen.identify_bar, LV_OBJ_FLAG_HIDDEN);
}
// The start screen: that this is A.R.M.O.R. and which kind of node it is, over everything for a few seconds. Its words are not kept with the other labels: the object goes away.
constexpr std::uint32_t kSplashMs = 2500;

void remove_splash(lv_timer_t* timer) {
  lv_obj_delete(static_cast<lv_obj_t*>(lv_timer_get_user_data(timer)));
  lv_timer_delete(timer);
}

void show_splash(lv_obj_t* screen_object, const Context& context) {
  lv_obj_t* splash = lv_obj_create(screen_object);
  lv_obj_set_size(splash, kScreenWidth, kScreenHeight);
  lv_obj_set_pos(splash, 0, 0);
  lv_obj_set_style_bg_color(splash, lv_color_hex(kBackground), 0);
  lv_obj_set_style_bg_opa(splash, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(splash, 0, 0);
  lv_obj_set_style_radius(splash, 0, 0);
  lv_obj_clear_flag(splash, LV_OBJ_FLAG_SCROLLABLE);
  const auto line = [splash, &context](int y, Size size, std::uint32_t colour, const std::string& text) {
    lv_obj_t* label = lv_label_create(splash);
    lv_label_set_text(label, text.c_str());
    lv_obj_set_style_text_color(label, lv_color_hex(colour), 0);
    lv_obj_set_style_text_font(label, font_for(context.language, size), 0);
    lv_obj_align(label, LV_ALIGN_CENTER, 0, y);
  };
  // the emblem of the family, as on the banners, and the name under it; its rings turn while the picture is up
  lv_obj_set_style_bg_color(splash, lv_color_hex(armor::brand::kInk), 0);
  lv_obj_set_style_pad_all(splash, 0, 0);
  armor::brand::backdrop(splash, kScreenWidth, kScreenHeight);
  armor::brand::emblem(splash, kScreenWidth / 2, 214, 448, true, false);
  line(120, Size::kLarge, kText, "A.R.M.O.R.");
  line(180, Size::kNormal, armor::brand::kGreen, text_of("splash_kind"));
  line(240, Size::kSmall, kMuted, context.version);
  lv_timer_create(remove_splash, kSplashMs, splash);
}
}  // namespace

bool start(std::function<Context()> context) {
  if (display::handle() == nullptr) return false;
  if (!display::lock(2000)) { ESP_LOGE(kTag, "LVGL is busy"); return false; }
  g_screen.context = std::move(context);
  g_screen.language = "";
  build(lv_screen_active());
  g_screen.language = "";
  refresh(nullptr);
  lv_timer_create(refresh, 500, nullptr);
  show_splash(lv_screen_active(), g_screen.context ? g_screen.context() : Context{});
  display::unlock();
  ESP_LOGI(kTag, "the screen is drawn");
  return true;
}

}  // namespace armor::ui
