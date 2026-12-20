// ARMOR-NODE-HMI - host tests of the estimate of the charge of the panel's battery.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include "../core/battery_level.hpp"
#include "../core/hmi_config.hpp"
#include "check.hpp"

using namespace armor::battery_level;

int main() {
  Curve curve;
  CHECK(read_curve(kDefaultCurve, curve) && curve.count == 12);
  CHECK(percent_of(3000, curve) == 0 && percent_of(4300, curve) == 100 && percent_of(3830, curve) == 50);
  CHECK(!read_curve("3300:0", curve) && !read_curve("3300:0,3200:5", curve) && !read_curve("x", curve));
  CHECK(battery_mv(2000, 1000) == 3360);
  Gauge gauge;
  CHECK(!gauge.read(100, curve, 20).present);
  CHECK(read_curve(kDefaultCurve, curve));
  CHECK(gauge.read(3700, curve, 20).low);
  CHECK(gauge.read(4180, curve, 0).present && !gauge.state().low);

  armor::config::Settings base = armor::config::default_settings("a1b2c3"), out;
  armor::config::Problems problems;
  CHECK(armor::config::load("{\"power\":{\"enabled\":true,\"capacity_mah\":3000}}", base, out, problems));
  CHECK(out.power.enabled && out.power.capacity_mah == 3000 && out.power.curve == kDefaultCurve);
  CHECK(!armor::config::load("{\"power\":{\"curve\":\"nonsense\"}}", base, out, problems));
  CHECK(!armor::config::load("{\"power\":{\"calibration\":5000}}", base, out, problems));
  FINISH("test_battery_level");
}
