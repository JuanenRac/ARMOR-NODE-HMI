// ARMOR-NODE-HMI - the samples of one microphone out of the frames the input codec delivers. Pure: tested on a computer.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
//
// The board has one microphone on a standard stereo line (ES8311): every frame of the I2S port carries two 16-bit samples, one per slot, interleaved: slot 0, slot 1, slot 0, ...
// A read asks for both channels and keeps the first one.
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace armor::mic {

constexpr std::size_t kSlots = 2;       // the slots of the stereo line, and the channels the codec is opened with
constexpr std::size_t kUsedSlot = 0;    // the first microphone is the one that is listened to

// Copies sample `slot` of each of the `frames` frames of `interleaved` (kSlots samples per frame) to `out`. Returns how many samples were written; a slot outside the line writes none.
inline std::size_t extract_slot(const std::int16_t* interleaved, std::size_t frames, std::size_t slot, std::int16_t* out) {
  if (interleaved == nullptr || out == nullptr || slot >= kSlots) return 0;
  for (std::size_t i = 0; i < frames; ++i) out[i] = interleaved[i * kSlots + slot];
  return frames;
}

// The level of the microphone, 0 to 100: the strength of the samples without their constant part, from -60 dB of full scale to 0 dB.
inline int level_of(const std::int16_t* samples, std::size_t count) {
  if (samples == nullptr || count == 0) return 0;
  double mean = 0;
  for (std::size_t i = 0; i < count; ++i) mean += samples[i];
  mean /= static_cast<double>(count);
  double power = 0;
  for (std::size_t i = 0; i < count; ++i) power += (samples[i] - mean) * (samples[i] - mean);
  const double rms = std::sqrt(power / static_cast<double>(count)) / 32768.0;
  if (rms <= 0.001) return 0;
  const double level = (20.0 * std::log10(rms) + 60.0) * 100.0 / 60.0;
  return level >= 100.0 ? 100 : static_cast<int>(level);
}

}  // namespace armor::mic
