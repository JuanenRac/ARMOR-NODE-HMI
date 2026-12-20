// ARMOR-NODE-HMI - host tests of the public address of the server: when it is used and where the password goes.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include <string>

#include "../core/server_route.hpp"
#include "check.hpp"

using namespace armor;

int main() {
  config::ServerLink server;
  server.host = "10.0.0.2";
  server.password = "house-password";
  CHECK(std::string(route::public_refusal(server)) == "off");
  server.outside.enabled = true;
  CHECK(std::string(route::public_refusal(server)) == "no_host");
  server.outside.host = "server.example.org";
  CHECK(std::string(route::public_refusal(server)) == "needs_password");   // no fingerprint: the house password is not offered
  server.cert_sha256 = std::string(64, 'a');
  CHECK(route::public_usable(server));
  CHECK(route::outside_of(server).password == "house-password" && route::outside_of(server).tls);
  server.outside.cert_sha256 = std::string(64, 'b');
  CHECK(!route::public_usable(server));
  server.outside.password = "other-password";
  CHECK(route::public_usable(server) && route::outside_of(server).password == "other-password" && route::outside_of(server).cert_sha256 == server.outside.cert_sha256);

  route::Chooser chooser(true);
  CHECK(!chooser.next_is_public(0));
  chooser.ended(0, false);
  chooser.ended(1000, false);
  CHECK(chooser.on_public() && chooser.next_is_public(2000));
  chooser.ended(2000, true);
  CHECK(!chooser.next_is_public(70000));   // a turn for the house again
  chooser.ended(70000, true);
  CHECK(!chooser.on_public());
  route::Chooser off(false);
  off.ended(0, false);
  off.ended(1, false);
  CHECK(!off.on_public());

  config::Settings base = config::default_settings("a1b2c3"), out;
  config::Problems problems;
  CHECK(config::load("{\"server\":{\"public\":{\"enabled\":true,\"host\":\"a.example.org\",\"password\":\"abcdefgh\"}}}", base, out, problems));
  CHECK(out.server.outside.port == 443 && out.server.outside.password == "abcdefgh");
  config::Settings moved;
  CHECK(config::load("{\"server\":{\"public\":{\"host\":\"b.example.org\"}}}", out, moved, problems));
  CHECK(moved.server.outside.password.empty());   // another destination starts without one
  CHECK(config::to_json(out, false).find("abcdefgh") == std::string::npos);
  FINISH("test_server_route");
}
