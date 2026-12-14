// ARMOR-NODE-HMI - host tests of the copy of the settings: what it holds and what a file cannot do.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D). GPL-3.0-or-later.
#include <string>

#include "../core/config_backup.hpp"
#include "check.hpp"

using namespace armor;

int main() {
  config::Settings now = config::default_settings("a1b2c3");
  now.server.host = "10.0.0.2";
  now.server.password = "server-secret-word";
  now.sta.ssid = "house";
  now.sta.password = "wifi-secret-word";
  now.command_key = std::string(64, 'a');
  std::uint8_t salt[backup::kSaltBytes] = {1, 2, 3}, nonce[seal::kNonceBytes] = {4, 5};

  const std::string plain = backup::save(now, "", salt, nonce);
  CHECK(plain.find("secret-word") == std::string::npos);
  backup::Loaded same = backup::load(now, plain, "");
  CHECK(same.error.empty() && !same.has_secrets && same.next.server.password == "server-secret-word" && same.next.command_key == std::string(64, 'a'));

  CHECK(backup::save(now, "short", salt, nonce).empty());
  const std::string sealed = backup::save(now, "a long passphrase", salt, nonce, backup::kLeastIterations);
  CHECK(!sealed.empty() && sealed.find("secret-word") == std::string::npos);
  CHECK(backup::load(now, sealed, "").error == "needs_passphrase");
  CHECK(backup::load(now, sealed, "another passphrase").error == "wrong_passphrase");
  config::Settings fresh = config::default_settings("d4e5f6");
  const backup::Loaded opened = backup::load(fresh, sealed, "a long passphrase");
  CHECK(opened.error.empty() && opened.has_secrets && opened.next.sta.password == "wifi-secret-word" && opened.next.server.password == "server-secret-word");
  std::string changed = sealed;
  changed[changed.size() - 3] = changed[changed.size() - 3] == '0' ? '1' : '0';
  CHECK(backup::load(now, changed, "a long passphrase").error == "wrong_passphrase");

  // a file that moves the server does not take the stored password with it, and cannot switch protections off or changes from the web on
  const std::string moving = "{\"format\":\"armor-hmi-settings\",\"version\":1,\"settings\":{\"server\":{\"port\":9999},\"web\":{\"edit\":true},\"security\":{\"ota_require_sig\":false},\"card\":{\"passwords\":true}}}";
  const backup::Loaded moved = backup::load(now, moving, "");
  CHECK(moved.error.empty() && moved.next.server.port == 9999 && moved.next.server.password.empty());
  CHECK(!moved.next.web_edit && moved.next.ota_require_sig && !moved.next.card.passwords);
  CHECK(backup::load(now, "{}", "").error == "invalid");
  CHECK(backup::load(now, "nonsense", "").error == "invalid");
  FINISH("test_config_backup");
}
