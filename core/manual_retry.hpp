// ARMOR-NODE-HMI - the refresh icon of the header: a person asks the screen to try the link to the server again now, without waiting for the growing pause between turns. This is the state of
// that one try: asked, under way, and how it came out for a few seconds. Pure: the link task and the drawing task each hold a lock round it (main/server_link.cpp). Tested on a computer.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#pragma once
#include <cstdint>

namespace armor::hmi::refresh {

constexpr std::int64_t kBusyMaxMs = 25000;   // a try that has not come out after this long is told as failed
constexpr std::int64_t kShowMs = 4000;       // how long the result stays in the icon before it goes back to rest

enum class Phase { kIdle, kBusy, kOk, kFailed };

class Retry {
 public:
  // A touch. False while a try is under way: that one is not started twice (the touch does nothing more).
  bool begin(std::int64_t now_ms) {
    if (phase(now_ms) == Phase::kBusy) return false;
    phase_ = Phase::kBusy;
    since_ms_ = now_ms;
    return true;
  }

  // A turn of the link that began at `started_ms` has ended. Only a turn that began at or after the touch counts: one that was already under way says nothing of the try asked for.
  void ended(std::int64_t started_ms, std::int64_t now_ms, bool answered) {
    if (phase(now_ms) != Phase::kBusy || started_ms < since_ms_) return;
    phase_ = answered ? Phase::kOk : Phase::kFailed;
    since_ms_ = now_ms;
  }

  // What the icon shows now.
  Phase phase(std::int64_t now_ms) const {
    switch (phase_) {
      case Phase::kBusy:
        if (now_ms - since_ms_ < kBusyMaxMs) return Phase::kBusy;
        return now_ms - since_ms_ < kBusyMaxMs + kShowMs ? Phase::kFailed : Phase::kIdle;
      case Phase::kOk:
      case Phase::kFailed:
        return now_ms - since_ms_ < kShowMs ? phase_ : Phase::kIdle;
      default:
        return Phase::kIdle;
    }
  }

 private:
  Phase phase_ = Phase::kIdle;
  std::int64_t since_ms_ = 0;
};

}  // namespace armor::hmi::refresh
