// ARMOR-NODE-HMI - one lock over the SDMMC controller shared by the SDIO link to the ESP32-C6 and the microSD card. Every command of the link and every sector of the card takes it
// (main/sdmmc_share.c, through the linker), so that a command of the card never runs in the middle of one of the link. Recursive.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
void armor_sdmmc_lock(void);
void armor_sdmmc_unlock(void);
#ifdef __cplusplus
}
#endif
