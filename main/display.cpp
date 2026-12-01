// ARMOR-NODE-HMI - the screen. The panel is the 1024x600 MIPI-DSI one of the Guition JC1060P470C; the board code (screen, LVGL, touch, backlight) is components/p4_board, the
// same driver the solar screen of the family uses. Here: the brightness, the sleep of the screen and the touch that wakes it.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D). GPL-3.0-or-later.
#include "display.hpp"

#include <atomic>
#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "esp_timer.h"
#include "board_io.hpp"
#include "p4_board.h"
#include "core/board_s3.hpp"

namespace armor::display {
namespace {
constexpr char kTag[] = "armor-display";
lv_display_t* g_display = nullptr;
std::atomic<int> g_brightness{80};
std::atomic<bool> g_asleep{false};
std::atomic<std::int64_t> g_last_activity_ms{0};

std::int64_t now_ms() { return esp_timer_get_time() / 1000; }

// Any touch counts as activity: LVGL tells us through the input device's read.
// The touch that wakes a sleeping screen only wakes it: the widget under the finger would otherwise get it too (the screen is dark, nobody sees what was pressed), so the input device
// waits for the finger to be lifted before it presses anything.
void on_touch_event(lv_event_t* event) {
  g_last_activity_ms = now_ms();
  if (g_asleep) {
    wake();
    lv_indev_wait_release(lv_event_get_indev(event));
  }
}
}  // namespace

bool start() {
  const bool bus_ok = boardio::init();   // the touch needs the bus; the screen does not
  const esp_err_t panel = board_display_start();
  if (panel != ESP_OK) { ESP_LOGE(kTag, "the screen could not be started: %s", esp_err_to_name(panel)); return false; }
  const esp_err_t drawing = board_lvgl_start(&g_display);
  if (drawing != ESP_OK) { ESP_LOGE(kTag, "LVGL could not be started: %s", esp_err_to_name(drawing)); return false; }
  lv_indev_t* pointer = nullptr;
  int address = 0;
  if (!bus_ok || !lvgl_port_lock(2000)) {
    ESP_LOGW(kTag, "no touch: the screen only shows");
  } else {
    if (board_touch_start(g_display, &address, &pointer) == ESP_OK && pointer != nullptr) lv_indev_add_event_cb(pointer, on_touch_event, LV_EVENT_PRESSED, nullptr);
    else ESP_LOGW(kTag, "no touch: the screen only shows");
    lvgl_port_unlock();
  }
  g_last_activity_ms = now_ms();
  ESP_LOGI(kTag, "the screen is up (%dx%d)", board::kLcdWidth, board::kLcdHeight);
  return true;
}

bool lock(int timeout_ms) { return lvgl_port_lock(timeout_ms); }
void unlock() { lvgl_port_unlock(); }
lv_display_t* handle() { return g_display; }

void set_brightness(int percent) {
  g_brightness = percent;
  if (!g_asleep) boardio::set_backlight(percent);
}

void wake() {
  g_last_activity_ms = now_ms();
  if (g_asleep.exchange(false)) boardio::set_backlight(g_brightness);
}

bool asleep() { return g_asleep; }

void tick_sleep(int sleep_s) {
  if (sleep_s <= 0 || g_asleep) return;
  if (now_ms() - g_last_activity_ms > static_cast<std::int64_t>(sleep_s) * 1000) {
    g_asleep = true;
    boardio::set_backlight(0);
  }
}

}  // namespace armor::display
