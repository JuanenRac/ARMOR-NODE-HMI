// ARMOR-NODE-HMI - the settings of the touch panel: what its web panel edits, what is stored in flash and what the firmware obeys.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
//
// One document (JSON) holds everything that differs from panel to panel, so the same firmware image serves every panel and nothing secret has to be compiled in. This
// file only reads, checks and writes that document; it touches no hardware, so all of it is tested on a computer. Passwords are never written back to the web panel: a
// section sent without a password (or with an empty one) keeps the stored one, and "password_set" tells the page that there is one.
//
// What is specific to this panel: the link to ARMOR-SERVER (where it is and who it signs in as), the screen (brightness and when it sleeps), the sound (volume) and the
// voice assistant (on or off, where the speech service is, the name it answers to). Nothing here can make the panel arm or disarm by itself: the person at the screen does.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "board_s3.hpp"
#include "command_sig.hpp"
#include "admin_sources.hpp"
#include "gateway_rescue.hpp"
#include "screen_watchdog.hpp"
#include "ack_flow.hpp"
#include "alarm_clip.hpp"
#include "audio_queue.hpp"
#include "audio_test.hpp"
#include "battery_level.hpp"
#include "settings_pin.hpp"
#include "json.hpp"
#include "mqtt_tls.hpp"
#include "net_text.hpp"
#include "store_check.hpp"
#include "node_id.hpp"
#include "server_pin.hpp"
#include "speech_end.hpp"
#include "stored_load.hpp"

namespace armor::config {

constexpr int kVersion = 1;
constexpr std::size_t kMaxPasswordText = 64;

enum class WifiSecurity { kOpen, kWpa2, kWpa3, kWpa2Wpa3 };
// The panel over plain HTTP only, over HTTP and HTTPS (a certificate the node made for itself), or over HTTPS only (port 80 sends the browser to HTTPS).
enum class WebMode { kHttp, kBoth, kHttps };
enum class BleMode { kOff, kSetup, kAlways };
// Where the Bluetooth pairing PIN comes from: derived from the setup code on the label (the default) or a random one made for each pairing and shown only on the node's own console.
enum class BlePasskeyMode { kDerived, kRandomDisplay, kFixed };   // when the node listens to a phone over Bluetooth
// When the node listens on its USB serial line for an Improv Wi-Fi packet (ESP Web Tools): never, only while no Wi-Fi network is stored (the default), or always.
enum class ImprovMode { kOff, kSetup, kAlways };
// How the node reaches the network: over the Ethernet cable (only the s3-eth board has one) or as a Wi-Fi station.
enum class Uplink { kWifi, kEthernet };

// The address of the Ethernet port: DHCP, or a fixed address, mask, gateway and DNS.
struct IpSettings {
  bool dhcp = true;
  std::string address, netmask = "255.255.255.0", gateway, dns1, dns2;
};

struct AccessPoint {
  bool enabled = false;
  std::string ssid = "ARMOR-NODE-HMI";
  WifiSecurity security = WifiSecurity::kWpa2;
  std::string password;
  int channel = 0;  // 0: one of 1, 6 or 11 chosen from the node's MAC
  bool hidden = false;
  int max_clients = 8;
  int tx_power_dbm = 15;
  int bandwidth_mhz = 20;
  std::string country = "ES";  // two capital letters: sets which channels and how much power the radio may use
  // The Wi-Fi password of the set-up access point (the one a node without users opens). Empty, as it always was: the setup code of the label is the password. With a key of its own
  // (8 to 63 characters) the label's code no longer opens that Wi-Fi, and a node already installed keeps working: nothing changes until this is set.
  std::string setup_password;
};

struct Network { std::string ssid, password; bool enabled = true; };
constexpr std::size_t kMaxBackupNetworks = 3;

struct Station {
  bool enabled = false;
  std::string ssid, password;
  // Tried in order, after the network above, whenever the current one cannot be joined for a while (main/network.cpp); never while the
  // network above still works. The same Wi-Fi password rules apply to each.
  std::vector<Network> backup;
};

struct Broker { std::string uri, username, password; bool enabled = true; };
constexpr std::size_t kMaxBackupBrokers = 2;

// A saved backup network or broker that is switched off keeps its name and its secret but is never tried. How many are on, and the one at `position` among them (null past the last).
template <typename Entry>
std::size_t enabled_count(const std::vector<Entry>& list) {
  std::size_t count = 0;
  for (const Entry& entry : list) if (entry.enabled) ++count;
  return count;
}
template <typename Entry>
const Entry* enabled_at(const std::vector<Entry>& list, std::size_t position) {
  for (const Entry& entry : list) if (entry.enabled && position-- == 0) return &entry;
  return nullptr;
}

struct Mqtt {
  bool enabled = false;  // a node that was never configured has no broker yet
  std::string uri, username, password;
  // Off by default: plain MQTT, as always. On: mqtts:// with the broker's certificate checked against ca_pem ONLY (the installation's own authority, PEM, see mqtt_tls.hpp).
  bool tls = false;
  std::string ca_pem;
  int heartbeat_s = 10;  // the keep-alive of the connection is twice this
  // Tried in order, after the broker above, whenever it cannot be reached for a while (main/mqtt_link.cpp); never while it still works.
  std::vector<Broker> backup;
};

// Where ARMOR-SERVER is and who the panel signs in as: a user an administrator made for it in Studio (an operator is enough; it never needs more).
// A second address of the same server for when the house one does not answer (core/server_route.hpp): off by default, always HTTPS.
struct PublicAddress {
  bool enabled = false;
  std::string host;
  int port = 443;
  std::string cert_sha256;   // "" : the usual certificate authorities (only with a password of its own)
  std::string password;      // its own password; "" : the house one, only when the certificate is the very one of the house
};

struct ServerLink {
  PublicAddress outside;     // "server.public"
  bool enabled = false;      // a panel that was never configured shows only its own setup
  std::string host;          // an IPv4 address or a name
  int port = 18080;
  bool tls = false;          // https:// (always checked: there is no way to accept any certificate; see server_pin.hpp)
  std::string cert_sha256;   // the SHA-256 fingerprint (64 lowercase hex digits) of the server's certificate, fixed when the panel is set up: https is accepted only when the server presents that certificate
  std::string cert_pem;      // alternative to the fingerprint: the certificate of the server (PEM); the connection is accepted only if the server presents a chain that ends at it
  std::string user;
  std::string password;
  int poll_s = 3;            // how often the screen asks for the state (and how often it asks when the live channel is not there)
  bool live_events = true;   // listen to the server's live channel for the panel (a WebSocket) and ask for the summary only as a fallback; off: only ask, every poll_s seconds
};

// The screen: how bright, and when it goes to sleep (a touch or an alarm wakes it).
struct Display {
  int brightness = 80;        // percent
  int sleep_s = 300;          // 0: never
  int night_brightness = 15;  // percent, from night_from to night_to (the hour of the panel's clock)
  int night_from = 22;
  int night_to = 7;
};

// The least serious alarm that makes a sound: a warning (every alarm), a high one or only a critical one.
enum class AlarmFloor { kWarning, kHigh, kCritical };

struct Audio {
  int volume = 60;            // percent
  bool alarm_sound = true;    // a tone when a new alarm arrives
  AlarmFloor min_severity = AlarmFloor::kWarning;   // below this severity an alarm makes no sound (the screen still shows it)
  int critical_min_volume = 40;   // percent: a siren or an alarm tone is never played quieter than this, even when the volume is lower or 0 (0 here: the volume decides, always)
  int siren_repeat_s = 30;        // seconds between the siren and its repeats while a critical alarm is unacknowledged (0: no repeats, 10 to 600)
  int siren_max_repeats = 10;     // how many times it repeats (1 to 100)
  int mic_silent_level = audiotest::kDefaultSilentLevel;   // the microphone test of the screen says "nothing heard" when its peak (0 to 100) stays at or below this (0 to 30)
  int mic_loud_level = audiotest::kDefaultLoudLevel;       // and "too loud" when it reaches this (50 to 100)
  int clip_max_bytes = 200000;    // the most audio the panel takes from the server for an alarm said out loud or a sound of its own (bytes of 16 kHz 16-bit mono; 3200 to 262144): a longer one is not played
  std::array<hmi::ToneChoice, hmi::kSourceKinds> tone_by_source{};   // the tone of the alarms of each origin (device, solar, electrical, network, alarm, other): by severity (the default), a tone, or none
};

// The voice assistant: the microphone is listened to only after a touch on the microphone button (unless voice.wake_word is on, which is off by default), and what is heard goes only to the speech service of the installation.
struct Voice {
  bool enabled = false;
  std::string url;                   // ARMOR-VOICE-AI, for example http://192.168.0.180:18090 (the service listens on the machine itself unless it was started to accept others, or sits behind a proxy)
  std::string wake_name = "armor";   // the name it answers to (shown on the screen)
  int listen_s = 8;                  // the longest it listens for one request
  std::string token;         // the service's token (X-Armor-Voice-Token): the service answers nobody without it
  bool wake_word = false;    // listen for the wake word (ARMOR-VOICE-AI /v1/wake) instead of waiting for a touch; off by default, and the service has its own switch (ARMOR_WAKE_WORD)
  bool wake_local = false;   // hear the wake word on the panel itself with a model on the board (core/wake_local.hpp) instead of sending sound to the service; off by default, and it does nothing until the firmware has a ready detector (none yet: the service is used)
  bool binary_turn = true;   // send the recording as raw bytes in a multipart request and ask for the spoken answer as raw bytes; off: the older request only (base64 in the answer)
  // Stop recording when the person stops talking (core/speech_end.hpp) instead of running to listen_s or a second touch. Off by default: nothing of it has run on a board.
  hmi::SpeechEndSettings end_of_speech;
};

// What the person at the panel is asked before an order that matters. `ack`: what a touch on "Acknowledge all" asks first (core/ack_flow.hpp): "pin" (the keypad; the default), "confirm"
// (a yes or a no) or "off" (one touch, as before). Acknowledging a critical alarm stops the server from going on warning people, so the safe way is the default.
struct Controls {
  hmi::AckMode ack = hmi::AckMode::kPin;
  // Ask the server for the check before arming and show what it found in the confirmation (core/preflight_view.hpp). Off by default; the server's option panel.preflight must be on too.
  bool preflight = false;
  // Beep while the exit or entry countdown runs (core/countdown.hpp). Off by default.
  bool countdown_beeps = false;
  // The network page of the screen asks for the user and password of an administrator of this panel first (checked on the panel, so it works with no network). On: whoever stands at the panel
  // could otherwise point it at another network.
  bool screen_network_password = true;
  // How long the Settings menu of the screen stays open after its PIN (core/settings_pin.hpp): 1, 5 or 60 minutes, chosen in its System section.
  int pin_unlock_min = 5;
  // The lock of that PIN after wrong tries: the number of tries before each lock (3 to 10), the first lock in seconds (10 to 3600; each next one doubles) and the longest one (never below
  // the first, up to 86400). The wrong tries are counted in flash, so switching the panel off gives no new tries.
  int pin_attempts = 3;
  int pin_lock_s = 60;
  int pin_lock_max_s = 900;
};

// The battery of the panel (core/battery_level.hpp): off by default. The board has no fuel gauge, so the charge is estimated from the voltage of the cell; a low charge is logged and shown on the screen.
struct Power {
  bool enabled = false;
  int low_percent = 20;
  int lost_confirm_s = 10;   // kept for stored documents; this board cannot tell whether the mains is there
  int capacity_mah = battery_level::kDefaultCapacityMah;
  int calibration = 1000;    // thousandths: corrects what the divider of the board differs from the schematic
  std::string curve = battery_level::kDefaultCurve;   // "mv:percent,..."
};

// The microSD card of the board (core/sd_plan.hpp, main/sd_card.cpp): off by default. `passwords` allows an export of the settings to the card that holds the passwords, encrypted with a passphrase.
struct Card {
  bool enabled = false;
  bool passwords = false;
};

// The panel's own record of events in its storage (core/event_log.hpp): off by default. Rotates in `keep` files of `max_kb` each, so it never fills the storage.
struct Storage {
  bool enabled = false;
  int max_kb = 256;
  int keep = 4;
};

// The camera picture on demand (core/still_view.hpp): off by default; shows the camera `id` while the person has it open, a new picture every `refresh_s` seconds (2 to 60).
// The server's option panel.camera_view must be on too.
struct Camera {
  bool enabled = false;
  std::string id;
  int refresh_s = 5;
};

// What time the node believes it is: a time server on the Internet (or the browser's clock when that is off) and the zone the local time is
// shown in. The zone is a POSIX TZ rule, so summer time changes by itself ("CET-1CEST,M3.5.0,M10.5.0/3" is Spain); "UTC0" is no offset.
struct Clock {
  bool ntp_enabled = true;
  bool rtc_enabled = true;   // use the board's battery-backed clock (PCF85063A): the node's clock starts from it and it follows the node's clock
  std::string ntp = "pool.ntp.org";
  std::string zone = "UTC0";
};

struct Settings {
  Card card;
  // The question to the server's store of firmware packages ("firmware_store": the switch, off by default, the address of the server and the node's token; see core/store_check.hpp).
  store_check::Setup firmware_store;
  std::string node_id;
  std::string node_name;
  Uplink uplink = board::kHasEthernet ? Uplink::kEthernet : Uplink::kWifi;   // the board's own way in until the panel says otherwise
  IpSettings ip;
  std::string hostname;  // empty: "armor-" + the node id
  AccessPoint ap;
  Station sta;
  Mqtt mqtt;
  Clock time;
  ServerLink server;
  Display display;
  Audio audio;
  Voice voice;
  Controls controls;
  Camera camera;
  Power power;
  Storage storage;
  WebMode web = WebMode::kBoth;
  bool web_enabled = true;   // web.enabled: the web access itself; also a button of the screen
  bool web_edit = false;     // web.edit: change things from a browser; off, the pages only read. Set only on the screen (api::put_config keeps it)
  std::string admin_sources;   // the networks that may use the panel; empty = the private ranges of a house (see admin_sources.hpp)
  BlePasskeyMode ble_passkey = BlePasskeyMode::kDerived;   // "derived" (default), "random_display" or "fixed"
  std::string ble_passkey_pin;   // the six digits of the mode "fixed" (a secret like the passwords); empty or not six digits: the PIN derived from the setup code
  // No longer used, and kept so that stored settings and what reads them stay as they are: an image that is refused, or whose writing was cut, is now always made unable to start
  // (core/slot_trust.hpp).
  bool ota_invalidate_rejected = false;
  // The orders the server sends to this node itself (restart, pause, standby...) are read only when signed with command_key (command_sig.hpp). On by default; it applies once the node has a
  // key: without one there is nothing to check a signature with, and the orders are taken as the broker delivers them. command_key is the 64 hexadecimal digits of the node's `command_key`
  // of the server (a secret like the passwords).
  bool control_require_sig = true;
  std::string command_key;
  BleMode ble = BleMode::kSetup;   // "setup": only while the node has no user; "always"; "off": the Bluetooth stack is not even started
  // Improv Wi-Fi over the USB cable: "setup" (only while the node has no Wi-Fi network stored), "always" or "off". See core/improv.hpp (should_listen).
  ImprovMode improv = ImprovMode::kSetup;
  // The waits before a retry. The defaults are the waits the firmware has always used (1 s growing to 30 s for the Wi-Fi, to 60 s for the broker, 20 % scatter).
  int retry_wifi_first_ms = 1000, retry_wifi_max_ms = 30000, retry_mqtt_first_ms = 1000, retry_mqtt_max_ms = 60000, retry_scatter_percent = 20;
  std::string language = "en";
  // A periodic, unconditional restart (disconnect_before_restart() then esp_restart()), independent of any fault: 0 means never. One of
  // {0, 1, 2, 3, 4, 6, 12, 24, 48} hours (auto_restart_hours_is_valid()).
  int auto_restart_hours = 0;
  // Wrong passwords the whole node lets through in a minute, from all addresses and names together (auth::LoginThrottle). 30 is how the node has always behaved; 0 turns this limit off (the limit of
  // each address and each person stays); at most 120.
  int login_limit_per_minute = 30;
  // With a fixed address and no answer from the gateway for `gateway_rescue_after_s` seconds, open the rescue Wi-Fi network (the set-up one, with its password) so that the address can be corrected,
  // and close it when the gateway answers again (core/gateway_rescue.hpp). On: the other way back was the BOOT button, which erases everything.
  bool gateway_rescue = true;
  int gateway_rescue_after_s = gatewayrescue::kDefaultAfterS;
  // The task watchdog of the chip set to PANIC and the drawing task among the tasks it watches: a screen that stops restarts the node after `watchdog_s` seconds (core/screen_watchdog.hpp).
  // On by default: a screen that stops restarts the node. Off: the watchdog stays as the build left it (as the node was before). Applies after a restart.
  bool watchdog_guard = true;
  int watchdog_s = screenwatch::kDefaultTimeoutS;
  // Look once a day (and 90 s after the start) for a newer release on GitHub and offer it on the screen. Installing is always a person's touch. Off: the panel only looks when asked.
  bool update_check = true;
  // Keep the secrets this node stores (the passwords of its networks and users, tokens, keys, PINs) sealed in its flash (core/secret_seal.hpp). On for a node set up from now on; a node whose stored settings say off stays
  // off. It needs no eFuse and does not encrypt the flash, so it does not protect against someone who reads the whole chip; the panel says so.
  bool seal_secrets = true;
  // A firmware uploaded by hand in the panel must come with the signature of its manifest (project, board, version and hash, made with the key of the releases) in the header
  // X-Armor-Signature, checked with fw_trust::manifest_signature_ok before the image is booted, as with an update from GitHub. On by default.
  bool ota_require_sig = true;
  // A firmware upload, a change or copy of the firmware slot, the download of the settings and a change that loosens a protection need HTTPS and the password again (sensitive_lock.hpp).
  bool sensitive_lock = true;
};

struct Problem {
  std::string path;  // "server.port"
  std::string code;  // "required", "too_long", "range", "invalid", "conflict", "reserved" ...
};
using Problems = std::vector<Problem>;

inline const char* to_text(WifiSecurity v) {
  switch (v) { case WifiSecurity::kOpen: return "open"; case WifiSecurity::kWpa2: return "wpa2"; case WifiSecurity::kWpa3: return "wpa3"; case WifiSecurity::kWpa2Wpa3: return "wpa2wpa3"; }
  return "wpa2";
}
inline const char* to_text(Uplink v) { return v == Uplink::kEthernet ? "ethernet" : "wifi"; }
inline const char* to_text(ImprovMode v) { return v == ImprovMode::kAlways ? "always" : v == ImprovMode::kOff ? "off" : "setup"; }
inline const char* to_text(BlePasskeyMode v) { return v == BlePasskeyMode::kRandomDisplay ? "random_display" : v == BlePasskeyMode::kFixed ? "fixed" : "derived"; }
inline const char* to_text(BleMode v) { return v == BleMode::kAlways ? "always" : v == BleMode::kOff ? "off" : "setup"; }
inline const char* to_text(WebMode v) { return v == WebMode::kHttps ? "https" : v == WebMode::kHttp ? "http" : "both"; }

// ---- the defaults of a node that has never been configured ---------------------------------------------------------------------

// `mac_tail` is the last three bytes of the node's MAC as six lowercase hexadecimal digits: it makes the first identity unique.
inline Settings default_settings(std::string_view mac_tail) {
  Settings s;
  s.node_id = "hmi-" + std::string(mac_tail);
  s.node_name = s.node_id;
  return s;
}

inline int effective_channel(const AccessPoint& ap, unsigned mac_sum) {
  if (ap.channel >= 1 && ap.channel <= 13) return ap.channel;
  constexpr int kNonOverlapping[3] = {1, 6, 11};
  return kNonOverlapping[mac_sum % 3];
}

// ---- reading -------------------------------------------------------------------------------------------------------------------

namespace detail {
template <typename E>
bool read_choice(const json::Value& parent, const char* name, std::initializer_list<std::pair<const char*, E>> options, E& target) {
  const json::Value* member = parent.get(name);
  if (member == nullptr) return true;
  if (!member->is_string()) return false;
  for (const auto& option : options) if (member->text == option.first) { target = option.second; return true; }
  return false;
}

inline void bad(Problems& problems, std::string path, const char* code) { problems.push_back({std::move(path), code}); }

// The host of a broker address ("mqtt://host:1883/path" -> "host"), lower case: what a stored password is tied to.
inline std::string broker_host(const std::string& uri) {
  const std::size_t scheme = uri.find("://");
  std::string rest = scheme == std::string::npos ? uri : uri.substr(scheme + 3);
  const std::size_t end = rest.find_first_of(":/");
  if (end != std::string::npos) rest.resize(end);
  for (char& c : rest) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  return rest;
}

inline void read_text(const json::Value& parent, const char* name, std::string& target, std::size_t longest, const std::string& path, Problems& problems) {
  const json::Value* member = parent.get(name);
  if (member == nullptr) return;
  if (!member->is_string()) { bad(problems, path, "invalid"); return; }
  if (member->text.size() > longest) { bad(problems, path, "too_long"); return; }
  target = member->text;
}

// A secret: absent or empty keeps the stored one; "<name>_clear": true erases it.
inline void read_secret(const json::Value& parent, const char* name, std::string& target, const std::string& path, Problems& problems) {
  if (parent.bool_or(std::string(name) + "_clear", false)) { target.clear(); return; }
  const json::Value* member = parent.get(name);
  if (member == nullptr) return;
  if (!member->is_string()) { bad(problems, path, "invalid"); return; }
  if (member->text.empty()) return;
  if (member->text.size() > kMaxPasswordText) { bad(problems, path, "too_long"); return; }
  target = member->text;
}

inline void read_bool(const json::Value& parent, const char* name, bool& target, const std::string& path, Problems& problems) {
  const json::Value* member = parent.get(name);
  if (member == nullptr) return;
  if (!member->is_bool()) { bad(problems, path, "invalid"); return; }
  target = member->boolean;
}

inline void read_int(const json::Value& parent, const char* name, int& target, long long lowest, long long highest, const std::string& path, Problems& problems) {
  const json::Value* member = parent.get(name);
  if (member == nullptr) return;
  if (!member->is_number()) { bad(problems, path, "invalid"); return; }
  const long long value = parent.integer_or(name, lowest - 1, lowest, highest);
  if (value < lowest || value > highest) { bad(problems, path, "range"); return; }
  target = static_cast<int>(value);
}
}  // namespace detail

// After the set-up the node has its own Wi-Fi network (named after the board, keyed with the setup code) only when nothing else reaches it: with a station network to join, the node
// is reached on that network and no permanent access point is left open with the setup code as its key. A person can still turn the access point on in the panel.
inline bool needs_own_network_after_setup(const Settings& s) {
  if (s.ap.enabled) return false;   // already set, keep it
  const bool station = s.sta.enabled && !s.sta.ssid.empty();
  const bool wired = board::kHasEthernet && s.uplink == Uplink::kEthernet;
  return !station && !wired;
}

// Applies the members present in `document` on top of `settings`; whatever the document omits stays as it was. The result is checked
// with validate(): read_settings() only reports a member of the wrong type or size.
inline void read_settings(const json::Value& document, Settings& s, Problems& problems) {
  using namespace detail;
  if (!document.is_object()) { bad(problems, "", "invalid"); return; }
  store_check::read_setup(document, s.firmware_store, [&](const std::string& path, const char* code) { bad(problems, path, code); });
  if (const json::Value* node = document.get("node"); node != nullptr && node->is_object()) {
    read_text(*node, "id", s.node_id, kMaxNodeIdLength, "node.id", problems);
    read_text(*node, "name", s.node_name, 48, "node.name", problems);
    read_text(*node, "hostname", s.hostname, 32, "node.hostname", problems);
  }
  if (document.get("uplink") != nullptr && !read_choice<Uplink>(document, "uplink", {{"wifi", Uplink::kWifi}, {"ethernet", Uplink::kEthernet}}, s.uplink)) bad(problems, "uplink", "invalid");
  if (const json::Value* ip = document.get("ip"); ip != nullptr && ip->is_object()) {
    read_bool(*ip, "dhcp", s.ip.dhcp, "ip.dhcp", problems);
    read_text(*ip, "address", s.ip.address, 15, "ip.address", problems);
    read_text(*ip, "netmask", s.ip.netmask, 15, "ip.netmask", problems);
    read_text(*ip, "gateway", s.ip.gateway, 15, "ip.gateway", problems);
    read_text(*ip, "dns1", s.ip.dns1, 15, "ip.dns1", problems);
    read_text(*ip, "dns2", s.ip.dns2, 15, "ip.dns2", problems);
  }
  if (const json::Value* ap = document.get("ap"); ap != nullptr && ap->is_object()) {
    read_bool(*ap, "enabled", s.ap.enabled, "ap.enabled", problems);
    read_text(*ap, "ssid", s.ap.ssid, 32, "ap.ssid", problems);
    if (!read_choice<WifiSecurity>(*ap, "security", {{"open", WifiSecurity::kOpen}, {"wpa2", WifiSecurity::kWpa2}, {"wpa3", WifiSecurity::kWpa3}, {"wpa2wpa3", WifiSecurity::kWpa2Wpa3}}, s.ap.security)) bad(problems, "ap.security", "invalid");
    read_secret(*ap, "password", s.ap.password, "ap.password", problems);
    read_secret(*ap, "setup_password", s.ap.setup_password, "ap.setup_password", problems);
    read_int(*ap, "channel", s.ap.channel, 0, 13, "ap.channel", problems);
    read_bool(*ap, "hidden", s.ap.hidden, "ap.hidden", problems);
    read_int(*ap, "max_clients", s.ap.max_clients, 1, 10, "ap.max_clients", problems);
    read_int(*ap, "tx_power_dbm", s.ap.tx_power_dbm, 2, 20, "ap.tx_power_dbm", problems);
    {   // 20 or 40 MHz only: anything between would be run as 20 by the radio, so it is refused rather than accepted and ignored
      int bandwidth = s.ap.bandwidth_mhz;
      read_int(*ap, "bandwidth_mhz", bandwidth, 20, 40, "ap.bandwidth_mhz", problems);
      if (bandwidth == 20 || bandwidth == 40) s.ap.bandwidth_mhz = bandwidth;
      else if (bandwidth != s.ap.bandwidth_mhz) bad(problems, "ap.bandwidth_mhz", "range");
    }
    read_text(*ap, "country", s.ap.country, 2, "ap.country", problems);
  }
  if (const json::Value* sta = document.get("sta"); sta != nullptr && sta->is_object()) {
    read_bool(*sta, "enabled", s.sta.enabled, "sta.enabled", problems);
    read_text(*sta, "ssid", s.sta.ssid, 32, "sta.ssid", problems);
    read_secret(*sta, "password", s.sta.password, "sta.password", problems);
    if (const json::Value* backup = sta->get("backup"); backup != nullptr) {
      if (!backup->is_array()) bad(problems, "sta.backup", "invalid");
      // A "backup" the document sends replaces the stored list, never adds to it - a save after removing one in the panel must not
      // leave the one just removed behind (found for real: deleting backup brokers and saving brought them straight back).
      else {
        // The panel never holds a stored password (it only learns that there is one), so an entry that arrives without one is the same
        // network as before and keeps its password; one with a new name is a different network and starts without.
        const std::vector<Network> before = std::move(s.sta.backup);
        s.sta.backup.clear();
        // More than fit is never fatal: an older or hand-edited document with extra entries loses only the ones past the limit, not
        // the whole node (a broker and the rest of the settings have nothing to do with how many backup networks were once saved).
        for (std::size_t i = 0; i < backup->items.size() && i < kMaxBackupNetworks; ++i) {
          const json::Value& item = backup->items[i];
          const std::string base = "sta.backup." + std::to_string(i) + ".";
          Network network;
          if (!item.is_object()) { bad(problems, base + "ssid", "invalid"); continue; }
          read_text(item, "ssid", network.ssid, 32, base + "ssid", problems);
          for (const Network& old : before) if (old.ssid == network.ssid) { network.password = old.password; network.enabled = old.enabled; break; }
          read_secret(item, "password", network.password, base + "password", problems);
          read_bool(item, "enabled", network.enabled, base + "enabled", problems);
          s.sta.backup.push_back(network);
        }
      }
    }
  }
  if (const json::Value* mqtt = document.get("mqtt"); mqtt != nullptr && mqtt->is_object()) {
    read_bool(*mqtt, "enabled", s.mqtt.enabled, "mqtt.enabled", problems);
    const std::string stored_broker_host = broker_host(s.mqtt.uri);
    read_text(*mqtt, "uri", s.mqtt.uri, 160, "mqtt.uri", problems);
    read_text(*mqtt, "username", s.mqtt.username, 64, "mqtt.username", problems);
    // The stored password follows the broker it was made for: pointing the node at another host without typing a password does not send the old one there.
    if (broker_host(s.mqtt.uri) != stored_broker_host) s.mqtt.password.clear();
    read_secret(*mqtt, "password", s.mqtt.password, "mqtt.password", problems);
    read_int(*mqtt, "heartbeat_s", s.mqtt.heartbeat_s, 2, 300, "mqtt.heartbeat_s", problems);
    read_bool(*mqtt, "tls", s.mqtt.tls, "mqtt.tls", problems);
    if (mqtt->get("ca_pem") != nullptr) {
      read_text(*mqtt, "ca_pem", s.mqtt.ca_pem, mqtt_tls::kMaxCaPem, "mqtt.ca_pem", problems);
      s.mqtt.ca_pem = mqtt_tls::normalize(s.mqtt.ca_pem);
    }
    read_text(*mqtt, "ntp", s.time.ntp, 64, "mqtt.ntp", problems);   // where older documents kept it
    if (const json::Value* backup = mqtt->get("backup"); backup != nullptr) {
      if (!backup->is_array()) bad(problems, "mqtt.backup", "invalid");
      // A "backup" the document sends replaces the stored list, never adds to it (see sta.backup above - the same bug, found on the
      // broker page: removing backup brokers and saving brought them straight back).
      else {
        // Same as the backup networks: an entry that arrives without a password is the same account as before (same user, same host,
        // on the same slot or at the same address) and keeps it; one pointed at another host starts without.
        const std::vector<Broker> before = std::move(s.mqtt.backup);
        s.mqtt.backup.clear();
        // Same as sta.backup above: more entries than fit just lose the extras, not the rest of the node's settings.
        for (std::size_t i = 0; i < backup->items.size() && i < kMaxBackupBrokers; ++i) {
          const json::Value& item = backup->items[i];
          const std::string base = "mqtt.backup." + std::to_string(i) + ".";
          Broker broker;
          if (!item.is_object()) { bad(problems, base + "uri", "invalid"); continue; }
          read_text(item, "uri", broker.uri, 160, base + "uri", problems);
          read_text(item, "username", broker.username, 64, base + "username", problems);
          for (std::size_t k = 0; k < before.size(); ++k) {
            if (before[k].username == broker.username && broker_host(before[k].uri) == broker_host(broker.uri) && (k == i || before[k].uri == broker.uri)) { broker.password = before[k].password; broker.enabled = before[k].enabled; break; }
          }
          read_secret(item, "password", broker.password, base + "password", problems);
          read_bool(item, "enabled", broker.enabled, base + "enabled", problems);
          s.mqtt.backup.push_back(broker);
        }
      }
    }
  }
  if (const json::Value* server = document.get("server"); server != nullptr && server->is_object()) {
    read_bool(*server, "enabled", s.server.enabled, "server.enabled", problems);
    const std::string stored_server_host = broker_host(s.server.host);
    read_text(*server, "host", s.server.host, 64, "server.host", problems);
    // The server password belongs to that server: another host without a typed password starts without one.
    if (broker_host(s.server.host) != stored_server_host) s.server.password.clear();
    read_int(*server, "port", s.server.port, 1, 65535, "server.port", problems);
    read_bool(*server, "tls", s.server.tls, "server.tls", problems);
    {
      std::string typed = s.server.cert_sha256;
      read_text(*server, "cert_sha256", typed, 128, "server.cert_sha256", problems);
      s.server.cert_sha256 = server_pin::normalize(typed);
      if (!typed.empty() && s.server.cert_sha256.empty()) bad(problems, "server.cert_sha256", "invalid");
    }
    read_text(*server, "cert_pem", s.server.cert_pem, 4000, "server.cert_pem", problems);
    read_text(*server, "user", s.server.user, 48, "server.user", problems);
    read_secret(*server, "password", s.server.password, "server.password", problems);
    read_int(*server, "poll_s", s.server.poll_s, 1, 60, "server.poll_s", problems);
    read_bool(*server, "live_events", s.server.live_events, "server.live_events", problems);
    if (const json::Value* outside = server->get("public"); outside != nullptr && outside->is_object()) {
      PublicAddress& o = s.server.outside;
      read_bool(*outside, "enabled", o.enabled, "server.public.enabled", problems);
      const std::string stored_host = o.host;
      const int stored_port = o.port;
      const std::string stored_print = o.cert_sha256;
      read_text(*outside, "host", o.host, 64, "server.public.host", problems);
      read_int(*outside, "port", o.port, 1, 65535, "server.public.port", problems);
      std::string typed = o.cert_sha256;
      read_text(*outside, "cert_sha256", typed, 128, "server.public.cert_sha256", problems);
      o.cert_sha256 = server_pin::normalize(typed);
      if (!typed.empty() && o.cert_sha256.empty()) bad(problems, "server.public.cert_sha256", "invalid");
      // the password belongs to that destination: another host, port or certificate without a typed password starts without one
      if (o.host != stored_host || o.port != stored_port || o.cert_sha256 != stored_print) o.password.clear();
      read_secret(*outside, "password", o.password, "server.public.password", problems);
    }
  }
  if (const json::Value* display = document.get("display"); display != nullptr && display->is_object()) {
    read_int(*display, "brightness", s.display.brightness, 5, 100, "display.brightness", problems);
    read_int(*display, "sleep_s", s.display.sleep_s, 0, 3600, "display.sleep_s", problems);
    read_int(*display, "night_brightness", s.display.night_brightness, 1, 100, "display.night_brightness", problems);
    read_int(*display, "night_from", s.display.night_from, 0, 23, "display.night_from", problems);
    read_int(*display, "night_to", s.display.night_to, 0, 23, "display.night_to", problems);
  }
  if (const json::Value* audio = document.get("audio"); audio != nullptr && audio->is_object()) {
    read_int(*audio, "volume", s.audio.volume, 0, 100, "audio.volume", problems);
    read_bool(*audio, "alarm_sound", s.audio.alarm_sound, "audio.alarm_sound", problems);
    read_int(*audio, "critical_min_volume", s.audio.critical_min_volume, 0, 100, "audio.critical_min_volume", problems);
    read_int(*audio, "mic_silent_level", s.audio.mic_silent_level, audiotest::kMinSilentLevel, audiotest::kMaxSilentLevel, "audio.mic_silent_level", problems);
    read_int(*audio, "mic_loud_level", s.audio.mic_loud_level, audiotest::kMinLoudLevel, audiotest::kMaxLoudLevel, "audio.mic_loud_level", problems);
    if (audio->get("siren_repeat_s") != nullptr) {
      int every = s.audio.siren_repeat_s;
      read_int(*audio, "siren_repeat_s", every, 0, hmi::kRepeatEveryMax, "audio.siren_repeat_s", problems);
      if (!hmi::repeat_every_is_valid(every)) bad(problems, "audio.siren_repeat_s", "range"); else s.audio.siren_repeat_s = every;
    }
    read_int(*audio, "siren_max_repeats", s.audio.siren_max_repeats, hmi::kRepeatsMin, hmi::kRepeatsMax, "audio.siren_max_repeats", problems);
    read_int(*audio, "clip_max_bytes", s.audio.clip_max_bytes, static_cast<int>(clip::kMinBytes), static_cast<int>(clip::kMaxBytesCeiling), "audio.clip_max_bytes", problems);
    if (const json::Value* tones = audio->get("tone_by_source"); tones != nullptr) {
      if (!tones->is_object()) bad(problems, "audio.tone_by_source", "invalid");
      else {
        for (int kind = 0; kind < hmi::kSourceKinds; ++kind) {
          const json::Value* chosen = tones->get(hmi::source_name(kind));
          if (chosen == nullptr) continue;
          hmi::ToneChoice tone = hmi::ToneChoice::kAuto;
          if (!chosen->is_string() || !hmi::tone_from_name(chosen->text, tone)) bad(problems, std::string("audio.tone_by_source.") + hmi::source_name(kind), "invalid");
          else s.audio.tone_by_source[static_cast<std::size_t>(kind)] = tone;
        }
      }
    }
    if (audio->get("min_severity") != nullptr && !read_choice<AlarmFloor>(*audio, "min_severity", {{"warning", AlarmFloor::kWarning}, {"high", AlarmFloor::kHigh}, {"critical", AlarmFloor::kCritical}}, s.audio.min_severity)) bad(problems, "audio.min_severity", "invalid");
  }
  if (const json::Value* controls = document.get("controls"); controls != nullptr && controls->is_object()) {
    if (const json::Value* ack = controls->get("ack"); ack != nullptr && (!ack->is_string() || !hmi::parse_ack_mode(ack->text, s.controls.ack))) bad(problems, "controls.ack", "invalid");
    read_bool(*controls, "preflight", s.controls.preflight, "controls.preflight", problems);
    read_bool(*controls, "countdown_beeps", s.controls.countdown_beeps, "controls.countdown_beeps", problems);
    read_bool(*controls, "screen_network_password", s.controls.screen_network_password, "controls.screen_network_password", problems);
    read_int(*controls, "pin_unlock_min", s.controls.pin_unlock_min, 1, 60, "controls.pin_unlock_min", problems);
    read_int(*controls, "pin_attempts", s.controls.pin_attempts, settingspin::kAttemptsMin, settingspin::kAttemptsMax, "controls.pin_attempts", problems);
    read_int(*controls, "pin_lock_s", s.controls.pin_lock_s, settingspin::kLockSecondsMin, settingspin::kLockSecondsMax, "controls.pin_lock_s", problems);
    read_int(*controls, "pin_lock_max_s", s.controls.pin_lock_max_s, settingspin::kLockSecondsMin, settingspin::kLockMaxSecondsCeiling, "controls.pin_lock_max_s", problems);
  }
  if (const json::Value* card = document.get("card"); card != nullptr && card->is_object()) {
    read_bool(*card, "enabled", s.card.enabled, "card.enabled", problems);
    read_bool(*card, "passwords", s.card.passwords, "card.passwords", problems);
  }
  if (const json::Value* camera = document.get("camera"); camera != nullptr && camera->is_object()) {
    read_bool(*camera, "enabled", s.camera.enabled, "camera.enabled", problems);
    read_text(*camera, "id", s.camera.id, 48, "camera.id", problems);
    for (char c : s.camera.id) {   // the id goes into the address of the picture: letters, digits and - _ . only
      const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.';
      if (!plain) { bad(problems, "camera.id", "invalid"); break; }
    }
    read_int(*camera, "refresh_s", s.camera.refresh_s, 2, 60, "camera.refresh_s", problems);
  }
  if (const json::Value* power = document.get("power"); power != nullptr && power->is_object()) {
    read_bool(*power, "enabled", s.power.enabled, "power.enabled", problems);
    read_int(*power, "low_percent", s.power.low_percent, 5, 50, "power.low_percent", problems);
    read_int(*power, "lost_confirm_s", s.power.lost_confirm_s, 3, 120, "power.lost_confirm_s", problems);
    read_int(*power, "capacity_mah", s.power.capacity_mah, battery_level::kMinCapacityMah, battery_level::kMaxCapacityMah, "power.capacity_mah", problems);
    read_int(*power, "calibration", s.power.calibration, battery_level::kMinCalibration, battery_level::kMaxCalibration, "power.calibration", problems);
    read_text(*power, "curve", s.power.curve, 160, "power.curve", problems);
    battery_level::Curve curve;
    if (!battery_level::read_curve(s.power.curve, curve)) bad(problems, "power.curve", "invalid");
  }
  if (const json::Value* storage = document.get("storage"); storage != nullptr && storage->is_object()) {
    read_bool(*storage, "enabled", s.storage.enabled, "storage.enabled", problems);
    read_int(*storage, "max_kb", s.storage.max_kb, 16, 4096, "storage.max_kb", problems);
    read_int(*storage, "keep", s.storage.keep, 2, 10, "storage.keep", problems);
  }
  if (const json::Value* voice = document.get("voice"); voice != nullptr && voice->is_object()) {
    read_bool(*voice, "enabled", s.voice.enabled, "voice.enabled", problems);
    const std::string stored_voice_host = broker_host(s.voice.url);
    read_text(*voice, "url", s.voice.url, 160, "voice.url", problems);
    // The token belongs to that service: another host without a typed token starts without one.
    if (broker_host(s.voice.url) != stored_voice_host) s.voice.token.clear();
    read_secret(*voice, "token", s.voice.token, "voice.token", problems);
    read_text(*voice, "wake_name", s.voice.wake_name, 24, "voice.wake_name", problems);
    read_bool(*voice, "wake_word", s.voice.wake_word, "voice.wake_word", problems);
    read_bool(*voice, "wake_local", s.voice.wake_local, "voice.wake_local", problems);
    read_bool(*voice, "binary_turn", s.voice.binary_turn, "voice.binary_turn", problems);
    read_int(*voice, "listen_s", s.voice.listen_s, 2, 15, "voice.listen_s", problems);   // the service takes 15 seconds of audio at most (480 KB)
    hmi::SpeechEndSettings& eos = s.voice.end_of_speech;
    read_bool(*voice, "end_of_speech", eos.enabled, "voice.end_of_speech", problems);
    read_int(*voice, "silence_ms", eos.silence_ms, 300, 3000, "voice.silence_ms", problems);
    read_int(*voice, "min_speech_ms", eos.min_speech_ms, 80, 1500, "voice.min_speech_ms", problems);
    read_int(*voice, "level_percent", eos.level_percent, 150, 1000, "voice.level_percent", problems);
    read_int(*voice, "min_level", eos.min_level, 50, 4000, "voice.min_level", problems);
    read_int(*voice, "lead_ms", eos.lead_ms, 1000, 15000, "voice.lead_ms", problems);
    read_int(*voice, "calibrate_ms", eos.calibrate_ms, 100, 1000, "voice.calibrate_ms", problems);
  }
  if (const json::Value* web = document.get("web"); web != nullptr && web->is_object()) {
    read_bool(*web, "enabled", s.web_enabled, "web.enabled", problems);
    read_bool(*web, "edit", s.web_edit, "web.edit", problems);
    if (!read_choice<WebMode>(*web, "mode", {{"http", WebMode::kHttp}, {"both", WebMode::kBoth}, {"https", WebMode::kHttps}}, s.web)) bad(problems, "web.mode", "invalid");
    if (web->get("admin_sources") != nullptr) {
      std::string sources = s.admin_sources;
      read_text(*web, "admin_sources", sources, adminsrc::kMaxText, "web.admin_sources", problems);
      if (!adminsrc::valid_list(sources)) bad(problems, "web.admin_sources", "invalid"); else s.admin_sources = sources;
    }
  }
  if (const json::Value* ble = document.get("ble"); ble != nullptr && ble->is_object()) {
    if (!read_choice<BleMode>(*ble, "mode", {{"off", BleMode::kOff}, {"setup", BleMode::kSetup}, {"always", BleMode::kAlways}}, s.ble)) bad(problems, "ble.mode", "invalid");
    if (!read_choice<BlePasskeyMode>(*ble, "passkey_mode", {{"derived", BlePasskeyMode::kDerived}, {"random_display", BlePasskeyMode::kRandomDisplay}, {"fixed", BlePasskeyMode::kFixed}}, s.ble_passkey)) bad(problems, "ble.passkey_mode", "invalid");
    read_secret(*ble, "passkey_pin", s.ble_passkey_pin, "ble.passkey_pin", problems);
  }
  if (const json::Value* improv = document.get("improv"); improv != nullptr && improv->is_object()) {
    if (!read_choice<ImprovMode>(*improv, "mode", {{"off", ImprovMode::kOff}, {"setup", ImprovMode::kSetup}, {"always", ImprovMode::kAlways}}, s.improv)) bad(problems, "improv.mode", "invalid");
  }
  if (const json::Value* retry = document.get("retry"); retry != nullptr && retry->is_object()) {
    read_int(*retry, "wifi_first_ms", s.retry_wifi_first_ms, 200, 60000, "retry.wifi_first_ms", problems);
    read_int(*retry, "wifi_max_ms", s.retry_wifi_max_ms, 200, 600000, "retry.wifi_max_ms", problems);
    read_int(*retry, "mqtt_first_ms", s.retry_mqtt_first_ms, 200, 60000, "retry.mqtt_first_ms", problems);
    read_int(*retry, "mqtt_max_ms", s.retry_mqtt_max_ms, 200, 600000, "retry.mqtt_max_ms", problems);
    read_int(*retry, "scatter_percent", s.retry_scatter_percent, 0, 90, "retry.scatter_percent", problems);
  }
  if (const json::Value* time = document.get("time"); time != nullptr && time->is_object()) {
    read_bool(*time, "ntp_enabled", s.time.ntp_enabled, "time.ntp_enabled", problems);
    read_bool(*time, "rtc_enabled", s.time.rtc_enabled, "time.rtc_enabled", problems);
    read_text(*time, "ntp", s.time.ntp, 64, "time.ntp", problems);
    read_text(*time, "zone", s.time.zone, 48, "time.zone", problems);
  }
  if (const json::Value* ui = document.get("ui"); ui != nullptr && ui->is_object()) read_text(*ui, "language", s.language, 4, "ui.language", problems);
  if (const json::Value* system = document.get("system"); system != nullptr && system->is_object()) {
    read_int(*system, "auto_restart_hours", s.auto_restart_hours, 0, 48, "system.auto_restart_hours", problems);
    read_bool(*system, "update_check", s.update_check, "system.update_check", problems);
    read_int(*system, "login_limit_per_minute", s.login_limit_per_minute, 0, 120, "system.login_limit_per_minute", problems);
    read_bool(*system, "gateway_rescue", s.gateway_rescue, "system.gateway_rescue", problems);
    read_int(*system, "gateway_rescue_after_s", s.gateway_rescue_after_s, gatewayrescue::kMinAfterS, gatewayrescue::kMaxAfterS, "system.gateway_rescue_after_s", problems);
    read_bool(*system, "watchdog_guard", s.watchdog_guard, "system.watchdog_guard", problems);
    read_int(*system, "watchdog_s", s.watchdog_s, screenwatch::kMinTimeoutS, screenwatch::kMaxTimeoutS, "system.watchdog_s", problems);
  }
  if (const json::Value* security = document.get("security"); security != nullptr && security->is_object()) {
    read_bool(*security, "seal_secrets", s.seal_secrets, "security.seal_secrets", problems);
    read_bool(*security, "ota_invalidate_rejected", s.ota_invalidate_rejected, "security.ota_invalidate_rejected", problems);
    read_bool(*security, "control_require_sig", s.control_require_sig, "security.control_require_sig", problems);
    read_bool(*security, "ota_require_sig", s.ota_require_sig, "security.ota_require_sig", problems);
    read_bool(*security, "sensitive_lock", s.sensitive_lock, "security.sensitive_lock", problems);
    read_secret(*security, "command_key", s.command_key, "security.command_key", problems);
  }
}

// ---- checking ------------------------------------------------------------------------------------------------------------------

// A POSIX TZ rule: letters, digits, signs, commas, dots, colons, slashes and angle brackets, nothing else (it goes to setenv()).
inline bool time_zone_is_valid(std::string_view zone) {
  if (zone.empty() || zone.size() > 48) return false;
  for (const char c : zone) {
    const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c == '-' || c == ',' || c == '.' || c == ':' || c == '/' || c == '<' || c == '>';
    if (!ok) return false;
  }
  return true;
}

inline bool language_is_known(std::string_view code) {
  for (const char* known : {"en", "es", "de", "fr", "it", "ja", "zh", "pt"}) if (code == known) return true;
  return false;
}

inline bool auto_restart_hours_is_valid(int hours) {
  for (const int known : {0, 1, 2, 3, 4, 6, 12, 24, 48}) if (hours == known) return true;
  return false;
}

// A device name: it becomes a piece of an MQTT topic (the same rule as the contract's device name).
inline bool valid_device_name(std::string_view name) {
  if (name.empty() || name.size() > 32 || name.front() == '-' || name.front() == '_') return false;
  for (const char c : name) if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
  return true;
}

inline bool broker_uri_is_valid(std::string_view uri) {
  std::string_view rest;
  if (uri.substr(0, 7) == "mqtt://") rest = uri.substr(7);
  else if (uri.substr(0, 8) == "mqtts://") rest = uri.substr(8);
  else return false;
  const std::size_t colon = rest.find(':');
  const std::string_view host = rest.substr(0, colon);
  if (!net::valid_host(host)) return false;
  if (colon == std::string_view::npos) return true;
  const std::string_view port = rest.substr(colon + 1);
  if (port.empty() || port.size() > 5) return false;
  unsigned value = 0;
  for (const char c : port) { if (c < '0' || c > '9') return false; value = value * 10 + static_cast<unsigned>(c - '0'); }
  return value >= 1 && value <= 65535;
}

// A plain http:// or https:// address of a service on the network: host, optional port, no user and no path beyond a closing slash.
inline bool service_url_is_valid(std::string_view url) {
  std::string_view rest;
  if (url.substr(0, 7) == "http://") rest = url.substr(7);
  else if (url.substr(0, 8) == "https://") rest = url.substr(8);
  else return false;
  if (!rest.empty() && rest.back() == '/') rest.remove_suffix(1);
  if (rest.find('/') != std::string_view::npos || rest.find('@') != std::string_view::npos) return false;
  const std::size_t colon = rest.find(':');
  if (!net::valid_host(rest.substr(0, colon))) return false;
  if (colon == std::string_view::npos) return true;
  const std::string_view port = rest.substr(colon + 1);
  if (port.empty() || port.size() > 5) return false;
  unsigned value = 0;
  for (const char c : port) { if (c < '0' || c > '9') return false; value = value * 10 + static_cast<unsigned>(c - '0'); }
  return value >= 1 && value <= 65535;
}

inline Problems validate(const Settings& s) {
  using detail::bad;
  Problems problems;
  if (!node_id_is_valid(s.node_id)) bad(problems, "node.id", "invalid");
  std::size_t name_characters = 0;
  if (s.node_name.empty()) bad(problems, "node.name", "required");
  else if (!net::valid_utf8(s.node_name, &name_characters) || name_characters > 48) bad(problems, "node.name", "invalid");
  if (!language_is_known(s.language)) bad(problems, "ui.language", "invalid");
  if (!auto_restart_hours_is_valid(s.auto_restart_hours)) bad(problems, "system.auto_restart_hours", "invalid");
  if (s.retry_wifi_max_ms < s.retry_wifi_first_ms) bad(problems, "retry.wifi_max_ms", "invalid");     // the ceiling is never below the first wait
  if (s.retry_mqtt_max_ms < s.retry_mqtt_first_ms) bad(problems, "retry.mqtt_max_ms", "invalid");
  if (!s.hostname.empty() && !net::valid_hostname(s.hostname)) bad(problems, "node.hostname", "invalid");
  if (!settingspin::minutes_is_valid(s.controls.pin_unlock_min)) bad(problems, "controls.pin_unlock_min", "range");
  if (!settingspin::attempts_is_valid(s.controls.pin_attempts)) bad(problems, "controls.pin_attempts", "range");
  if (!settingspin::lock_is_valid(s.controls.pin_lock_s, s.controls.pin_lock_max_s)) bad(problems, "controls.pin_lock_max_s", "range");   // the longest lock is never below the first
  if (s.audio.critical_min_volume < 0 || s.audio.critical_min_volume > 100) bad(problems, "audio.critical_min_volume", "range");
  if (s.audio.mic_silent_level < audiotest::kMinSilentLevel || s.audio.mic_silent_level > audiotest::kMaxSilentLevel) bad(problems, "audio.mic_silent_level", "range");
  if (s.audio.mic_loud_level < audiotest::kMinLoudLevel || s.audio.mic_loud_level > audiotest::kMaxLoudLevel) bad(problems, "audio.mic_loud_level", "range");
  if (!hmi::repeat_every_is_valid(s.audio.siren_repeat_s)) bad(problems, "audio.siren_repeat_s", "range");
  if (s.audio.siren_max_repeats < hmi::kRepeatsMin || s.audio.siren_max_repeats > hmi::kRepeatsMax) bad(problems, "audio.siren_max_repeats", "range");
  if (s.audio.clip_max_bytes < static_cast<int>(clip::kMinBytes) || s.audio.clip_max_bytes > static_cast<int>(clip::kMaxBytesCeiling)) bad(problems, "audio.clip_max_bytes", "range");

  // the way in: the Ethernet cable (only the s3-eth board has one), with DHCP or a fixed address, or Wi-Fi
  if (s.uplink == Uplink::kEthernet && !board::kHasEthernet) bad(problems, "uplink", "not_available");
  if (s.uplink == Uplink::kEthernet && !s.ip.dhcp) {
    std::uint32_t address = 0, mask = 0, gateway = 0, dns = 0;
    const bool address_ok = net::parse_ipv4(s.ip.address, address), mask_ok = net::parse_ipv4(s.ip.netmask, mask) && net::valid_netmask(mask);
    if (!address_ok || !net::usable_host_address(address)) bad(problems, "ip.address", s.ip.address.empty() ? "required" : "invalid");
    if (!mask_ok) bad(problems, "ip.netmask", s.ip.netmask.empty() ? "required" : "invalid");
    if (address_ok && mask_ok && net::is_network_or_broadcast(address, mask)) bad(problems, "ip.address", "invalid");
    if (!net::parse_ipv4(s.ip.gateway, gateway) || !net::usable_host_address(gateway)) bad(problems, "ip.gateway", s.ip.gateway.empty() ? "required" : "invalid");
    else if (address_ok && mask_ok && !net::same_subnet(address, gateway, mask)) bad(problems, "ip.gateway", "outside_subnet");
    else if (address_ok && gateway == address) bad(problems, "ip.gateway", "conflict");
    if (!s.ip.dns1.empty() && !net::parse_ipv4(s.ip.dns1, dns)) bad(problems, "ip.dns1", "invalid");
    if (!s.ip.dns2.empty() && !net::parse_ipv4(s.ip.dns2, dns)) bad(problems, "ip.dns2", "invalid");
  }

  // Wi-Fi: a node on Wi-Fi has no other way in, so at least one of its two ways in must be on
  if (s.ap.enabled) {
    if (!net::valid_ssid(s.ap.ssid)) bad(problems, "ap.ssid", s.ap.ssid.empty() ? "required" : "invalid");
    if (s.ap.security != WifiSecurity::kOpen && !net::valid_wpa_passphrase(s.ap.password)) bad(problems, "ap.password", s.ap.password.empty() ? "required" : "invalid_key");
  }
  if (!s.ap.setup_password.empty() && !net::valid_wpa_passphrase(s.ap.setup_password)) bad(problems, "ap.setup_password", "invalid_key");
  if (!s.command_key.empty() && !command_sig::key_is_valid(s.command_key)) bad(problems, "security.command_key", "invalid");
  {   // the fixed PIN of the Bluetooth pairing: six digits when it is given, and given when the mode asks for it
    const auto six_digits = [](const std::string& text) { return text.size() == 6 && std::all_of(text.begin(), text.end(), [](char c) { return c >= '0' && c <= '9'; }); };
    if (!s.ble_passkey_pin.empty() && !six_digits(s.ble_passkey_pin)) bad(problems, "ble.passkey_pin", "invalid");
    else if (s.ble_passkey == BlePasskeyMode::kFixed && s.ble_passkey_pin.empty()) bad(problems, "ble.passkey_pin", "required");
  }
  if (s.ap.country.size() != 2 || !(s.ap.country[0] >= 'A' && s.ap.country[0] <= 'Z' && s.ap.country[1] >= 'A' && s.ap.country[1] <= 'Z')) bad(problems, "ap.country", "invalid");
  if (s.sta.enabled) {
    if (!net::valid_ssid(s.sta.ssid)) bad(problems, "sta.ssid", s.sta.ssid.empty() ? "required" : "invalid");
    if (!s.sta.password.empty() && !net::valid_wpa_passphrase(s.sta.password)) bad(problems, "sta.password", "invalid_key");
    for (std::size_t i = 0; i < s.sta.backup.size(); ++i) {
      const std::string base = "sta.backup." + std::to_string(i) + ".";
      const Network& network = s.sta.backup[i];
      if (!network.enabled) continue;   // switched off: nothing is asked of it
      if (!net::valid_ssid(network.ssid)) bad(problems, base + "ssid", network.ssid.empty() ? "required" : "invalid");
      if (!network.password.empty() && !net::valid_wpa_passphrase(network.password)) bad(problems, base + "password", "invalid_key");
    }
  }
  if (s.uplink == Uplink::kWifi && !s.ap.enabled && !s.sta.enabled) bad(problems, "sta.enabled", "required");

  // clock
  if (s.time.ntp_enabled && !net::valid_host(s.time.ntp)) bad(problems, "time.ntp", "invalid");
  if (!time_zone_is_valid(s.time.zone)) bad(problems, "time.zone", "invalid");

  // broker
  mqtt_tls::validate(s.mqtt, problems);
  if (s.mqtt.enabled) {
    if (s.mqtt.uri.empty()) bad(problems, "mqtt.uri", "required");
    else if (!broker_uri_is_valid(s.mqtt.uri)) bad(problems, "mqtt.uri", "invalid");
    for (std::size_t i = 0; i < s.mqtt.backup.size(); ++i) {
      const std::string base = "mqtt.backup." + std::to_string(i) + ".";
      if (s.mqtt.backup[i].enabled && !broker_uri_is_valid(s.mqtt.backup[i].uri)) bad(problems, base + "uri", s.mqtt.backup[i].uri.empty() ? "required" : "invalid");
    }
  }

  // the link to the server: a host and a user to sign in as when it is on
  if (s.server.enabled) {
    if (s.server.host.empty()) bad(problems, "server.host", "required");
    else if (!net::valid_host(s.server.host)) bad(problems, "server.host", "invalid");
    if (s.server.user.empty()) bad(problems, "server.user", "required");
    if (s.server.password.empty()) bad(problems, "server.password", "required");
  }
  if (!s.server.cert_sha256.empty() && !server_pin::is_valid(s.server.cert_sha256)) bad(problems, "server.cert_sha256", "invalid");
  if (!s.server.cert_sha256.empty() && !s.server.tls) bad(problems, "server.cert_sha256", "needs_tls");
  if (!s.server.cert_pem.empty() && (s.server.cert_pem.find("-----BEGIN CERTIFICATE-----") == std::string::npos || s.server.cert_pem.find("-----END CERTIFICATE-----") == std::string::npos)) bad(problems, "server.cert_pem", "invalid");
  if (!s.server.cert_pem.empty() && !s.server.tls) bad(problems, "server.cert_pem", "needs_tls");

  // the screen: equal night hours make an empty night, which only makes sense when the night is as bright as the day
  if (s.display.night_from == s.display.night_to && s.display.night_brightness != s.display.brightness) bad(problems, "display.night_to", "conflict");

  // the voice assistant: where its speech service is, and the name it answers to
  if (const char* member = hmi::check(s.voice.end_of_speech); member[0] != 0) bad(problems, std::string("voice.") + member, "range");
  if (s.voice.enabled) {
    if (s.voice.url.empty()) bad(problems, "voice.url", "required");
    else if (!service_url_is_valid(s.voice.url)) bad(problems, "voice.url", "invalid");
    std::size_t wake_characters = 0;
    if (s.voice.wake_name.empty()) bad(problems, "voice.wake_name", "required");
    else if (!net::valid_utf8(s.voice.wake_name, &wake_characters) || wake_characters > 24) bad(problems, "voice.wake_name", "invalid");
  }
  store_check::check_setup(s.firmware_store, [&](const std::string& path, const char* code) { detail::bad(problems, path, code); });
  return problems;
}

// ---- writing -------------------------------------------------------------------------------------------------------------------

// `secrets`: true writes the passwords (for flash storage); false replaces them with "password_set" flags (for the panel).
inline std::string to_json(const Settings& s, bool secrets, bool order_key = true) {
  json::Writer w;
  w.begin_object();
  w.field("v", kVersion);
  w.key("node").begin_object().field("id", s.node_id).field("name", s.node_name).field("hostname", s.hostname).end_object();
  w.field("uplink", to_text(s.uplink));
  w.key("ip").begin_object().field("dhcp", s.ip.dhcp).field("address", s.ip.address).field("netmask", s.ip.netmask).field("gateway", s.ip.gateway)
      .field("dns1", s.ip.dns1).field("dns2", s.ip.dns2).end_object();
  w.key("ap").begin_object().field("enabled", s.ap.enabled).field("ssid", s.ap.ssid).field("security", to_text(s.ap.security));
  if (secrets) w.field("password", s.ap.password); else w.field("password_set", !s.ap.password.empty());
  if (secrets) w.field("setup_password", s.ap.setup_password); else w.field("setup_password_set", !s.ap.setup_password.empty());
  w.field("channel", s.ap.channel).field("hidden", s.ap.hidden).field("max_clients", s.ap.max_clients).field("tx_power_dbm", s.ap.tx_power_dbm)
      .field("bandwidth_mhz", s.ap.bandwidth_mhz).field("country", s.ap.country).end_object();
  w.key("sta").begin_object().field("enabled", s.sta.enabled).field("ssid", s.sta.ssid);
  if (secrets) w.field("password", s.sta.password); else w.field("password_set", !s.sta.password.empty());
  w.key("backup").begin_array();
  for (const Network& network : s.sta.backup) {
    w.begin_object().field("ssid", network.ssid).field("enabled", network.enabled);
    if (secrets) w.field("password", network.password); else w.field("password_set", !network.password.empty());
    w.end_object();
  }
  w.end_array();
  w.end_object();
  w.key("mqtt").begin_object().field("enabled", s.mqtt.enabled).field("uri", s.mqtt.uri).field("username", s.mqtt.username);
  if (secrets) w.field("password", s.mqtt.password); else w.field("password_set", !s.mqtt.password.empty());
  w.field("heartbeat_s", s.mqtt.heartbeat_s).field("tls", s.mqtt.tls).field("ca_pem", s.mqtt.ca_pem);
  w.key("backup").begin_array();
  for (const Broker& broker : s.mqtt.backup) {
    w.begin_object().field("uri", broker.uri).field("username", broker.username).field("enabled", broker.enabled);
    if (secrets) w.field("password", broker.password); else w.field("password_set", !broker.password.empty());
    w.end_object();
  }
  w.end_array();
  w.end_object();
  w.key("server").begin_object().field("enabled", s.server.enabled).field("host", s.server.host).field("port", s.server.port).field("tls", s.server.tls)
      .field("cert_sha256", s.server.cert_sha256).field("cert_pem", s.server.cert_pem).field("user", s.server.user);
  if (secrets) w.field("password", s.server.password); else w.field("password_set", !s.server.password.empty());
  w.field("poll_s", s.server.poll_s).field("live_events", s.server.live_events);
  w.key("public").begin_object().field("enabled", s.server.outside.enabled).field("host", s.server.outside.host).field("port", s.server.outside.port).field("cert_sha256", s.server.outside.cert_sha256);
  if (secrets) w.field("password", s.server.outside.password); else w.field("password_set", !s.server.outside.password.empty());
  w.end_object().end_object();
  w.key("display").begin_object().field("brightness", s.display.brightness).field("sleep_s", s.display.sleep_s).field("night_brightness", s.display.night_brightness)
      .field("night_from", s.display.night_from).field("night_to", s.display.night_to).end_object();
  w.key("audio").begin_object().field("volume", s.audio.volume).field("alarm_sound", s.audio.alarm_sound).field("min_severity", s.audio.min_severity == AlarmFloor::kCritical ? "critical" : s.audio.min_severity == AlarmFloor::kHigh ? "high" : "warning")
      .field("critical_min_volume", s.audio.critical_min_volume).field("mic_silent_level", s.audio.mic_silent_level).field("mic_loud_level", s.audio.mic_loud_level).field("siren_repeat_s", s.audio.siren_repeat_s).field("siren_max_repeats", s.audio.siren_max_repeats).field("clip_max_bytes", s.audio.clip_max_bytes);
  w.key("tone_by_source").begin_object();
  for (int kind = 0; kind < hmi::kSourceKinds; ++kind) w.field(hmi::source_name(kind), hmi::tone_name(s.audio.tone_by_source[static_cast<std::size_t>(kind)]));
  w.end_object().end_object();
  w.key("controls").begin_object().field("ack", hmi::ack_mode_text(s.controls.ack)).field("preflight", s.controls.preflight).field("countdown_beeps", s.controls.countdown_beeps).field("screen_network_password", s.controls.screen_network_password).field("pin_unlock_min", s.controls.pin_unlock_min).field("pin_attempts", s.controls.pin_attempts).field("pin_lock_s", s.controls.pin_lock_s).field("pin_lock_max_s", s.controls.pin_lock_max_s).end_object();
  w.key("camera").begin_object().field("enabled", s.camera.enabled).field("id", s.camera.id).field("refresh_s", s.camera.refresh_s).end_object();
  w.key("card").begin_object().field("enabled", s.card.enabled).field("passwords", s.card.passwords).end_object();
  w.key("power").begin_object().field("enabled", s.power.enabled).field("low_percent", s.power.low_percent).field("lost_confirm_s", s.power.lost_confirm_s).field("capacity_mah", s.power.capacity_mah).field("calibration", s.power.calibration).field("curve", s.power.curve).end_object();
  w.key("storage").begin_object().field("enabled", s.storage.enabled).field("max_kb", s.storage.max_kb).field("keep", s.storage.keep).end_object();
  w.key("voice").begin_object().field("enabled", s.voice.enabled).field("url", s.voice.url).field("wake_name", s.voice.wake_name).field("listen_s", s.voice.listen_s).field("wake_word", s.voice.wake_word).field("wake_local", s.voice.wake_local).field("binary_turn", s.voice.binary_turn)
      .field("end_of_speech", s.voice.end_of_speech.enabled).field("silence_ms", s.voice.end_of_speech.silence_ms).field("min_speech_ms", s.voice.end_of_speech.min_speech_ms).field("level_percent", s.voice.end_of_speech.level_percent)
      .field("min_level", s.voice.end_of_speech.min_level).field("lead_ms", s.voice.end_of_speech.lead_ms).field("calibrate_ms", s.voice.end_of_speech.calibrate_ms);
  if (secrets) w.field("token", s.voice.token); else w.field("token_set", !s.voice.token.empty());
  w.end_object();
  w.key("web").begin_object().field("enabled", s.web_enabled).field("edit", s.web_edit).field("mode", to_text(s.web)).field("admin_sources", s.admin_sources).end_object();
  w.key("ble").begin_object().field("mode", to_text(s.ble)).field("passkey_mode", to_text(s.ble_passkey));
  if (secrets) w.field("passkey_pin", s.ble_passkey_pin); else w.field("passkey_pin_set", !s.ble_passkey_pin.empty());
  w.end_object();
  w.key("improv").begin_object().field("mode", to_text(s.improv)).end_object();
  w.key("retry").begin_object().field("wifi_first_ms", s.retry_wifi_first_ms).field("wifi_max_ms", s.retry_wifi_max_ms).field("mqtt_first_ms", s.retry_mqtt_first_ms).field("mqtt_max_ms", s.retry_mqtt_max_ms).field("scatter_percent", s.retry_scatter_percent).end_object();
  w.key("ui").begin_object().field("language", s.language).end_object();
  w.key("time").begin_object().field("ntp_enabled", s.time.ntp_enabled).field("rtc_enabled", s.time.rtc_enabled).field("ntp", s.time.ntp).field("zone", s.time.zone).end_object();
  w.key("system").begin_object().field("auto_restart_hours", s.auto_restart_hours).field("login_limit_per_minute", s.login_limit_per_minute).field("gateway_rescue", s.gateway_rescue).field("gateway_rescue_after_s", s.gateway_rescue_after_s).field("watchdog_guard", s.watchdog_guard).field("watchdog_s", s.watchdog_s).field("update_check", s.update_check).end_object();
  w.key("security").begin_object().field("seal_secrets", s.seal_secrets).field("ota_invalidate_rejected", s.ota_invalidate_rejected).field("control_require_sig", s.control_require_sig).field("ota_require_sig", s.ota_require_sig).field("sensitive_lock", s.sensitive_lock);
  // The key that signs the orders is left out of a copy of the settings unless it was asked for with it: a document without the field leaves a node's own as it is.
  if (!secrets) w.field("command_key_set", !s.command_key.empty());
  else if (order_key) w.field("command_key", s.command_key);
  w.end_object();
  store_check::write_setup(w, s.firmware_store, secrets);
  w.end_object();
  return w.str();
}

// Reads a stored or received document on top of `base` and checks the result. Nothing is applied unless `problems` stays empty.
inline bool load(std::string_view text, const Settings& base, Settings& out, Problems& problems) {
  json::Value document;
  if (!json::parse(text, document)) { problems.push_back({"", "not_json"}); return false; }
  out = base;
  read_settings(document, out, problems);
  if (problems.empty()) problems = validate(out);
  return problems.empty();
}

}  // namespace armor::config
