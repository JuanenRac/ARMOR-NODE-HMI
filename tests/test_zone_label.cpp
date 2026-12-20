// ARMOR-NODE-HMI host tests - the short name of a time zone in the header of the screen.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include <set>
#include <string>

#include "../core/zone_label.hpp"
#include "check.hpp"

using namespace armor::hmi;

int main() {
  CHECK(zone_label("UTC0") == "UTC");
  CHECK(zone_label("CET-1CEST,M3.5.0,M10.5.0/3") == "Madrid / Paris");
  CHECK(zone_label("JST-9") == "Tokyo");
  CHECK(zone_label("") == "");
  CHECK(zone_label("XYZ3") == "XYZ3");   // a rule typed in the panel is shown as it is
  CHECK(zone_label("ABCDEFGHIJKLMNOPQRSTUVWXYZ") == "ABCDEFGHIJKLMNOPQRS~");
  CHECK(zone_label("ABCDEFGHIJKLMNOPQRST") == "ABCDEFGHIJKLMNOPQRST");
  std::set<std::string_view> rules;
  for (const ZoneName& zone : kZoneNames) {
    CHECK(rules.insert(zone.rule).second);   // a rule once
    CHECK(!zone.name.empty() && zone.name.size() <= 20);
    for (const char c : zone.name) CHECK(static_cast<unsigned char>(c) >= 0x20 && static_cast<unsigned char>(c) < 0x7F);   // plain ASCII: every font has it
    CHECK(zone_label(zone.rule) == zone.name);
  }
  FINISH("zone_label");
}
