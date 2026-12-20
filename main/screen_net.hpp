// ARMOR-NODE-HMI - what the network page of the screen asks the firmware for: the settings as they are, and the slow work (checking a password, searching for Wi-Fi networks, saving) done on a
// task of its own so that the screen never stops. The screen simulator has stand-ins for all of it (simulator/stubs.cpp).
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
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

enum class Job { kNone, kSignIn, kSearch, kSave, kWeb, kAccount, kPinEnter, kPinSet, kCardExport, kCardImport };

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

// The settings the Settings menu of the screen shows and changes (save() takes the changes).
struct Prefs {
  int brightness = 80, sleep_s = 300, volume = 60;
  bool alarm_sound = true;
  std::string min_severity = "warning";
  int siren_repeat_s = 30;
  bool camera_enabled = false;
  std::string camera_id;
  int camera_refresh_s = 5;
  bool server_enabled = false;
  std::string server_host;
  int server_port = 18080;
  bool public_enabled = false;
  std::string public_host;
  int public_port = 443;
  bool card_enabled = false, card_passwords = false, power_enabled = false;
  int pin_unlock_min = 5;
  int mic_silent_level = 3, mic_loud_level = 90;   // what the microphone test calls "nothing heard" and "too loud" (core/audio_test.hpp)
};
Prefs prefs();

// The PIN of the Settings menu (core/settings_pin.hpp), kept in flash. init() reads it once, at the start, on a task whose stack is in the internal memory.
void init();
struct PinState {
  bool set = false, unlocked = false;
  int locked_s = 0;
};
PinState pin_state();
bool pin_enter(const std::string& digits);   // answers with Job::kPinEnter: ok, or wait_s, or error "bad"
bool pin_set(const std::string& digits);     // the screen asks only inside a session or after an administrator signed in
void pin_close();

// The settings copy of the card (main/settings_file.hpp), with or without a passphrase. error: a short code.
bool card_export(const std::string& passphrase);
bool card_import(const std::string& passphrase);

}  // namespace armor::screen_net
