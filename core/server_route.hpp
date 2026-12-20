// ARMOR-NODE-HMI - where the panel reaches the server: the address of the house first, and a public one (off by default) only when the house one does not answer. No hardware:
// main/server_link.cpp applies it.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
//
// The public address is always HTTPS and its certificate is always checked. The password goes to it in one of two cases only: it has a password of its own, typed for that address (the
// certificate is then the one of the fingerprint typed for it, or one the usual authorities vouch for); or it presents the very certificate whose fingerprint is stored for the house
// address, which is the proof that it is the same server. In any other case the public address is not used: a password is never offered to a destination that is not proved.
// Arming, disarming and acknowledging never leave over it.
#pragma once
#include <cstdint>
#include <string>

#include "hmi_config.hpp"

namespace armor::route {

// Why the public address is not used; "" when it can be.
inline const char* public_refusal(const config::ServerLink& server) {
  const config::PublicAddress& out = server.outside;
  if (!out.enabled) return "off";
  if (out.host.empty()) return "no_host";
  if (!out.password.empty()) return "";
  if (server.password.empty() || server.cert_sha256.empty()) return "needs_password";
  if (!out.cert_sha256.empty() && out.cert_sha256 != server.cert_sha256) return "needs_password";
  return "";
}

inline bool public_usable(const config::ServerLink& server) { return *public_refusal(server) == '\0'; }

// The same link pointed at the public address. Only meaningful while public_usable().
inline config::ServerLink outside_of(const config::ServerLink& server) {
  config::ServerLink link = server;
  const bool own = !server.outside.password.empty();
  link.tls = true;
  link.host = server.outside.host;
  link.port = server.outside.port;
  link.cert_sha256 = own ? server.outside.cert_sha256 : server.cert_sha256;
  link.cert_pem.clear();
  if (own) link.password = server.outside.password;
  return link;
}

constexpr int kFailuresToMove = 2;                    // turns with no answer at all before the other address is tried
constexpr std::int64_t kHouseAgainMs = 60 * 1000;     // on the public address: how often the house one is tried again

// Which address the next turn goes to. Only "nothing came back" moves it: a refused sign-in or any other status counts as an answer.
class Chooser {
 public:
  explicit Chooser(bool usable) : usable_(usable) {}

  bool on_public() const { return public_; }

  // Before a turn: true when this one goes to the public address. While there, the house address is given a turn now and then.
  bool next_is_public(std::int64_t now_ms) {
    probing_ = public_ && now_ms - probed_ms_ >= kHouseAgainMs;
    if (probing_) probed_ms_ = now_ms;
    return public_ && !probing_;
  }

  // After the turn: `answered` is false when nothing came back.
  void ended(std::int64_t now_ms, bool answered) {
    if (probing_) {
      probing_ = false;
      if (answered) {
        public_ = false;
        failures_ = 0;
      }
      return;
    }
    if (answered) {
      failures_ = 0;
      return;
    }
    if (!usable_ || ++failures_ < kFailuresToMove) return;
    failures_ = 0;
    public_ = !public_;
    probed_ms_ = now_ms;
  }

 private:
  bool usable_;
  bool public_ = false, probing_ = false;
  int failures_ = 0;
  std::int64_t probed_ms_ = 0;
};

}  // namespace armor::route
