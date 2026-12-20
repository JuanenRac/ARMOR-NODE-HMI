// ARMOR host tests of the rules of the watchdog over the drawing task (system.watchdog_guard, on by default).
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include <cstdint>
#include <cstdio>

#include "../core/screen_watchdog.hpp"

static int failures = 0;
static int checks = 0;
#define CHECK(condition)                                                              \
  do {                                                                                \
    ++checks;                                                                         \
    if (!(condition)) {                                                               \
      ++failures;                                                                     \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #condition);                \
    }                                                                                 \
  } while (0)

using namespace armor::screenwatch;

static void test_off_changes_nothing() {
  CHECK(timeout_ms(false, 30) == 0);
  CHECK(timeout_ms(false, 1) == 0 && timeout_ms(false, 100000) == 0);
  CHECK(step(false, false) == Step::kNothing && step(false, true) == Step::kNothing);
  CHECK(!would_restart(false, 0, 1000000, 30000));
}

static void test_timeout_is_clamped() {
  CHECK(timeout_ms(true, 30) == 30000u);
  CHECK(timeout_ms(true, kMinTimeoutS) == 10000u && timeout_ms(true, kMaxTimeoutS) == 120000u);
  CHECK(timeout_ms(true, 0) == 10000u && timeout_ms(true, -5) == 10000u);   // never a watchdog that fires at once
  CHECK(timeout_ms(true, 100000) == 120000u);
  CHECK(timeout_valid(10) && timeout_valid(120) && !timeout_valid(9) && !timeout_valid(121));
  CHECK(kDefaultTimeoutS >= kMinTimeoutS && kDefaultTimeoutS <= kMaxTimeoutS);
}

static void test_the_timeout_covers_many_reports() {
  // a drawing task that is only busy must have time for many reports before the chip restarts the node
  CHECK(kMinTimeoutS * 1000u >= 10u * kReportEveryMs);
}

static void test_join_then_report() {
  CHECK(step(true, false) == Step::kJoin);
  CHECK(step(true, true) == Step::kReport);
}

static void test_a_stopped_screen_restarts_only_past_the_limit() {
  const std::uint32_t limit = timeout_ms(true, 30);
  CHECK(!would_restart(true, 1000, 1000 + 30000, limit));   // exactly at the limit: not yet
  CHECK(would_restart(true, 1000, 1000 + 30001, limit));
  CHECK(!would_restart(true, 1000, 2000, limit));           // reporting every second never restarts
  CHECK(!would_restart(true, 5000, 1000, limit));           // a clock that went back is not a stop
  CHECK(!would_restart(true, 0, 999999, 0));                // no limit set: nothing
}

int main() {
  test_off_changes_nothing();
  test_timeout_is_clamped();
  test_the_timeout_covers_many_reports();
  test_join_then_report();
  test_a_stopped_screen_restarts_only_past_the_limit();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
