// ARMOR-NODE-HMI - the rules of the watchdog over the drawing task (system.watchdog_guard, on by default). Nothing here has run on a board.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
//
// Today a drawing task that stops (a lock that is never given back, a driver that does not return) leaves the screen frozen until the slow check of main/app_main.cpp (two minutes) restarts the
// node. With system.watchdog_guard on, the task watchdog of the chip (TWDT) is set to PANIC and the drawing task is one of the tasks it watches: a task that does not report within
// system.watchdog_s seconds restarts the node at once, with the usual report of the reason. Off, nothing changes: the watchdog stays as the build left it (how the node was before the guard was on by default). These are the numbers and the decisions,
// so that they are tested on a computer.
#pragma once
#include <cstdint>

namespace armor::screenwatch {

constexpr int kMinTimeoutS = 10;       // the drawing task reports every second: ten seconds is ten reports missed
constexpr int kMaxTimeoutS = 120;      // more than the slow check that was there before
constexpr int kDefaultTimeoutS = 30;   // long enough for a flash write or a slow radio frame, short enough to be a restart a person notices
constexpr std::uint32_t kReportEveryMs = 1000;   // how often the drawing task reports (the timer of main/app_main.cpp)

constexpr bool timeout_valid(int seconds) { return seconds >= kMinTimeoutS && seconds <= kMaxTimeoutS; }

// The time the chip is told, in milliseconds; 0 when the guard is off (then nothing is changed).
constexpr std::uint32_t timeout_ms(bool enabled, int seconds) {
  if (!enabled) return 0;
  const int kept = seconds < kMinTimeoutS ? kMinTimeoutS : seconds > kMaxTimeoutS ? kMaxTimeoutS : seconds;
  return static_cast<std::uint32_t>(kept) * 1000u;
}

// What the drawing task does when its timer runs: nothing (guard off), joins the watched tasks (first time), or reports.
enum class Step { kNothing, kJoin, kReport };
constexpr Step step(bool guard_on, bool joined) {
  if (!guard_on) return Step::kNothing;
  return joined ? Step::kReport : Step::kJoin;
}

// Whether the chip would restart the node: the time since the last report is over the limit.
constexpr bool would_restart(bool guard_on, std::uint64_t last_report_ms, std::uint64_t now_ms, std::uint32_t limit_ms) {
  return guard_on && limit_ms != 0 && now_ms >= last_report_ms && now_ms - last_report_ms > limit_ms;
}

}  // namespace armor::screenwatch
