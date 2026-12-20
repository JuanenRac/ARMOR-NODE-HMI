// ARMOR-NODE-HMI - the battery of the panel itself (a single lithium cell or cells in parallel on the battery connector of the board): its voltage from the reading of the
// divider on GPIO53, an estimate of its charge from that voltage, and the low warning. No hardware: main/power_watch.cpp reads the converter. NOT VERIFIED ON A BOARD.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
//
// The board has no fuel gauge and its charger (IP5306) is not wired to the processor, so the only thing that can be known is the voltage: the charge is an ESTIMATE from it, lower while
// the battery feeds the screen and higher while it is being charged, and whether it is charging cannot be told, so it is never said.
#pragma once
#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace armor::battery_level {

constexpr int kDividerUpperOhm = 68000, kDividerLowerOhm = 100000;   // from the schematic of the board (R52, R57); the calibration corrects what differs
constexpr int kAbsentBelowMv = 2500;                                 // under this there is no battery to speak of
constexpr int kDefaultCapacityMah = 6000;                            // two 18650 of 3000 mAh in parallel
constexpr int kMinCapacityMah = 500, kMaxCapacityMah = 100000;
constexpr int kDefaultLowPercent = 20, kMaxLowPercent = 50;          // 0: no warning
constexpr int kLowHysteresis = 5;                                    // the warning ends this far above the level that raised it
constexpr int kMinCalibration = 800, kMaxCalibration = 1200;         // thousandths
constexpr std::size_t kMaxPoints = 12;
// voltage in millivolts and percent, rising (a usual lithium cell at rest)
constexpr const char* kDefaultCurve = "3300:0,3600:5,3680:10,3740:20,3770:30,3790:40,3830:50,3870:60,3920:70,3980:80,4060:90,4180:100";

struct Curve {
  std::array<int, kMaxPoints> mv{}, percent{};
  std::size_t count = 0;
};

// "mv:percent,..." with 2 to 12 points, both rising, voltages from 2500 to 4500 and percents from 0 to 100. False for anything else.
inline bool read_curve(std::string_view text, Curve& out) {
  Curve curve;
  std::size_t at = 0;
  const auto number = [&text, &at](int& value) {
    int digits = 0;
    value = 0;
    while (at < text.size() && text[at] >= '0' && text[at] <= '9' && digits < 5) {
      value = value * 10 + (text[at++] - '0');
      ++digits;
    }
    return digits > 0;
  };
  while (at < text.size()) {
    int mv = 0, percent = 0;
    if (curve.count == kMaxPoints || !number(mv) || at >= text.size() || text[at++] != ':' || !number(percent)) return false;
    if (mv < 2500 || mv > 4500 || percent > 100) return false;
    if (curve.count > 0 && (mv <= curve.mv[curve.count - 1] || percent < curve.percent[curve.count - 1])) return false;
    curve.mv[curve.count] = mv;
    curve.percent[curve.count] = percent;
    ++curve.count;
    if (at < text.size() && (text[at++] != ',' || at == text.size())) return false;
  }
  if (curve.count < 2) return false;
  out = curve;
  return true;
}

inline int percent_of(int mv, const Curve& curve) {
  if (curve.count == 0) return 0;
  if (mv <= curve.mv[0]) return curve.percent[0];
  for (std::size_t i = 1; i < curve.count; ++i) {
    if (mv > curve.mv[i]) continue;
    const int span = curve.mv[i] - curve.mv[i - 1];
    return curve.percent[i - 1] + ((curve.percent[i] - curve.percent[i - 1]) * (mv - curve.mv[i - 1]) + span / 2) / span;
  }
  return curve.percent[curve.count - 1];
}

// The voltage of the battery from the millivolts at the pin.
inline int battery_mv(int pin_mv, int calibration) {
  const long long whole = static_cast<long long>(pin_mv) * (kDividerUpperOhm + kDividerLowerOhm) / kDividerLowerOhm;
  return static_cast<int>(whole * calibration / 1000);
}

struct State {
  bool present = false;
  int mv = 0, percent = 0;
  bool low = false;
};

// Smooths the readings (a new one weighs a quarter) and keeps the low warning from going on and off around its level.
class Gauge {
 public:
  State read(int mv, const Curve& curve, int low_percent) {
    if (mv < kAbsentBelowMv) {
      *this = Gauge{};
      return state_;
    }
    smoothed_ = state_.present ? (smoothed_ * 3 + mv) / 4 : mv;
    state_.present = true;
    state_.mv = smoothed_;
    state_.percent = percent_of(smoothed_, curve);
    if (low_percent <= 0) state_.low = false;
    else if (state_.percent <= low_percent) state_.low = true;
    else if (state_.percent >= low_percent + kLowHysteresis) state_.low = false;
    return state_;
  }
  const State& state() const { return state_; }

 private:
  State state_;
  int smoothed_ = 0;
};

}  // namespace armor::battery_level
