// ARMOR-NODE-HMI - what the microphone test of the Settings menu tells the person when it is stopped: whether the microphone heard nothing, something, or so much that it clips. The levels
// (0 to 100, core/mic_frames.hpp) are read while the test runs and only their peak is kept; nothing is recorded. The two limits are settings (audio.mic_silent_level, audio.mic_loud_level).
// No hardware: tested with levels made from synthetic frames.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#pragma once
#include <cstdint>

namespace armor::audiotest {

constexpr int kMinSilentLevel = 0, kMaxSilentLevel = 30, kDefaultSilentLevel = 3;    // at or below this peak the microphone heard nothing
constexpr int kMinLoudLevel = 50, kMaxLoudLevel = 100, kDefaultLoudLevel = 90;       // at or above this peak the sound is too loud for the microphone (it clips)
constexpr unsigned kMinReadings = 5;                                                  // fewer readings than this say nothing: the test was stopped at once

enum class Verdict { kNothing, kSilent, kHeard, kLoud };

class MicTrial {
 public:
  void start() { peak_ = 0; readings_ = 0; }
  // One level of the test; -1 (the microphone has none yet) and anything outside 0 to 100 is not a reading.
  void add(int level) {
    if (level < 0 || level > 100) return;
    ++readings_;
    if (level > peak_) peak_ = level;
  }
  int peak() const { return peak_; }
  unsigned readings() const { return readings_; }
  // A limit outside its range is brought back to it, so that a wrong setting cannot make every test "silent" or "loud".
  Verdict verdict(int silent_level, int loud_level) const {
    if (readings_ < kMinReadings) return Verdict::kNothing;
    if (silent_level < kMinSilentLevel || silent_level > kMaxSilentLevel) silent_level = kDefaultSilentLevel;
    if (loud_level < kMinLoudLevel || loud_level > kMaxLoudLevel) loud_level = kDefaultLoudLevel;
    if (peak_ >= loud_level) return Verdict::kLoud;
    if (peak_ <= silent_level) return Verdict::kSilent;
    return Verdict::kHeard;
  }

 private:
  int peak_ = 0;
  unsigned readings_ = 0;
};

// The key of the words of the screen (core/screen_text.hpp) for a verdict; "" when there is nothing to say.
inline const char* verdict_key(Verdict verdict) {
  switch (verdict) {
    case Verdict::kSilent: return "mic_silent";
    case Verdict::kHeard: return "mic_heard";
    case Verdict::kLoud: return "mic_loud";
    case Verdict::kNothing: break;
  }
  return "";
}

}  // namespace armor::audiotest
