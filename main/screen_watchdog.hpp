// ARMOR-NODE-HMI - the task watchdog of the chip set to PANIC over the drawing task (rules: core/screen_watchdog.hpp). Nothing here has run on a board.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#pragma once

#include "core/screen_watchdog.hpp"

namespace armor::screenwatch {

// Sets the watchdog to panic after `seconds` when `enabled`; off, it leaves the watchdog as the build set it. Called once, early.
void start(bool enabled, int seconds);

// Called by the drawing task itself, every second: the first call joins the watched tasks, the next ones report. Does nothing when the guard is off.
void report();

}  // namespace armor::screenwatch
