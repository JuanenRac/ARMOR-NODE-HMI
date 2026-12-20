// ARMOR-NODE-HMI - the board this firmware is built for: the Guition JC1060P470C (ESP32-P4 with an ESP32-C6 for the radio, 7-inch 1024 x 600 screen), and what the node says about it.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
//
// The file keeps the name board_s3.hpp because the firmware the node projects share (ARMOR-COMMON/firmware_base) includes it. The pins are in components/p4_board/include/board_p4_jc1060.h:
// a MIPI-DSI screen with a JD9165 controller, a GT911 touch controller, an IP101 Ethernet port, the ESP32-C6 on SDIO (Wi-Fi), one ES8311 codec with one microphone and an amplifier, and an
// RX8025 battery-backed clock. There is no Bluetooth set-up in this version and no battery gauge. Nothing here is verified on a board by this firmware.
#pragma once
#if defined(__has_include)
#if __has_include("sdkconfig.h")
#include "sdkconfig.h"
#endif
#endif

#include "../components/p4_board/include/board_p4_jc1060.h"

// The name the shared firmware uses for "this board has a cable port" (main/network.cpp then takes the driver of main/board_ethernet.cpp).
#ifndef ARMOR_BOARD_S3_ETH
#define ARMOR_BOARD_S3_ETH 1
#endif

namespace armor::board {

constexpr bool kHasEthernet = true;
// The image of the chip revision 1.x is not the one of the revision 3.x: each has its own name, so that the update from GitHub takes the right file.
#if defined(CONFIG_ESP32P4_SELECTS_REV_LESS_V3) && CONFIG_ESP32P4_SELECTS_REV_LESS_V3
constexpr const char* kId = "jc1060-rev1";
#else
constexpr const char* kId = "jc1060-rev3";
#endif
constexpr const char* kName = "Guition JC1060P470C";

constexpr int kLcdWidth = P4_SCREEN_WIDTH;
constexpr int kLcdHeight = P4_SCREEN_HEIGHT;
constexpr int kI2sPort = 0;
constexpr int kAudioSampleRate = 16000;   // what a voice needs: the speech service takes 16 kHz mono 16-bit

}  // namespace armor::board
