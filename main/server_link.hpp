// ARMOR-NODE-HMI - the panel as a client of ARMOR-SERVER, like the Android app and Studio: it signs in with the login an administrator made for it, asks for the summary every few
// seconds and, when the person at the screen says so, arms, disarms or acknowledges the alarms. The rules (what the answer means, when the data is stale, how long to wait
// after a failure) are in core/server_view.hpp and are tested on a computer; this file is the HTTP.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "core/alarm_clip.hpp"
#include "core/hmi_config.hpp"
#include "core/manual_retry.hpp"
#include "core/preflight_view.hpp"
#include "core/server_view.hpp"
#include "core/view_model.hpp"

namespace armor::server_link {

struct Snapshot {
  hmi::Link link = hmi::Link::kNotConfigured;
  bool have_summary = false;
  bool current = false;              // the link is online and the summary is recent: the only state in which the screen is bright and an order may be given
  hmi::Summary summary;
  bool action_pending = false;       // an order of the person is on its way to the server
  std::string action_error;          // "" or a short code of the last order that failed
  std::uint32_t action_serial = 0;   // one more for every order answered
};

// Starts the task. A panel whose settings have no server (or no user yet) stays "not set up" and asks nothing.
void start(const config::Settings& settings);

Snapshot snapshot();

// A long read of the server (a firmware image and what is known of it): GET `path` with the session, and `take` gets the length and a reader. "" when `take` said "", else why not
// ("not_configured", "server_no_answer", "server_sign_in", "server_off", "server_missing", "http_<n>" or what `take` said). It blocks: call it from a task of its own.
using Reader = std::function<int(std::uint8_t* out, std::size_t size)>;
std::string download(const std::string& path, const std::function<std::string(std::size_t length, const Reader& read)>& take);

// True while the link goes to the public address (server.public), when no order is sent.
bool on_public_address();

// The refresh icon of the header (core/manual_retry.hpp): asks the link for a turn now, without the growing pause between turns, and starts that pause again from its short start. False when the
// link is not running or a try is already under way. `retry_phase` is what the icon shows: under way, answered or not for a few seconds, then rest.
bool retry_now();
hmi::refresh::Phase retry_phase();

// For the screen: true, with the block to draw, when what the screen shows has changed since the generation in `seen` (which is then updated). It builds the block from the link's state without
// copying the summary, so asking twice a second costs nothing when nothing changed (core/view_model.hpp).
bool view_changed(std::uint32_t& seen, hmi::ViewModel& out);

// What the person asked for at the screen. The server decides: its answer (the new mode) shows at the next summary.
// Disarming carries the PIN typed at the screen (the server checks it); arming never does. `confirm_unassigned` is the person's "arm anyway" after the server refused a mode with no zones.
void request_mode(hmi::Mode mode, const std::string& pin = "", bool confirm_unassigned = false);
void request_acknowledge_all(const std::string& pin = std::string());

// The check before arming (core/preflight_view.hpp): the screen asks for it when the person presses Arm (only if the setting controls.preflight is on) and reads the answer at its next turn.
// `asking` is true from the request until the answer comes, and for at most eight seconds (a server that does not answer, or that refuses this account, shows nothing).
struct PreflightState {
  bool asking = false;
  hmi::Preflight result;      // valid == false when nothing came or what came was refused
};
void request_preflight();
PreflightState preflight_state();

// The camera picture on demand (core/still_view.hpp): while the picture is open the link's task asks the server for a JPEG every `refresh_s` seconds and keeps the latest. Closing it frees it.
// camera_take is true, with the picture, when something changed since the generation in `seen` (a picture, or the reason there is none: then `jpeg` is empty and `error` is a short code).
void camera_open(const std::string& camera_id, int refresh_s);
void camera_close();
bool camera_take(std::uint32_t& seen, std::string& jpeg, std::uint32_t& width, std::uint32_t& height, std::string& error);

// Called, from the link's task, with the alarms that are new and nobody has acknowledged (never for the ones that existed when the panel started).
void on_new_alarms(std::function<void(const std::vector<hmi::AlarmLine>&)> callback);

// Called, from the link's task, with every summary that arrives (asked for or by the live channel), after the alarms that are new have been told.
void on_summary(std::function<void(const hmi::Summary&)> callback);

// Downloads the audio the server makes for an alarm (said out loud, or the sound uploaded for its origin) and checks it before handing it back as 16 kHz mono samples: false, with a short code in
// `error`, when the server is not set up, does not answer, refuses (404 while its option is off, or no sound uploaded) or sends audio that is too long or whose SHA-256 is not the one it announced.
// It blocks for as long as the download takes (seconds at most): call it from a task of its own, never from the link's or the screen's.
bool fetch_clip(const clip::Request& request, std::vector<std::int16_t>& out, std::string& error);

// The SHA-256 fingerprint (64 lowercase hex digits) of the certificate the server at host:port presents over HTTPS, read for the person who is setting the panel up; "" and a short
// code in `error` when no certificate arrived. It trusts nothing by itself: the person compares the number and saves it, and only then does the link require it.
std::string probe_fingerprint(const std::string& host, int port, std::string& error);

}  // namespace armor::server_link
