// ARMOR-NODE-HMI - the short name of a time zone for the header of the screen. The setting `time.zone` is a POSIX rule (summer time included); the screen says which cities it is. Pure: tested on a computer.
// The rules are the ones of the list of the web panel (panel/app.js, TIME_ZONES; tests/check_panel_text.py checks that every one has a name here). The names are cities, the same in every language,
// and plain ASCII so that every font of the screen has them.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#pragma once
#include <array>
#include <string>
#include <string_view>

namespace armor::hmi {

struct ZoneName {
  std::string_view rule;
  std::string_view name;
};

constexpr std::array<ZoneName, 21> kZoneNames{{
    {"UTC0", "UTC"},
    {"WET0WEST,M3.5.0/1,M10.5.0", "Lisbon / London"},
    {"CET-1CEST,M3.5.0,M10.5.0/3", "Madrid / Paris"},
    {"EET-2EEST,M3.5.0/3,M10.5.0/4", "Athens / Kyiv"},
    {"MSK-3", "Moscow"},
    {"GMT0", "Reykjavik"},
    {"<-03>3", "Sao Paulo"},
    {"EST5EDT,M3.2.0,M11.1.0", "New York"},
    {"CST6CDT,M3.2.0,M11.1.0", "Chicago"},
    {"MST7MDT,M3.2.0,M11.1.0", "Denver"},
    {"PST8PDT,M3.2.0,M11.1.0", "Los Angeles"},
    {"<-05>5", "Bogota"},
    {"<-04>4", "Caracas"},
    {"GST-4", "Dubai"},
    {"IST-5:30", "India"},
    {"<+07>-7", "Bangkok"},
    {"CST-8", "Shanghai"},
    {"JST-9", "Tokyo"},
    {"AEST-10AEDT,M10.1.0,M4.1.0/3", "Sydney"},
    {"NZST-12NZDT,M9.5.0,M4.1.0/3", "Auckland"},
    {"<+02>-2", "Cairo"},
}};

// The name of a rule; a rule that is not on the list is shown as it is, cut to 20 characters (the person typed it in the panel).
inline std::string zone_label(std::string_view rule) {
  for (const ZoneName& zone : kZoneNames)
    if (zone.rule == rule) return std::string(zone.name);
  if (rule.size() <= 20) return std::string(rule);
  return std::string(rule.substr(0, 19)) + "~";
}

}  // namespace armor::hmi
