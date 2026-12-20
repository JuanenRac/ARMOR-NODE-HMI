// ARMOR-NODE-HMI screen simulator - draws the real screen (main/ui.cpp, LVGL 9, 1024x600) on a computer and writes one picture per language and scene as a PPM file.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
//
//   armor_hmi_screen_sim OUTPUT_DIR [language ...]       writes OUTPUT_DIR/<language>_<scene>.ppm (all eight languages when none is named)
//
// Evidence: simulator. The pictures show what the code draws with a stand-in server; nothing here has run on the panel. The screen is the one of the firmware: the same source file, the
// same fonts, the same words (core/screen_text.hpp); only the link to the server, the battery gauge, the voice assistant and the display driver are in memory (stubs.cpp).
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "lvgl.h"
#include "scene.hpp"
#include "ui.hpp"

namespace {
constexpr int kWidth = 1024, kHeight = 600;
std::uint16_t g_buffer[kWidth * kHeight];   // what LVGL draws into
std::uint16_t g_frame[kWidth * kHeight];    // the last full picture
std::uint32_t g_tick_ms = 0;
int g_px = 0, g_py = 0;
bool g_pressed = false;
armor::ui::Context g_context;

std::uint32_t tick_cb() { return g_tick_ms; }

void flush_cb(lv_display_t* display, const lv_area_t*, std::uint8_t* pixels) {
  std::memcpy(g_frame, pixels, sizeof g_frame);
  lv_display_flush_ready(display);
}

void pointer_cb(lv_indev_t*, lv_indev_data_t* data) {
  data->point.x = g_px;
  data->point.y = g_py;
  data->state = g_pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

void advance(int ms) {
  for (int spent = 0; spent < ms; spent += 10) {
    g_tick_ms += 10;
    sim::g_now_us += 10'000;
    lv_timer_handler();
  }
}

void touch(int x, int y) {
  g_px = x;
  g_py = y;
  g_pressed = true;
  advance(120);
  g_pressed = false;
  advance(120);
}

bool save(const std::string& directory, const std::string& language, const char* scene) {
  lv_refr_now(nullptr);
  const std::string path = directory + "/" + language + "_" + scene + ".ppm";
  std::FILE* file = std::fopen(path.c_str(), "wb");
  if (file == nullptr) {
    std::fprintf(stderr, "cannot write %s\n", path.c_str());
    return false;
  }
  std::fprintf(file, "P6\n%d %d\n255\n", kWidth, kHeight);
  std::vector<std::uint8_t> row(kWidth * 3);
  for (int y = 0; y < kHeight; ++y) {
    for (int x = 0; x < kWidth; ++x) {
      const std::uint16_t p = g_frame[y * kWidth + x];
      row[x * 3 + 0] = static_cast<std::uint8_t>(((p >> 11) & 0x1F) * 255 / 31);
      row[x * 3 + 1] = static_cast<std::uint8_t>(((p >> 5) & 0x3F) * 255 / 63);
      row[x * 3 + 2] = static_cast<std::uint8_t>((p & 0x1F) * 255 / 31);
    }
    std::fwrite(row.data(), 1, row.size(), file);
  }
  std::fclose(file);
  return true;
}

armor::hmi::AlarmLine alarm(const char* id, const char* code, armor::hmi::Severity severity) {
  armor::hmi::AlarmLine line;
  line.id = id;
  line.code = code;
  line.severity = severity;
  line.source_type = "node";
  line.source_id = "radar-1";
  line.raised_at = "2026-01-01T09:30:00Z";
  return line;
}

void online(armor::hmi::Mode mode, int nodes_online, int nodes_total, std::vector<armor::hmi::AlarmLine> alarms) {
  using namespace armor::hmi;
  sim::Scene& scene = sim::g_scene;
  scene.link = Link::kOnline;
  scene.have_summary = true;
  scene.current = true;
  scene.summary = Summary{};
  scene.summary.mode = mode;
  scene.summary.nodes_online = nodes_online;
  scene.summary.nodes_total = nodes_total;
  scene.summary.alarms = std::move(alarms);
  scene.summary.alarms_active = static_cast<int>(scene.summary.alarms.size());
  scene.summary.alarms_unacknowledged = scene.summary.alarms_active;
  scene.summary.energy.present = true;
  scene.summary.energy.reporting = true;
  scene.summary.energy.pv_w = 2400;
  scene.summary.energy.load_w = 650;
  scene.summary.energy.has_battery = true;
  scene.summary.energy.battery_w = 900;
  scene.summary.energy.soc_percent = 78;
  sim::publish();
}

// The header icons: the Wi-Fi coverage (three bars, four, one weak bar) and the refresh icon at rest, under way and failed.
void header_icons(int rssi, armor::hmi::refresh::Phase phase) {
  g_context.wifi_on = true;
  g_context.wifi_joined = true;
  g_context.wifi_rssi = rssi;
  sim::g_scene.refresh = phase;
}

void scene_disarmed() {
  using namespace armor::hmi;
  header_icons(-60, refresh::Phase::kIdle);
  online(Mode::kDisarmed, 4, 5, {alarm("a1", "door_open", Severity::kWarning), alarm("a2", "node_down", Severity::kHigh)});
}
void scene_armed() {
  header_icons(-50, armor::hmi::refresh::Phase::kBusy);
  online(armor::hmi::Mode::kArmed, 5, 5, {});
}
void scene_alarm() {
  using namespace armor::hmi;
  header_icons(-80, refresh::Phase::kFailed);
  online(Mode::kArmed, 5, 5, {alarm("b1", "intrusion", Severity::kCritical), alarm("b2", "smoke", Severity::kCritical), alarm("b3", "camera_down", Severity::kWarning)});
}

bool take_language(const std::string& directory, const std::string& language) {
  g_context = armor::ui::Context{};
  g_context.language = language;
  g_context.version = "0.0.0";
  g_context.ip = "192.168.1.50";
  g_context.about = [] {
    return std::vector<std::pair<std::string, std::string>>{
        {"about_version", "0.0.0 (Jan  1 2026)"}, {"about_idf", "v5.5.5"}, {"about_image", "3f9a0c71d2b8e456"}, {"about_key", "664478b12a8799ab"}, {"about_board", "jc1060-rev3"},
        {"about_chip", "ESP32-P4 v1.3, 2 cores"}, {"about_memory", "16 MB flash, 32 MB PSRAM, 312 KB"}, {"about_mac", "30:ED:A0:12:34:56"}, {"about_address", "192.168.1.50"},
        {"about_wifi_net", "Casa"}, {"about_wifi_signal", "-60 dBm"}, {"about_radio", "2.0.1"}, {"about_uptime", "3 d 04:12"}};
  };
  g_context.time_zone = "CET-1CEST,M3.5.0,M10.5.0/3";
  g_context.voice_enabled = true;
  g_context.wake_name = "armor";
  const armor::hmi::ViewBoard board = sim::g_scene.board;   // the generation of the news goes on counting from one language to the next
  sim::g_scene = sim::Scene{};
  sim::g_scene.board = board;
  bool ok = true;

  // a panel that has no user yet: the screen only says how to set it up
  g_context.setup = true;
  sim::publish();
  advance(1200);
  ok = save(directory, language, "setup") && ok;
  touch(662, 568);   // "Create account"
  advance(500);
  ok = save(directory, language, "account") && ok;
  touch(718, 32);    // "Back"
  advance(500);
  g_context.setup = false;

  scene_disarmed();
  advance(1200);
  ok = save(directory, language, "disarmed") && ok;

  // Settings: the PIN first, then each section
  touch(688, 568);
  advance(500);
  ok = save(directory, language, "set_pin") && ok;
  touch(810, 440);   // "OK"
  advance(600);
  const char* sections[] = {"set_network", "set_sound", "set_alarms", "set_cameras", "set_server", "set_card", "set_updates", "set_system"};
  for (int i = 0; i < 8; ++i) {
    touch(142, 97 + i * 65);
    advance(500);
    ok = save(directory, language, sections[i]) && ok;
  }
  // the network page from its section: the form, the form with a keyboard and the networks found
  touch(142, 97);
  advance(500);
  touch(456, 102);
  advance(600);
  ok = save(directory, language, "net_form") && ok;
  touch(850, 160);   // the address field: the keyboard of digits
  advance(400);
  ok = save(directory, language, "net_keyboard") && ok;
  touch(453, 161);   // "Search"
  advance(600);
  ok = save(directory, language, "net_search") && ok;
  touch(253, 170);   // "Back" of the list
  advance(300);
  touch(718, 32);    // "Back" of the page
  advance(500);
  touch(142, 97 + 7 * 65);   // System, then the Web page, and back
  advance(500);
  touch(811, 223);
  advance(600);
  ok = save(directory, language, "web") && ok;
  touch(914, 32);
  advance(500);
  touch(914, 32);    // "Back" of Settings
  advance(500);
  touch(850, 568);   // the About page, and back
  advance(300);
  ok = save(directory, language, "about") && ok;
  touch(170, 550);
  advance(300);

  touch(257, 177);   // the button to arm: the screen asks first
  advance(300);
  ok = save(directory, language, "confirm") && ok;
  touch(584 + 110, 376 + 55);   // "No"
  advance(300);

  scene_armed();
  advance(1200);
  ok = save(directory, language, "armed") && ok;

  scene_alarm();
  advance(1200);
  ok = save(directory, language, "alarm") && ok;

  sim::g_scene.control.state = armor::control::State::kPaused;
  advance(1200);
  ok = save(directory, language, "paused") && ok;
  sim::g_scene.control.state = armor::control::State::kRunning;
  advance(600);

  // a newer release is known: the header offers it
  scene_disarmed();
  sim::g_scene.check.state = "done";
  sim::g_scene.check.result.update_available = true;
  sim::g_scene.check.result.latest_version = "9.9.9";
  advance(1200);
  ok = save(directory, language, "update") && ok;

  // its install, half way, and one that fails
  sim::g_scene.install.state = "downloading";
  sim::g_scene.install.got = 1'100'000;
  sim::g_scene.install.total = 2'200'000;
  advance(1200);
  ok = save(directory, language, "installing") && ok;
  sim::g_scene.install.state = "failed";
  sim::g_scene.install.error = "bad_signature";
  advance(1200);
  ok = save(directory, language, "install_failed") && ok;
  sim::g_scene.install = {};
  sim::g_scene.check = {};
  advance(600);
  return ok;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: armor_hmi_screen_sim OUTPUT_DIR [language ...]\n");
    return 2;
  }
  const std::string directory = argv[1];
  std::vector<std::string> languages;
  for (int i = 2; i < argc; ++i) languages.emplace_back(argv[i]);
  if (languages.empty()) languages = {"en", "es", "de", "fr", "it", "ja", "zh", "pt"};

  lv_init();
  lv_tick_set_cb(tick_cb);
  lv_display_t* display = lv_display_create(kWidth, kHeight);
  lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
  lv_display_set_buffers(display, g_buffer, nullptr, sizeof g_buffer, LV_DISPLAY_RENDER_MODE_FULL);
  lv_display_set_flush_cb(display, flush_cb);
  lv_indev_t* pointer = lv_indev_create();
  lv_indev_set_type(pointer, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(pointer, pointer_cb);

  if (!armor::ui::start([] { return g_context; })) {
    std::fprintf(stderr, "the screen could not be built\n");
    return 1;
  }
  bool ok = true;
  g_context.language = "en";
  advance(600);
  ok = save(directory, "en", "splash") && ok;
  advance(2600);   // the start screen is gone before the first picture of a language
  for (const std::string& language : languages) ok = take_language(directory, language) && ok;
  std::printf("SCREENS=%s languages=%zu\n", ok ? "PASS" : "FAIL", languages.size());
  return ok ? 0 : 1;
}
