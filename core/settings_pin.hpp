// ARMOR-NODE-HMI - the PIN of the Settings menu of the screen: kept only as a salted, iterated hash (PBKDF2-HMAC-SHA256), with a growing lock after wrong tries. Asked once when
// Settings is opened; the session then lasts the time chosen in System (controls.pin_unlock_min) and ends when the screen goes to sleep. The digits are never stored, shown or logged.
// A hash of a few digits does not resist somebody who can read the flash, and the server still decides every order (arming and disarming have their own PIN). No hardware.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D). GPL-3.0-or-later.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "pbkdf2.hpp"

namespace armor::settingspin {

constexpr std::size_t kMinDigits = 4, kMaxDigits = 10;
constexpr std::uint32_t kIterations = 20000;
constexpr unsigned kAttempts = 3;                        // wrong tries before each lock
constexpr std::int64_t kLockMs = 60000, kLockMaxMs = 900000;

// The session lengths a person may choose, in minutes.
constexpr bool minutes_is_valid(int minutes) { return minutes == 1 || minutes == 5 || minutes == 60; }

using Salt = std::array<std::uint8_t, 16>;

// What is written in flash. The count of wrong tries is part of it, so that switching the panel off does not give new tries.
struct Record {
  bool set = false;
  Salt salt{};
  std::uint32_t iterations = 0;
  hash::Digest digest{};
  unsigned failures = 0;
};

inline bool well_formed(std::string_view digits) {
  if (digits.size() < kMinDigits || digits.size() > kMaxDigits) return false;
  for (const char c : digits)
    if (c < '0' || c > '9') return false;
  return true;
}

enum class Result { kOk, kWrong, kLocked, kNotSet, kBadFormat };

class Gate {
 public:
  // The length of the sessions that start from now on; anything but 1, 5 or 60 minutes is 5.
  void set_minutes(int minutes) { minutes_ = minutes_is_valid(minutes) ? minutes : 5; }

  // What was in flash at start. A record that was locked starts its lock again.
  void restore(const Record& record, std::int64_t now_ms) {
    record_ = record;
    close();
    locked_until_ = lock_length() > 0 && record_.failures % kAttempts == 0 ? now_ms + lock_length() : 0;
  }

  // Sets a PIN and opens a session. The caller has checked who is asking: an open session, or an administrator of the panel who signed in.
  bool set_pin(std::string_view digits, const Salt& salt, std::int64_t now_ms) {
    if (!well_formed(digits)) return false;
    record_.set = true;
    record_.salt = salt;
    record_.iterations = kIterations;
    record_.digest = hash::pbkdf2_block(digits, salt.data(), salt.size(), record_.iterations);
    record_.failures = 0;
    locked_until_ = 0;
    start_session(now_ms);
    return true;
  }

  // The caller writes record() to flash after every call, before it shows the answer.
  Result enter(std::string_view digits, std::int64_t now_ms) {
    close();
    if (!record_.set) return Result::kNotSet;
    if (now_ms < locked_until_) return Result::kLocked;
    if (!well_formed(digits)) return Result::kBadFormat;
    const hash::Digest typed = hash::pbkdf2_block(digits, record_.salt.data(), record_.salt.size(), record_.iterations);
    unsigned char difference = 0;
    for (std::size_t i = 0; i < typed.size(); ++i) difference = static_cast<unsigned char>(difference | (typed[i] ^ record_.digest[i]));
    if (difference != 0) {
      ++record_.failures;
      if (record_.failures % kAttempts == 0) {
        locked_until_ = now_ms + lock_length();
        return Result::kLocked;
      }
      return Result::kWrong;
    }
    record_.failures = 0;
    start_session(now_ms);
    return Result::kOk;
  }

  // A session ends at its time, whatever is touched: the PIN is asked again.
  bool unlocked(std::int64_t now_ms) {
    if (open_ && now_ms >= ends_at_) close();
    return open_;
  }
  void close() { open_ = false; }

  std::int64_t locked_for_ms(std::int64_t now_ms) const { return now_ms < locked_until_ ? locked_until_ - now_ms : 0; }
  const Record& record() const { return record_; }

 private:
  void start_session(std::int64_t now_ms) {
    open_ = true;
    ends_at_ = now_ms + static_cast<std::int64_t>(minutes_) * 60000;
  }
  std::int64_t lock_length() const {
    if (record_.failures < kAttempts) return 0;
    std::int64_t length = kLockMs;
    for (unsigned lock = 1; lock < record_.failures / kAttempts && length < kLockMaxMs; ++lock) length *= 2;
    return length < kLockMaxMs ? length : kLockMaxMs;
  }

  Record record_;
  int minutes_ = 5;
  bool open_ = false;
  std::int64_t ends_at_ = 0, locked_until_ = 0;
};

}  // namespace armor::settingspin
