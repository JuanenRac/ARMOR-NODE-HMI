// ARMOR-NODE-HMI - the verdict on an image that was installed over the network and is still on probation: confirm it, go on waiting, or go back to the previous one. A panel set up for a
// network is not confirmed without an address: its own access point is not enough, an image that cannot join the network would stay. Pure: tested on a computer.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#pragma once
#include <cstdint>

namespace armor::update_confirm {

constexpr std::uint32_t kMinRunS = 30;   // no image is confirmed before its web page has been up this long

enum class Verdict { kWait, kConfirm, kGoBack };

struct Facts {
  bool needs_address = false;  // the cable or a Wi-Fi network is set up (not the set-up mode, not an access point alone)
  bool has_address = false;    // right now, from that network
  bool own_ap = false;         // the panel's own access point is up
  std::uint32_t up_s = 0;      // seconds since the probation began
};

inline bool reachable(const Facts& facts) { return facts.needs_address ? facts.has_address : facts.has_address || facts.own_ap; }

inline Verdict judge(const Facts& facts, std::uint32_t deadline_s) {
  if (facts.up_s < kMinRunS) return Verdict::kWait;
  if (reachable(facts)) return Verdict::kConfirm;
  return facts.up_s >= deadline_s ? Verdict::kGoBack : Verdict::kWait;
}

}  // namespace armor::update_confirm
