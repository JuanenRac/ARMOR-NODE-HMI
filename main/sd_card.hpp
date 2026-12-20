// ARMOR-NODE-HMI - the microSD card of the board (setting `card.enabled`, off by default): SDMMC slot 0 (CLK 43, CMD 44, D0-D3 39-42), its pins powered by the internal LDO channel 4.
// The radio chip is on slot 1 of the same controller, so the card is touched as little as possible (core/sd_plan.hpp): a few looks after the start or after the switch is turned on,
// then only when a person asks for it (ask()); a mounted card is checked seldom and let go at its first failure. In the Wi-Fi build every command of the card holds the lock of the
// controller that the link also takes (solar_wifi.h). Only its own slot is ever released. Nothing on the card is run. NOT VERIFIED ON A BOARD.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#pragma once
#include <cstdint>
#include <mutex>

namespace armor::sdcard {

constexpr const char* kRoot = "/sdcard";

enum class State { kOff, kNoCard, kReady };

struct Status {
  State state = State::kOff;
  std::uint64_t total = 0, free = 0;   // bytes; 0 while there is no card
};

// Starts the task that follows the setting: `wanted` is asked every turn. Call it once, after the radio.
void start(bool (*wanted)());
Status status();
// A person wants the card (the Card and Updates sections of the screen, the web access): one look at the next turn when none is held, at most one every few seconds.
void ask();
// Held while files are read or written, so that the card is not unmounted under them.
std::unique_lock<std::mutex> lock();
bool ready();           // only meaningful while lock() is held
void refresh_space();   // after a change of the files; with lock() held (it also counts as a use of the card)

}  // namespace armor::sdcard
