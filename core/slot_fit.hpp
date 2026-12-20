// ARMOR-NODE-HMI - does a firmware image fit the application slot it would be written to? The size of the slot is the partition table's to say (the code reads it at run time from the
// partition it is going to write); the only fixed number is a safety cap, far above any slot, that keeps a nonsense length from starting a download. No hardware.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#pragma once
#include <cstddef>

namespace armor::slotfit {

constexpr std::size_t kMinImage = 100 * 1024;       // a smaller file is not a firmware of this panel
constexpr std::size_t kSafetyCap = 0x800000;        // 8 MB: a sanity cap only, above the slot of any table; the real limit is the slot

// "" when the image of `total` bytes can be written to a slot of `slot_size` bytes; otherwise the error the panel and the screen know:
// "bad_size" (nothing a firmware could be), "no_partition" (no slot to write to) or "image_too_big_for_slot" (a firmware that is bigger than this slot).
inline const char* verdict(std::size_t total, std::size_t slot_size) {
  if (total < kMinImage || total > kSafetyCap) return "bad_size";
  if (slot_size == 0) return "no_partition";
  if (total > slot_size) return "image_too_big_for_slot";
  return "";
}

// The size of an offer that a server announces: 0 when it is not credible (zero, or above the safety cap).
inline std::size_t credible_size(long long announced) {
  if (announced <= 0 || static_cast<unsigned long long>(announced) > kSafetyCap) return 0;
  return static_cast<std::size_t>(announced);
}

}  // namespace armor::slotfit
