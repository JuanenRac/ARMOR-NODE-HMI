// ARMOR-NODE-HMI - host tests of when the microSD card is touched, and of its settings.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include "../core/hmi_config.hpp"
#include "../core/sd_plan.hpp"
#include "check.hpp"

using namespace armor::sdplan;

int main() {
  Plan plan(Settings{}, 0);
  CHECK(plan.next(1000, true, false) == Step::kWait);    // not before the start delay
  CHECK(plan.next(9000, true, false) == Step::kMount);   // two looks after it
  CHECK(plan.next(9100, true, false) == Step::kWait);
  CHECK(plan.next(16000, true, false) == Step::kMount);
  CHECK(plan.next(30000, true, false) == Step::kWait);   // then only when a person asks
  plan.ask();
  CHECK(plan.next(31000, true, false) == Step::kMount);
  plan.mounted(true, 31000);
  CHECK(plan.next(400000, true, true) == Step::kCheck);
  CHECK(plan.next(400001, false, true) == Step::kRelease);

  armor::config::Settings base = armor::config::default_settings("a1b2c3"), out;
  armor::config::Problems problems;
  CHECK(!base.card.enabled && !base.card.passwords);   // off until somebody turns them on
  CHECK(armor::config::load("{\"card\":{\"enabled\":true}}", base, out, problems));
  CHECK(out.card.enabled && !out.card.passwords);
  FINISH("test_sd_plan");
}
