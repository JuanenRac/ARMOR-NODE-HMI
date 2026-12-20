// ARMOR-NODE-HMI - tests of the PIN of the Settings menu (core/settings_pin.hpp).
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include <cstdio>

#include "../core/settings_pin.hpp"

using namespace armor::settingspin;

static int g_failures = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); ++g_failures; } } while (0)

int main() {
  CHECK(well_formed("1234") && well_formed("0123456789"));
  CHECK(!well_formed("123") && !well_formed("12345678901") && !well_formed("12a4"));
  CHECK(minutes_is_valid(1) && minutes_is_valid(5) && minutes_is_valid(60) && !minutes_is_valid(2) && !minutes_is_valid(0));

  const Salt salt{1, 2, 3};
  Gate gate;
  CHECK(gate.enter("1234", 0) == Result::kNotSet);
  CHECK(!gate.set_pin("12", salt, 0));
  gate.set_minutes(1);
  CHECK(gate.set_pin("2468", salt, 1000));
  CHECK(gate.record().set && gate.unlocked(60999));
  CHECK(!gate.unlocked(61000));

  // one session of the chosen length, whatever happens in it
  gate.set_minutes(60);
  CHECK(gate.enter("2468", 100000) == Result::kOk);
  CHECK(gate.unlocked(100000 + 3599999) && !gate.unlocked(100000 + 3600000));
  gate.set_minutes(7);
  CHECK(gate.enter("2468", 0) == Result::kOk && gate.unlocked(299999) && !gate.unlocked(300000));

  // three wrong tries lock; the lock grows and survives a restart
  CHECK(gate.enter("0000", 0) == Result::kWrong);
  CHECK(gate.enter("0000", 0) == Result::kWrong);
  CHECK(gate.enter("0000", 0) == Result::kLocked);
  CHECK(gate.locked_for_ms(0) == 60000);
  CHECK(gate.enter("2468", 59999) == Result::kLocked);
  CHECK(gate.enter("0000", 60000) == Result::kWrong);
  CHECK(gate.enter("0000", 60000) == Result::kWrong);
  CHECK(gate.enter("0000", 60000) == Result::kLocked && gate.locked_for_ms(60000) == 120000);
  Gate restarted;
  restarted.restore(gate.record(), 500);
  CHECK(restarted.locked_for_ms(500) == 120000 && !restarted.unlocked(500));
  CHECK(restarted.enter("2468", 500 + 120000) == Result::kOk && restarted.record().failures == 0);
  // a new PIN replaces the old one and ends the lock
  CHECK(restarted.set_pin("13579", salt, 0));
  CHECK(restarted.enter("2468", 0) == Result::kWrong && restarted.enter("13579", 0) == Result::kOk);

  // the lock is a setting: the tries, the first lock and the longest one
  CHECK(attempts_is_valid(3) && attempts_is_valid(10) && !attempts_is_valid(2) && !attempts_is_valid(11));
  CHECK(lock_is_valid(10, 10) && lock_is_valid(3600, 86400) && !lock_is_valid(9, 60) && !lock_is_valid(60, 59) && !lock_is_valid(3601, 3601) && !lock_is_valid(60, 86401));
  Gate custom;
  custom.set_lock(5, 30, 100);
  CHECK(custom.set_pin("2468", salt, 0));
  for (int i = 0; i < 4; ++i) CHECK(custom.enter("0000", 0) == Result::kWrong);
  CHECK(custom.enter("0000", 0) == Result::kLocked && custom.locked_for_ms(0) == 30000);
  for (int i = 0; i < 4; ++i) CHECK(custom.enter("0000", 30000) == Result::kWrong);
  CHECK(custom.enter("0000", 30000) == Result::kLocked && custom.locked_for_ms(30000) == 60000);
  for (int i = 0; i < 4; ++i) CHECK(custom.enter("0000", 90000) == Result::kWrong);
  CHECK(custom.enter("0000", 90000) == Result::kLocked && custom.locked_for_ms(90000) == 100000);   // 120 s capped at the longest
  Gate again;
  again.set_lock(5, 30, 100);
  again.restore(custom.record(), 0);
  CHECK(again.locked_for_ms(0) == 100000);
  // values out of their limits leave the defaults
  Gate odd;
  odd.set_lock(1, 1, 1);
  CHECK(odd.set_pin("2468", salt, 0));
  CHECK(odd.enter("0000", 0) == Result::kWrong && odd.enter("0000", 0) == Result::kWrong && odd.enter("0000", 0) == Result::kLocked && odd.locked_for_ms(0) == 60000);
  Gate swapped;
  swapped.set_lock(3, 600, 60);
  CHECK(swapped.set_pin("2468", salt, 0));
  swapped.enter("0000", 0); swapped.enter("0000", 0);
  CHECK(swapped.enter("0000", 0) == Result::kLocked && swapped.locked_for_ms(0) == 60000);
  // nothing of the digits is kept in the record
  CHECK(custom.record().failures == 15);

  if (g_failures != 0) return 1;
  std::printf("settings pin: ok\n");
  return 0;
}
