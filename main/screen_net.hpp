// ARMOR-NODE-HMI - what the network page of the screen asks the firmware for: the settings as they are, and the slow work (checking a password, searching for Wi-Fi networks, saving) done on a
// task of its own so that the screen never stops. The screen simulator has stand-ins for all of it (simulator/stubs.cpp).
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D). GPL-3.0-or-later.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "core/screen_net.hpp"
#include "core/web_access.hpp"

namespace armor::screen_net {

// The form filled with the stored settings (never a password), and what the network is doing now.
struct Current {
  screennet::Form form;
  screennet::Stored stored;
  std::string ip, gateway;   // "" until the panel has them
};
Current current();

struct Network {
  std::string ssid;
  int rssi = 0;
};

enum class Job { kNone, kSignIn, kSearch, kSave, kWeb, kAccount };

struct Result {
  std::uint32_t serial = 0;       // grows by one with every job that ends
  bool busy = false;
  Job job = Job::kNone;           // the job that ended
  bool ok = false;
  bool restart_needed = false;    // of a save that went through
  unsigned wait_s = 0;            // a sign-in refused for too many wrong passwords: how long
  std::string error;              // a short code ("wifi_busy", "scan_failed", the path of a refused setting)
  std::vector<Network> networks;  // of a search, strongest first
};
Result result();

// Each starts a job and says false when one is already running (or the task could not be made).
bool sign_in(const std::string& user, const std::string& password);   // an administrator of this panel
bool search();
bool save(const std::string& document);


// What the Web page of the screen shows.
struct Web {
  bool enabled = true, edit = false;
  webaccess::State state = webaccess::State::kOff;
  bool http = false, https = false;
  std::string address;       // "" until the panel has one
  std::string fingerprint;   // of the certificate, while HTTPS runs
};
Web web();
bool set_web(bool enabled, bool edit);                                       // the two switches: only the screen may set the second
bool create_account(const std::string& user, const std::string& password);    // the first administrator, only while the panel has none

}  // namespace armor::screen_net
