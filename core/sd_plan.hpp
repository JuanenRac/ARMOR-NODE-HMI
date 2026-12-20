// ARMOR-NODE-HMI - when the microSD card is touched. The card shares the SDMMC controller with the SDIO link to the ESP32-C6, and every look for a card that is not there
// sends commands that time out on that controller, so an empty slot is never tried in a loop: a few looks after the start (or after the switch is turned on), then only when a person
// asks for the card (the Files page of the panel, the firmware page of the screen). A card that is there is asked whether it is still there seldom, and let go at the first
// failure without trying again by itself. No hardware: main/sd_card.cpp follows it.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#pragma once
#include <cstdint>

namespace armor::sdplan {

struct Settings {
  std::uint32_t first_ms = 8000;     // from the start to the first look: the radio has taken its slot of the controller by then
  int tries = 2;                     // looks after the start or after the switch is turned on; then none until a person asks
  std::uint32_t gap_ms = 6000;       // between those looks
  std::uint32_t check_ms = 300000;   // a mounted card is asked whether it is there this often; 0: never (a failed use lets it go)
  std::uint32_t ask_gap_ms = 10000;  // a look asked by a person, at most this often
};

enum class Step { kWait, kMount, kCheck, kRelease };

class Plan {
 public:
  Plan(const Settings& settings, std::uint32_t now_ms) : s_(settings), start_(now_ms) {
    if (s_.tries < 0) s_.tries = 0;
    if (s_.tries > 5) s_.tries = 5;
  }

  // A person wants the card. Taken at the next turn after the start delay, and at most once every ask_gap_ms.
  void ask() { asked_ = true; }
  // A file was read or written: as good as a check.
  void used(std::uint32_t now_ms) { last_check_ = now_ms; }

  // What to do in this turn. `wanted` is the switch, `mounted` whether a card is held.
  Step next(std::uint32_t now_ms, bool wanted, bool mounted) {
    if (!past_first_ && now_ms - start_ >= s_.first_ms) past_first_ = true;
    if (!wanted) {
      was_wanted_ = false;
      asked_ = false;
      tries_left_ = 0;
      return mounted ? Step::kRelease : Step::kWait;
    }
    if (!was_wanted_) {   // at the start, or the switch was just turned on
      was_wanted_ = true;
      tries_left_ = s_.tries;
      next_try_ = now_ms;
    }
    if (mounted) {
      tries_left_ = 0;
      asked_ = false;
      return s_.check_ms != 0 && now_ms - last_check_ >= s_.check_ms ? Step::kCheck : Step::kWait;
    }
    if (!past_first_) return Step::kWait;
    if (asked_ && (!ever_asked_ || now_ms - last_ask_ >= s_.ask_gap_ms)) {
      asked_ = false;
      ever_asked_ = true;
      last_ask_ = now_ms;
      ++looks_;
      return Step::kMount;
    }
    if (tries_left_ > 0 && static_cast<std::int32_t>(now_ms - next_try_) >= 0) {
      --tries_left_;
      next_try_ = now_ms + s_.gap_ms;
      ++looks_;
      return Step::kMount;
    }
    return Step::kWait;
  }

  void mounted(bool ok, std::uint32_t now_ms) {
    if (!ok) return;
    tries_left_ = 0;
    last_check_ = now_ms;
  }
  // false: the card is let go by the caller and not looked for again until a person asks or the switch goes off and on.
  void checked(bool ok, std::uint32_t now_ms) {
    last_check_ = now_ms;
    if (!ok) tries_left_ = 0;
  }

  int tries_left() const { return tries_left_; }
  unsigned looks() const { return looks_; }   // every mount attempt since the start

 private:
  Settings s_;
  std::uint32_t start_;
  bool past_first_ = false;
  bool was_wanted_ = false;
  bool asked_ = false;
  bool ever_asked_ = false;
  int tries_left_ = 0;
  std::uint32_t next_try_ = 0;
  std::uint32_t last_ask_ = 0;
  std::uint32_t last_check_ = 0;
  unsigned looks_ = 0;
};

}  // namespace armor::sdplan
