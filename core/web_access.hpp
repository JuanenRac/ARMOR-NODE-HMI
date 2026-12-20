// ARMOR-NODE-HMI - the web access of the panel: which servers run with the internal memory there is, why one does not, and what a browser may do while changes from the web are off.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
//
// Two switches, both kept in the settings: `web.enabled` (the web access itself) and `web.edit` (changing things from a browser; off by default and set only on the screen). The first
// account of the panel is made on the screen too, never from a browser. Everything decided here is host-tested; main/web_server.cpp only applies it.
#pragma once
#include <cstddef>
#include <string_view>

#include "hmi_config.hpp"
#include "web_policy.hpp"

namespace armor::webaccess {

// The internal memory that must be free before a server is started: plain HTTP is cheap, a TLS server and its handshakes are not. Starting values, to be compared with a real board.
constexpr std::size_t kHttpFloorBytes = 32u * 1024u;
constexpr std::size_t kHttpsFloorBytes = 64u * 1024u;
// How long after a start that failed (or was not tried for lack of memory) the next one is.
constexpr unsigned kRetryMs = 30u * 1000u;

enum class State { kOff, kOk, kLowMemory, kHttpsMemory, kCertificate, kStartFailed };

// What the screen says: a key of core/screen_text.hpp, or "" when all that was asked for runs.
inline const char* state_word(State state) {
  switch (state) {
    case State::kOff: return "web_off";
    case State::kOk: return "";
    case State::kLowMemory: return "web_low_memory";
    case State::kHttpsMemory: return "web_https_memory";
    case State::kCertificate: return "web_certificate";
    case State::kStartFailed: return "web_start_failed";
  }
  return "";
}

// Whether there is memory to start plain HTTP, and HTTPS (which is asked for after HTTP, so the free memory it is judged with is what HTTP left).
inline bool may_start_http(std::size_t internal_free) { return internal_free >= kHttpFloorBytes; }
inline bool may_start_https(std::size_t internal_free) { return internal_free >= kHttpsFloorBytes; }

// What to say once the starts were tried. Plain HTTP does not depend on HTTPS: it runs in every mode that was asked for, and sends the browser to HTTPS only while HTTPS runs.
inline State judge(bool enabled, config::WebMode mode, bool http, bool https, bool certificate, bool memory_for_http, bool memory_for_https) {
  if (!enabled) return State::kOff;
  const bool wants_https = webpolicy::serves_https(mode);
  if (!http) return memory_for_http ? State::kStartFailed : State::kLowMemory;
  if (!wants_https || https) return State::kOk;
  if (!certificate) return State::kCertificate;
  return memory_for_https ? State::kStartFailed : State::kHttpsMemory;
}

// Whether a request changes something, or hands out the secrets of the node, and so needs `web.edit`. `route` is what follows /api/v1/. Signing in and out and looking for a newer release
// change nothing; "setup" is refused on its own (the first account is made on the screen).
inline bool needs_edit(bool is_get, std::string_view route) {
  if (is_get) return route == "config/export" || route == "coredump" || route == "events-log";
  return route != "login" && route != "logout" && route != "ota/check" && route != "setup";
}

}  // namespace armor::webaccess
