// ARMOR-NODE-HMI host tests - what the microphone test of the Settings menu says, from levels made of synthetic frames (no microphone).
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "../core/audio_test.hpp"
#include "../core/mic_frames.hpp"
#include "../core/screen_text.hpp"
#include "check.hpp"

using namespace armor::audiotest;

// A block of mono samples of a sine of the given amplitude (fraction of full scale), as the codec would deliver them (both slots, the first one is read).
static int level_of_sine(double amplitude) {
  std::vector<std::int16_t> stereo(2 * 512), mono(512);
  for (std::size_t i = 0; i < 512; ++i) {
    const auto sample = static_cast<std::int16_t>(std::lround(amplitude * 32767.0 * std::sin(2.0 * 3.14159265358979 * 440.0 * static_cast<double>(i) / 16000.0)));
    stereo[2 * i] = sample;
    stereo[2 * i + 1] = 0;
  }
  armor::mic::extract_slot(stereo.data(), 512, 0, mono.data());
  return armor::mic::level_of(mono.data(), mono.size());
}

static MicTrial run(const std::vector<double>& amplitudes) {
  MicTrial trial;
  trial.start();
  for (const double a : amplitudes) trial.add(level_of_sine(a));
  return trial;
}

static void test_a_test_stopped_at_once_says_nothing() {
  MicTrial trial;
  CHECK(trial.verdict(kDefaultSilentLevel, kDefaultLoudLevel) == Verdict::kNothing);
  for (unsigned i = 0; i + 1 < kMinReadings; ++i) trial.add(0);
  CHECK(trial.verdict(kDefaultSilentLevel, kDefaultLoudLevel) == Verdict::kNothing);
  trial.add(0);
  CHECK(trial.verdict(kDefaultSilentLevel, kDefaultLoudLevel) == Verdict::kSilent);
  CHECK(std::string(verdict_key(Verdict::kNothing)).empty());
}

static void test_silence_speech_and_clipping() {
  CHECK(run(std::vector<double>(8, 0.0)).verdict(kDefaultSilentLevel, kDefaultLoudLevel) == Verdict::kSilent);
  CHECK(run(std::vector<double>(8, 0.0005)).verdict(kDefaultSilentLevel, kDefaultLoudLevel) == Verdict::kSilent);    // below the noise floor of the level
  CHECK(run({0.0, 0.0, 0.02, 0.1, 0.05, 0.0, 0.0}).verdict(kDefaultSilentLevel, kDefaultLoudLevel) == Verdict::kHeard);   // somebody speaks
  CHECK(run({0.0, 0.0, 0.1, 0.3, 0.99, 0.2, 0.0}).verdict(kDefaultSilentLevel, kDefaultLoudLevel) == Verdict::kLoud);   // a clap close to the microphone
  CHECK(std::string(verdict_key(Verdict::kSilent)) == "mic_silent" && std::string(verdict_key(Verdict::kHeard)) == "mic_heard" && std::string(verdict_key(Verdict::kLoud)) == "mic_loud");
}

static void test_the_limits_decide() {
  const MicTrial trial = run({0.0, 0.01, 0.02, 0.01, 0.0, 0.0});
  const int peak = trial.peak();
  CHECK(peak > 0 && peak < 100);
  CHECK(trial.verdict(0, 100) == Verdict::kHeard);                         // a person who wants a quieter limit for "heard"
  CHECK(trial.verdict(kMaxSilentLevel, 100) == (peak <= kMaxSilentLevel ? Verdict::kSilent : Verdict::kHeard));
  CHECK(trial.verdict(0, peak > kMinLoudLevel ? peak : kMinLoudLevel) == (peak >= kMinLoudLevel ? Verdict::kLoud : Verdict::kHeard));
  // a limit outside its range is not used: it falls back to the default
  CHECK(trial.verdict(-1, 200) == trial.verdict(kDefaultSilentLevel, kDefaultLoudLevel));
  CHECK(trial.verdict(99, 1) == trial.verdict(kDefaultSilentLevel, kDefaultLoudLevel));
}

static void test_readings() {
  MicTrial trial;
  trial.start();
  trial.add(-1);
  trial.add(101);
  trial.add(-50);
  CHECK(trial.readings() == 0 && trial.peak() == 0);
  trial.add(40);
  trial.add(10);
  CHECK(trial.readings() == 2 && trial.peak() == 40);
  trial.start();
  CHECK(trial.readings() == 0 && trial.peak() == 0);
}

static void test_the_words_exist() {
  for (const char* key : {"mic_silent", "mic_heard", "mic_loud"}) {
    for (const char* language : {"en", "es", "de", "fr", "it", "ja", "zh", "pt"}) CHECK(armor::screen::text(language, key) != key);
  }
}

int main() {
  test_a_test_stopped_at_once_says_nothing();
  test_silence_speech_and_clipping();
  test_the_limits_decide();
  test_readings();
  test_the_words_exist();
  FINISH("test_audio_test");
}
