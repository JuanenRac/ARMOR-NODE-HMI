// ARMOR-NODE-HMI - the task watchdog of the chip set to PANIC over the drawing task. The rules are core/screen_watchdog.hpp's, tested on a computer. NOT VERIFIED ON A BOARD.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include "screen_watchdog.hpp"

#include <atomic>

#include "esp_log.h"
#include "esp_task_wdt.h"
#include "sdkconfig.h"

namespace armor::screenwatch {
namespace {
constexpr const char* kTag = "armor-screen-wdt";
#ifdef CONFIG_FREERTOS_NUMBER_OF_CORES
constexpr std::uint32_t kCoreMask = (1u << CONFIG_FREERTOS_NUMBER_OF_CORES) - 1u;
#else
constexpr std::uint32_t kCoreMask = 3u;
#endif
std::atomic<bool> g_on{false};
bool g_joined = false;   // only the drawing task touches it
}  // namespace

void start(bool enabled, int seconds) {
  const std::uint32_t limit = timeout_ms(enabled, seconds);
  if (limit == 0) return;
  esp_task_wdt_config_t config{};
  config.timeout_ms = limit;
  config.idle_core_mask = kCoreMask;
  config.trigger_panic = true;
  esp_err_t result = esp_task_wdt_reconfigure(&config);
  if (result == ESP_ERR_INVALID_STATE) result = esp_task_wdt_init(&config);   // the build did not start it
  if (result != ESP_OK) {
    ESP_LOGE(kTag, "the task watchdog could not be set to panic: %s", esp_err_to_name(result));
    return;
  }
  g_on.store(true);
  ESP_LOGW(kTag, "the task watchdog restarts the node when the screen stops for %u s (system.watchdog_guard)", static_cast<unsigned>(limit / 1000u));
}

void report() {
  switch (step(g_on.load(), g_joined)) {
    case Step::kNothing: return;
    case Step::kJoin:
      if (esp_task_wdt_add(nullptr) == ESP_OK) g_joined = true;
      else ESP_LOGE(kTag, "the drawing task could not join the watched tasks");
      return;
    case Step::kReport: esp_task_wdt_reset(); return;
  }
}

}  // namespace armor::screenwatch
