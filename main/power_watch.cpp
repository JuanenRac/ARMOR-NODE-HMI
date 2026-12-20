// ARMOR-NODE-HMI - the battery of the panel (see power_watch.hpp). NOT VERIFIED ON A BOARD.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include "power_watch.hpp"

#include <mutex>

#include "driver/gpio.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "entropy.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "node_store.hpp"

namespace armor::power_watch {
namespace {

constexpr const char* kTag = "armor-power";
constexpr int kBatteryPin = 53;   // the middle of the divider 68 k / 100 k of the battery connector
constexpr int kSamples = 16;
constexpr int kTurnMs = 5000;

std::mutex g_lock;
View g_view;   // under g_lock
battery_level::Gauge g_gauge;   // only the task, like what follows
adc_oneshot_unit_handle_t g_unit = nullptr;
adc_cali_handle_t g_calibration = nullptr;
adc_channel_t g_channel = ADC_CHANNEL_0;
bool g_tried = false, g_ready = false;

bool open() {
  if (g_tried) return g_ready;
  g_tried = true;
  adc_unit_t unit = ADC_UNIT_1;
  if (adc_oneshot_io_to_channel(kBatteryPin, &unit, &g_channel) != ESP_OK) return false;
  adc_oneshot_unit_init_cfg_t init{};
  init.unit_id = unit;
  init.ulp_mode = ADC_ULP_MODE_DISABLE;
  if (adc_oneshot_new_unit(&init, &g_unit) != ESP_OK) return false;
  adc_oneshot_chan_cfg_t channel{};
  channel.atten = ADC_ATTEN_DB_12;
  channel.bitwidth = ADC_BITWIDTH_DEFAULT;
  if (adc_oneshot_config_channel(g_unit, g_channel, &channel) != ESP_OK) return false;
#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
  adc_cali_curve_fitting_config_t cali{};
  cali.unit_id = unit;
  cali.chan = g_channel;
  cali.atten = ADC_ATTEN_DB_12;
  cali.bitwidth = ADC_BITWIDTH_DEFAULT;
  if (adc_cali_create_scheme_curve_fitting(&cali, &g_calibration) != ESP_OK) g_calibration = nullptr;
#endif
  if (g_calibration == nullptr) ESP_LOGW(kTag, "no calibration of the converter in this chip: the voltage is rough");
  g_ready = true;
  return true;
}

// The millivolts at the pin, the mean of a few readings; -1 when it cannot be read.
int pin_mv() {
  long sum = 0;
  for (int i = 0; i < kSamples; ++i) {
    int raw = 0;
    if (adc_oneshot_read(g_unit, g_channel, &raw) != ESP_OK) return -1;
    sum += raw;
  }
  const int raw = static_cast<int>(sum / kSamples);
  int millivolts = 0;
  if (g_calibration != nullptr && adc_cali_raw_to_voltage(g_calibration, raw, &millivolts) == ESP_OK) return millivolts;
  return raw * 3100 / 4095;
}

void turn() {
  config::Power power;
  store::with_settings([&power](const config::Settings& s) { power = s.power; });
  View next;
  if (power.enabled && open()) {
    const std::lock_guard<std::mutex> adc(adc_lock());   // the random generator's noise source reconfigures the converter
    battery_level::Curve curve;
    if (!battery_level::read_curve(power.curve, curve)) battery_level::read_curve(battery_level::kDefaultCurve, curve);
    const int at_pin = pin_mv();
    if (at_pin >= 0) {
      const battery_level::State state = g_gauge.read(battery_level::battery_mv(at_pin, power.calibration), curve, power.low_percent);
      next = {state.present, state.low, state.percent, state.mv};
    }
  } else {
    g_gauge = battery_level::Gauge{};
  }
  bool went_low = false;
  {
    std::lock_guard<std::mutex> guard(g_lock);
    went_low = next.low && !g_view.low;
    g_view = next;
  }
  if (went_low) ESP_LOGW(kTag, "the battery of the panel is low: about %d %%", next.percent);
}

void task(void*) {
  for (;;) {
    turn();
    vTaskDelay(pdMS_TO_TICKS(kTurnMs));
  }
}

}  // namespace

void start() {
  if (xTaskCreate(task, "battery", 4096, nullptr, 2, nullptr) != pdPASS) ESP_LOGE(kTag, "the task of the battery could not be made");
}

View view() {
  std::lock_guard<std::mutex> guard(g_lock);
  return g_view;
}

}  // namespace armor::power_watch
