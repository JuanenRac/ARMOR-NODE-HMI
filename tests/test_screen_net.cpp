// ARMOR-NODE-HMI host tests - the network settings typed on the screen: what can be saved, the document it makes and that the settings take it.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include <string>

#include "../core/hmi_config.hpp"
#include "../core/screen_net.hpp"
#include "../core/screen_text.hpp"
#include "check.hpp"

using namespace armor;

namespace {
screennet::Form wifi_fixed() {
  screennet::Form f;
  f.cable_available = true;
  f.ssid = "HomeRouter";
  f.dhcp = false;
  f.address = "192.168.1.60";
  f.netmask = "255.255.255.0";
  f.gateway = "192.168.1.1";
  return f;
}
std::string problem_of(const screennet::Form& f) { return screennet::problem(f); }
}  // namespace

int main() {
  // what can be saved
  screennet::Form f = wifi_fixed();
  CHECK(problem_of(f).empty());
  f.ssid.clear();
  CHECK(problem_of(f) == "net_err_ssid");
  f.cable = true;
  CHECK(problem_of(f).empty());   // on the cable the name of a network is not asked
  f = wifi_fixed();
  f.password = "short";
  CHECK(problem_of(f) == "net_err_key");
  f.password = "long-enough-key";
  CHECK(problem_of(f).empty());
  // the address, with the same rules on either connection
  for (const bool cable : {false, true}) {
    f = wifi_fixed();
    f.cable = cable;
    f.address = "";
    CHECK(problem_of(f) == "net_err_address");
    f.address = "0.0.0.0";
    CHECK(problem_of(f) == "net_err_address");
    f.address = "192.168.1.255";
    CHECK(problem_of(f) == "net_err_address");
    f = wifi_fixed();
    f.netmask = "255.0.255.0";
    CHECK(problem_of(f) == "net_err_mask");
    f.netmask = "x";
    CHECK(problem_of(f) == "net_err_mask");
    f = wifi_fixed();
    f.gateway = "";
    CHECK(problem_of(f) == "net_err_gateway");
    f.gateway = "0.0.0.0";
    CHECK(problem_of(f) == "net_err_gateway");
    f.gateway = "192.168.2.1";
    CHECK(problem_of(f) == "net_err_gateway");
    f.gateway = f.address;
    CHECK(problem_of(f) == "net_err_gateway");
    f = wifi_fixed();
    f.dns1 = "nonsense";
    CHECK(problem_of(f) == "net_err_dns");
    f.dns1 = "1.1.1.1";
    f.dns2 = "nonsense";
    CHECK(problem_of(f) == "net_err_dns");
    f.dns2 = "9.9.9.9";
    CHECK(problem_of(f).empty());
  }
  // the automatic address asks for nothing else, whatever the fields hold
  f = wifi_fixed();
  f.dhcp = true;
  f.address = "nonsense";
  CHECK(problem_of(f).empty());
  // every answer is a word of the screen
  for (const char* key : {"net_err_ssid", "net_err_key", "net_err_address", "net_err_mask", "net_err_gateway", "net_err_dns"})
    for (const auto language : screen::kLanguages) CHECK(screen::text(language, key) != key);

  // the document, read by the settings
  config::Settings base = config::default_settings("a1b2c3");
  base.uplink = config::Uplink::kWifi;
  base.sta.enabled = true;
  base.sta.ssid = "OldRouter";
  base.sta.password = "old-router-key";
  base.ip.dns1 = "8.8.8.8";
  config::Settings out;
  config::Problems problems;
  screennet::Stored stored;
  stored.ssid = "OldRouter";
  stored.password_set = true;

  // the same network, nothing typed: the saved password stays; a fixed address on Wi-Fi
  f = wifi_fixed();
  f.ssid = "OldRouter";
  CHECK(config::load(screennet::document(f, stored), base, out, problems));
  CHECK(out.sta.ssid == "OldRouter" && out.sta.password == "old-router-key" && out.sta.enabled && out.uplink == config::Uplink::kWifi);
  CHECK(!out.ip.dhcp && out.ip.address == "192.168.1.60" && out.ip.netmask == "255.255.255.0" && out.ip.gateway == "192.168.1.1" && out.ip.dns1.empty() && out.ip.dns2.empty());
  // another network with its password
  f.ssid = "NewRouter";
  f.password = "new-router-key";
  problems.clear();
  CHECK(config::load(screennet::document(f, stored), base, out, problems) && out.sta.ssid == "NewRouter" && out.sta.password == "new-router-key");
  // another network typed without a password is an open one: the old key is not offered to it
  f.password.clear();
  problems.clear();
  CHECK(config::load(screennet::document(f, stored), base, out, problems) && out.sta.ssid == "NewRouter" && out.sta.password.empty());
  stored.password_set = false;
  CHECK(screennet::document(f, stored).find("password") == std::string::npos);
  // back to the automatic address: the fixed one is not written over
  f.dhcp = true;
  problems.clear();
  base.ip.dhcp = false;
  base.ip.address = "192.168.1.60";
  CHECK(config::load(screennet::document(f, stored), base, out, problems) && out.ip.dhcp && out.ip.address == "192.168.1.60");
  // the cable: the Wi-Fi is left alone
  base.ip = config::IpSettings{};
  f = wifi_fixed();
  f.cable = true;
  f.dhcp = true;
  problems.clear();
  CHECK(config::load(screennet::document(f, stored), base, out, problems) && out.uplink == config::Uplink::kEthernet && out.sta.ssid == "OldRouter");
  // a board with no cable port says nothing about the way in
  f.cable = false;
  f.cable_available = false;
  CHECK(screennet::document(f, stored).find("uplink") == std::string::npos);

  // the password asked before the page: on unless it was turned off, kept in the document
  CHECK(config::Settings{}.controls.screen_network_password);
  CHECK(config::to_json(config::Settings{}, true).find("\"screen_network_password\":true") != std::string::npos);
  problems.clear();
  CHECK(config::load("{\"controls\":{\"screen_network_password\":false}}", base, out, problems) && !out.controls.screen_network_password);
  problems.clear();
  CHECK(!config::load("{\"controls\":{\"screen_network_password\":\"no\"}}", base, out, problems) && !problems.empty() && problems.front().path == "controls.screen_network_password");

  CHECK(screennet::kIdleCloseMs == 180000u);
  FINISH("screen_net");
}
