// A.R.M.O.R. - the emblem of the family drawn with LVGL 9 shapes (no picture in flash): dashed rings, disc, dashed hexagon, shield, radar sweep, crosshair and, for the solar
// screen, a sun in its core. The same emblem as the banners of the repositories. It calls nothing of the board.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#pragma once
#include <cstdint>

#include "lvgl.h"

namespace armor::brand {

constexpr std::uint32_t kInk = 0x07090C, kMetal = 0x141A22, kGreen = 0x00FF88, kCyan = 0x00E5FF, kSun = 0xFFB020;

// `scale` in 256ths of the banner size (radius 92): 448 gives an emblem 322 pixels wide. With `moving` the rings and the sweep turn; the object may be deleted at any time.
lv_obj_t* emblem(lv_obj_t* parent, int centre_x, int centre_y, int scale, bool moving, bool sun_core = true);

// The frame of the start-up picture: corners and circuit traces over the whole of `parent` (width x height).
void backdrop(lv_obj_t* parent, int width, int height);

}  // namespace armor::brand
