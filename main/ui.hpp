// ARMOR-NODE-HMI - what the screen shows: the mode of the system and the button to arm or disarm it, the alarms, the nodes, the voice assistant and the state of the link.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#pragma once
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "core/wifi_cover.hpp"

namespace armor::ui {

// What the screen needs to know that does not come from the server.
struct Context {
  std::string language = "en";
  bool voice_enabled = false;
  std::string wake_name = "armor";
  std::string ack = "pin";   // what a touch on "Acknowledge all" asks first: "pin", "confirm" or "off" (core/ack_flow.hpp)
  std::string ip;            // the panel's own address ("" until it has one)
  // What the Wi-Fi coverage icon of the header is drawn from (core/wifi_cover.hpp; the screen adds the state of the link to the server): read from the network every few seconds, the signal
  // already steadied by core/wifi_smooth.hpp.
  bool wifi_on = false;        // a Wi-Fi network is set up
  bool wifi_joined = false;    // ... and the node is on it with an address
  int wifi_rssi = 0;           // dBm, 0 while not known
  bool ethernet_up = false;    // the cable carries the traffic
  std::string version;
  std::string time_zone;   // time.zone: the POSIX rule; the header says which cities it is (core/zone_label.hpp)
  bool preflight = false;         // controls.preflight: ask the server for the check before arming and show it in the confirmation
  bool countdown_beeps = false;   // controls.countdown_beeps: beep while the exit or entry countdown runs
  bool camera = false;            // camera.enabled with an id: the screen offers the camera picture
  std::string camera_id;
  int camera_refresh_s = 5;
  bool update_check = false;      // system.update_check: look once a day for a newer release and offer it on the screen
  bool network_password = true;   // controls.screen_network_password: the network page asks for an administrator of the panel first
  const char* board_id = "";      // which image of a release is this panel's (a constant: the updater keeps the pointer)
  // The facts of the About page: a key of core/screen_text.hpp and the value. Asked once, when the page is opened.
  std::function<std::vector<std::pair<std::string, std::string>>()> about;
  std::function<void()> restart;   // restarts the panel after an install started or given up on the screen
  bool setup = false;        // no user yet: the screen only says how to set the panel up
  std::string setup_ssid;
};

// Builds the screen and starts refreshing it (twice a second) from the link, the voice assistant and `context`.
bool start(std::function<Context()> context);

}  // namespace armor::ui
