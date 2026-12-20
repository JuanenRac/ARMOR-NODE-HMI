// ARMOR-NODE-HMI - the network settings typed on the screen: what the form holds, whether it can be saved and the settings document it makes. Tested on a computer; main/ui_network.cpp only draws it.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
//
// The screen is the way back to a panel whose network is wrong: it needs no network to open, the settings it saves are checked here before the store checks them again, and it always offers the
// automatic address (DHCP). What it asks first is the password of an administrator of this panel, checked on the panel itself (controls.screen_settings_password, on), never the PIN of the
// server, which cannot be asked when the network is down.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

#include "json.hpp"
#include "net_text.hpp"

namespace armor::screennet {

// A page left alone closes itself, and what was typed in it goes with it.
constexpr std::uint32_t kIdleCloseMs = 180u * 1000u;

struct Form {
  bool cable_available = false;   // this board has an Ethernet port
  bool cable = false;             // the way in is the cable
  bool dhcp = true;
  std::string ssid;
  std::string password;           // as typed: empty leaves the stored one of the same network
  std::string address, netmask, gateway, dns1, dns2;
};

// What the stored settings say, to know what the form changes.
struct Stored {
  std::string ssid;
  bool password_set = false;
};

// The key of the screen's words (core/screen_text.hpp) that says what is wrong with the form, or "" when it can be saved. The rules are the settings' own, applied to either connection.
inline const char* problem(const Form& f) {
  if (!f.cable) {
    if (!net::valid_ssid(f.ssid)) return "net_err_ssid";
    if (!f.password.empty() && !net::valid_wpa_passphrase(f.password)) return "net_err_key";
  }
  if (f.dhcp) return "";
  std::uint32_t address = 0, mask = 0, gateway = 0, dns = 0;
  if (!net::parse_ipv4(f.address, address) || !net::usable_host_address(address)) return "net_err_address";
  if (!net::parse_ipv4(f.netmask, mask) || !net::valid_netmask(mask)) return "net_err_mask";
  if (net::is_network_or_broadcast(address, mask)) return "net_err_address";
  if (!net::parse_ipv4(f.gateway, gateway) || !net::usable_host_address(gateway) || !net::same_subnet(address, gateway, mask) || gateway == address) return "net_err_gateway";
  if ((!f.dns1.empty() && !net::parse_ipv4(f.dns1, dns)) || (!f.dns2.empty() && !net::parse_ipv4(f.dns2, dns))) return "net_err_dns";
  return "";
}

// The (partial) settings document of the form, for the same path the web page saves through. A password is sent only when it was typed; a network of another name typed without one is an open
// network, so the stored password of the old one is cleared and not offered to it.
inline std::string document(const Form& f, const Stored& stored) {
  json::Writer w;
  w.begin_object();
  if (f.cable_available) w.field("uplink", f.cable ? "ethernet" : "wifi");
  if (!f.cable) {
    w.key("sta").begin_object().field("enabled", true).field("ssid", f.ssid);
    if (!f.password.empty()) w.field("password", f.password);
    else if (f.ssid != stored.ssid && stored.password_set) w.field("password_clear", true);
    w.end_object();
  }
  w.key("ip").begin_object().field("dhcp", f.dhcp);
  if (!f.dhcp) {
    w.field("address", f.address).field("netmask", f.netmask).field("gateway", f.gateway);
    w.field("dns1", f.dns1).field("dns2", f.dns2);   // an empty one removes the stored server
  }
  w.end_object().end_object();
  return w.str();
}

}  // namespace armor::screennet
