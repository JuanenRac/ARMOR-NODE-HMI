// ARMOR-NODE-HMI screen simulator - the parts of the firmware that main/ui.cpp talks to, in memory. Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
//
// main/ui.cpp is compiled unchanged. It asks the link to the server for a summary, the node control for the state of the panel, the battery gauge and the voice assistant for
// their views, and the display for a lock; here each of them answers what the scene being drawn says (scene.hpp). Nothing here opens a socket or a file.
#include "scene.hpp"

#include <ctime>

#include "audio.hpp"
#include "display.hpp"
#include "github_update.hpp"
#include "local_update.hpp"
#include "node_control.hpp"
#include "power_watch.hpp"
#include "screen_net.hpp"
#include "sd_card.hpp"
#include "server_link.hpp"
#include "voice.hpp"

namespace sim {
Scene g_scene;
std::int64_t g_now_us = 0;
}  // namespace sim

extern "C" std::int64_t esp_timer_get_time(void) { return sim::g_now_us; }

// ui.cpp shows the time of day: the simulator's clock is fixed (--wrap=time), so the pictures are the same on every run.
extern "C" std::time_t __wrap_time(std::time_t* out) {
  constexpr std::time_t kFixed = 1'790'000'000 + 9 * 3600 + 41 * 60;   // 09:41 on some day
  if (out != nullptr) *out = kFixed;
  return kFixed;
}

namespace armor {
namespace audio {
bool ready() { return false; }
void beep(Tone) {}
int microphone_level() { return 42; }
void stop_microphone_test() {}
}  // namespace audio

namespace display {
bool lock(int) { return true; }
void unlock() {}
bool asleep() { return false; }
void wake() {}
lv_display_t* handle() { return lv_display_get_default(); }
}  // namespace display

namespace node_control {
Status status() { return sim::g_scene.control; }
}  // namespace node_control

namespace power_watch {
View view() { return sim::g_scene.power; }
}  // namespace power_watch

namespace voice_task {
void press() {}
View view() { return sim::g_scene.voice; }
}  // namespace voice_task

namespace server_link {
bool on_public_address() { return false; }
bool retry_now() { return true; }
hmi::refresh::Phase retry_phase() { return sim::g_scene.refresh; }
Snapshot snapshot() {
  Snapshot snap;
  snap.link = sim::g_scene.link;
  snap.have_summary = sim::g_scene.have_summary;
  snap.current = sim::g_scene.current;
  snap.summary = sim::g_scene.summary;
  return snap;
}
bool view_changed(std::uint32_t& seen, hmi::ViewModel& out) { return sim::g_scene.board.changed_since(seen, out); }
void request_mode(hmi::Mode, const std::string&) {}
void request_acknowledge_all(const std::string&) {}
void request_preflight() {}
PreflightState preflight_state() { return {}; }
void camera_open(const std::string&, int) {}
void camera_close() {}
bool camera_take(std::uint32_t&, std::string&, std::uint32_t&, std::uint32_t&, std::string&) { return false; }
}  // namespace server_link
namespace screen_net {
// The network page: the sign-in is always right, the search finds three made-up networks, a save asks for no restart.
Current current() {
  Current out;
  out.form.cable_available = true;
  out.form.dhcp = false;
  out.form.ssid = out.stored.ssid = "HomeRouter";
  out.stored.password_set = true;
  out.form.address = out.ip = "192.168.1.50";
  out.form.netmask = "255.255.255.0";
  out.form.gateway = out.gateway = "192.168.1.1";
  out.form.dns1 = "192.168.1.1";
  return out;
}
Result result() { return sim::g_scene.network; }
namespace {
bool answer(Job job) {
  Result& r = sim::g_scene.network;
  r.serial += 1;
  r.job = job;
  r.ok = true;
  return true;
}
}  // namespace
bool sign_in(const std::string&, const std::string&) { return answer(Job::kSignIn); }
bool search() {
  sim::g_scene.network.networks = {{"HomeRouter", -48}, {"Workshop", -63}, {"Guests", -79}};
  return answer(Job::kSearch);
}
bool save(const std::string&) { return answer(Job::kSave); }
// The Web page: both servers run, changes from the web are off, a made-up certificate.
Web web() {
  Web out;
  out.state = webaccess::State::kOk;
  out.http = out.https = true;
  out.address = "192.168.1.50";
  out.fingerprint = "3f9a0c71d2b8e4563f9a0c71d2b8e4563f9a0c71d2b8e4563f9a0c71d2b8e456";
  return out;
}
bool set_web(bool, bool) { return answer(Job::kWeb); }
bool create_account(const std::string&, const std::string&) { return answer(Job::kAccount); }
// The Settings menu: a PIN is made, and whatever is typed opens it.
Prefs prefs() {
  Prefs out;
  out.server_enabled = true;
  out.server_host = "192.168.1.10";
  out.camera_id = "cam-door";
  out.card_enabled = true;
  return out;
}
PinState pin_state() {
  PinState out;
  out.set = true;
  out.unlocked = sim::g_scene.pin_unlocked;
  return out;
}
bool pin_enter(const std::string&) {
  sim::g_scene.pin_unlocked = true;
  return answer(Job::kPinEnter);
}
bool pin_set(const std::string&) { return answer(Job::kPinSet); }
void pin_close() { sim::g_scene.pin_unlocked = false; }
bool card_export(const std::string&) { return answer(Job::kCardExport); }
bool card_import(const std::string&) { return answer(Job::kCardImport); }
}  // namespace screen_net
namespace sdcard {
Status status() {
  Status out;
  out.state = State::kReady;
  out.total = 32000ULL << 20;
  out.free = 31000ULL << 20;
  return out;
}
void ask() {}
}  // namespace sdcard
namespace local_update {
Status status() {
  Status out;
  out.state = "found";
  out.version = "9.9.9";
  return out;
}
bool look_server() { return false; }
bool install_server() { return false; }
std::vector<std::string> card_images() { return {"/armor-update/armor-node-hmi-9.9.9.bin"}; }
bool install_card(const std::string&) { return false; }
}  // namespace local_update
namespace github_update {
Progress progress() { return sim::g_scene.install; }
CheckProgress check_progress() { return sim::g_scene.check; }
bool start_check(const char*) { return false; }
bool start_latest(const char*) { return false; }
}  // namespace github_update
}  // namespace armor
