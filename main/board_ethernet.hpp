// ARMOR-NODE-HMI - the cable port of the board: the chip's own Ethernet MAC with an IP101 PHY on RMII. The shared main/network.cpp takes it through this function.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#pragma once
#include "esp_eth.h"

namespace armor {

// Creates the driver of the port, ready to be attached to the TCP/IP stack and started. Returns nullptr, after logging why, when the PHY does not answer.
esp_eth_handle_t ethernet_driver_create();

}  // namespace armor
