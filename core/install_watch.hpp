// ARMOR-NODE-HMI - what the screen says while a new firmware is installed, and when to look for a newer one. Pure: tested on a computer.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
//
// The updater (main/github_update.cpp) tells its state and how many bytes it has. The screen covers itself with that while it lasts. No install may stay for ever: when neither the state
// nor the bytes have changed for 90 seconds the screen says so and asks for a restart (the other slot is only set to boot at the very end of a good install, so the node comes back with
// the version it has). An install that fails says why for 20 seconds.
//
// The look for a newer release: a minute and a half after the node has an address, then once a day; one that failed is tried again after ten minutes. Installing is always a touch.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace armor::hmi {

constexpr std::int64_t kInstallStallMs = 90'000;
constexpr std::int64_t kInstallReasonMs = 20'000;   // how long the reason stays on the screen
constexpr std::int64_t kLookFirstMs = 90'000;
constexpr std::int64_t kLookEveryMs = 24LL * 60 * 60 * 1000;
constexpr std::int64_t kLookRetryMs = 10LL * 60 * 1000;

// The percentage of the download; -1 while the size is not known (it is never made up). 100 only when every byte is in.
inline int install_percent(std::size_t got, std::size_t total) {
  if (total == 0) return -1;
  if (got >= total) return 100;
  return static_cast<int>(static_cast<std::uint64_t>(got) * 100U / total);
}

// The key of the words (core/screen_text.hpp) for a reason the updater gives.
inline const char* install_reason_key(std::string_view error) {
  if (error == "connect_failed" || error == "read_error" || error == "short_read" || error == "upload_stalled" || error.substr(0, 5) == "http_" || error.substr(0, 6) == "fetch_") return "ota_why_download";
  if (error == "checksum_mismatch" || error == "image_invalid" || error == "not_firmware" || error == "bad_signature" || error == "wrong_firmware" || error == "version_mismatch") return "ota_why_refused";
  if (error == "up_to_date" || error == "not_newer") return "ota_why_not_newer";
  if (error == "no_asset" || error == "no_checksum") return "ota_why_no_file";
  if (error == "image_too_big_for_slot") return "ota_why_too_big";
  if (error == "no_memory" || error == "no_task" || error == "no_partition" || error == "bad_size" || error == "ota_begin" || error == "ota_write" || error == "ota_boot") return "ota_why_write";
  return "ota_why_other";
}

enum class InstallPhase { kHidden, kDownload, kVerify, kDone, kFailed, kStalled };

struct InstallShown {
  InstallPhase phase = InstallPhase::kHidden;
  int percent = -1;          // of the download; -1 when there is nothing to measure
  bool restart = false;      // true once: the install was given up and the node must restart
};

class InstallWatch {
 public:
  // `state` is the updater's ("idle", "downloading", "verifying", "done", "failed"), `got` and `total` its bytes.
  InstallShown update(std::string_view state, std::size_t got, std::size_t total, std::int64_t now_ms) {
    InstallShown shown;
    const bool running = state == "downloading" || state == "verifying";
    if (phase_ == InstallPhase::kStalled) {   // given up: whatever the updater says now, the node restarts
      shown.phase = InstallPhase::kStalled;
      if (!restart_asked_ && now_ms - since_ms_ >= kInstallReasonMs) { restart_asked_ = true; shown.restart = true; }
      return shown;
    }
    if (running) {
      const InstallPhase phase = state == "downloading" ? InstallPhase::kDownload : InstallPhase::kVerify;
      if (phase != phase_ || got != got_) { phase_ = phase; got_ = got; since_ms_ = now_ms; }
      if (now_ms - since_ms_ >= kInstallStallMs) {
        phase_ = InstallPhase::kStalled;
        since_ms_ = now_ms;
        shown.phase = InstallPhase::kStalled;
        return shown;
      }
      shown.phase = phase_;
      shown.percent = phase_ == InstallPhase::kVerify ? 100 : install_percent(got, total);
      return shown;
    }
    if (state == "done") {
      phase_ = InstallPhase::kDone;
      shown.phase = InstallPhase::kDone;
      shown.percent = 100;
      return shown;
    }
    // "failed" is said only for an install this watch saw running (or was told of), and only for a while: the updater keeps the word until the next one
    if (state == "failed" && (phase_ == InstallPhase::kDownload || phase_ == InstallPhase::kVerify)) { phase_ = InstallPhase::kFailed; since_ms_ = now_ms; }
    if (state == "failed" && phase_ == InstallPhase::kFailed && now_ms - since_ms_ < kInstallReasonMs) { shown.phase = InstallPhase::kFailed; return shown; }
    phase_ = InstallPhase::kHidden;
    got_ = 0;
    return shown;
  }

  // An install was just asked for from the screen: a failure that comes before the next look at the updater is still said.
  void started(std::int64_t now_ms) { phase_ = InstallPhase::kDownload; got_ = 0; since_ms_ = now_ms; }

 private:
  InstallPhase phase_ = InstallPhase::kHidden;
  std::size_t got_ = 0;
  std::int64_t since_ms_ = 0;
  bool restart_asked_ = false;
};

// When to look for a newer release. `due` is asked at every refresh; it is true once when a look should start. The look itself is told back with `answered`.
class UpdateLook {
 public:
  bool due(bool enabled, bool has_address, std::int64_t now_ms) {
    if (!enabled || !has_address) { next_ms_ = -1; asking_ = false; return false; }
    if (next_ms_ < 0) next_ms_ = now_ms + kLookFirstMs;
    if (asking_ || now_ms < next_ms_) return false;
    asking_ = true;
    return true;
  }
  void answered(bool ok, std::int64_t now_ms) {
    if (!asking_) return;
    asking_ = false;
    next_ms_ = now_ms + (ok ? kLookEveryMs : kLookRetryMs);
  }
  // The updater was busy: the look did not start and is asked again later.
  void not_started(std::int64_t now_ms) { answered(false, now_ms); }
  bool asking() const { return asking_; }

 private:
  std::int64_t next_ms_ = -1;
  bool asking_ = false;
};

}  // namespace armor::hmi
