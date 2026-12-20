// ARMOR-NODE-HMI - the signal the Wi-Fi coverage icon is drawn from, steadied. The radio is asked for the signal of the network every few seconds across the link to the radio chip, and that
// answer can fail or give 0 for a moment (a busy link, a search made at the same time, a short cut and join) while the network is still there. Taken as it comes, the icon fell from four bars
// to none and back. Here the signal is the mean of the last readings, a reading that fails is replaced by the last good one for a while, and a network that is really lost is told at once:
// its address is gone the moment the radio says it was cut, and then nothing is held. Pure: nothing here asks the radio. Tested on a computer.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace armor::hmi::cover {

constexpr int kSmoothWindow = 4;            // readings in the mean (three seconds apart: about twelve seconds)
constexpr std::int64_t kHoldMs = 15000;     // a signal that cannot be read is replaced by the last good one for this long, while the network still has its address
constexpr int kWeakestDbm = -127;           // the radio never reports less; anything lower is not a reading

struct Smoothed {
  bool joined = false;   // the network gives an address
  int rssi = 0;          // dBm, the mean of the last good readings; 0 when none is known
  bool held = false;     // the reading of this round failed and `rssi` is the one before it
};

class Smoother {
 public:
  // One round. `has_address`: the network gives an address (a real cut takes it away at once). `read_ok`: the signal was read and is below zero.
  Smoothed feed(std::int64_t now_ms, bool has_address, bool read_ok, int rssi) {
    Smoothed out;
    if (!has_address) {   // really not joined: told as it is, and what was read before the cut says nothing of the next network
      count_ = 0;
      next_ = 0;
      return out;
    }
    out.joined = true;
    if (read_ok && rssi < 0 && rssi >= kWeakestDbm) {
      samples_[static_cast<std::size_t>(next_)] = rssi;
      next_ = (next_ + 1) % kSmoothWindow;
      if (count_ < kSmoothWindow) ++count_;
      last_good_ms_ = now_ms;
      out.rssi = mean();
      return out;
    }
    if (count_ > 0 && now_ms >= last_good_ms_ && now_ms - last_good_ms_ < kHoldMs) {   // joined, but this reading failed: the last good one stands for a while
      out.rssi = mean();
      out.held = true;
    }
    return out;
  }

 private:
  int mean() const {
    int sum = 0;
    for (int i = 0; i < count_; ++i) sum += samples_[static_cast<std::size_t>(i)];
    return count_ == 0 ? 0 : sum / count_;   // whole dBm, cut towards zero
  }

  std::array<int, kSmoothWindow> samples_{};
  int count_ = 0, next_ = 0;
  std::int64_t last_good_ms_ = 0;
};

}  // namespace armor::hmi::cover
