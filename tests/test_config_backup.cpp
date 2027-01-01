// ARMOR-NODE-HMI - host tests of the copy of the settings: what it holds and what a file cannot do.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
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
  CHECK(!moved.next.server.enabled && config::validate(moved.next).empty());   // what is applied is a valid set of settings
  CHECK(!moved.next.web_edit && moved.next.ota_require_sig && !moved.next.card.passwords);
  CHECK(backup::load(now, "{}", "").error == "invalid");
  CHECK(backup::load(now, "nonsense", "").error == "invalid");

  // ---- the limits of the passphrase and of the key derivation when saving ----
  CHECK(backup::passphrase_usable(std::string(backup::kMinPassphrase, 'p')) && backup::passphrase_usable(std::string(backup::kMaxPassphrase, 'p')));
  CHECK(!backup::passphrase_usable(std::string(backup::kMinPassphrase - 1, 'p')) && !backup::passphrase_usable(std::string(backup::kMaxPassphrase + 1, 'p')));
  CHECK(backup::save(now, std::string(backup::kMaxPassphrase + 1, 'p'), salt, nonce, backup::kLeastIterations).empty());
  CHECK(backup::save(now, "a long passphrase", salt, nonce, backup::kLeastIterations - 1).empty());
  CHECK(backup::save(now, "a long passphrase", salt, nonce, backup::kMostIterations + 1).empty());
  CHECK(!backup::save(now, std::string(backup::kMinPassphrase, 'p'), salt, nonce, backup::kLeastIterations).empty());
  CHECK(backup::load(now, sealed, "short").error == "wrong_passphrase");                                     // a passphrase no file could have been saved with
  CHECK(backup::load(now, sealed, std::string(backup::kMaxPassphrase + 1, 'p')).error == "wrong_passphrase");

  // ---- a file that is not a file of this panel, or that was cut or altered ----
  const auto swap = [](std::string text, const std::string& from, const std::string& to) {
    const std::size_t at = text.find(from);
    CHECK(at != std::string::npos);
    if (at != std::string::npos) text.replace(at, from.size(), to);
    return text;
  };
  const auto set_text = [](std::string text, const std::string& key, const std::string& value) {
    const std::string open = "\"" + key + "\":\"";
    const std::size_t at = text.find(open);
    CHECK(at != std::string::npos);
    if (at == std::string::npos) return text;
    const std::size_t start = at + open.size(), end = text.find('"', start);
    text.replace(start, end - start, value);
    return text;
  };
  CHECK(backup::load(now, sealed, "a long passphrase").error.empty());                                       // the unaltered file opens
  CHECK(backup::load(now, std::string(backup::kMaxFile + 1, ' '), "").error == "invalid");                   // too big to be one
  CHECK(backup::load(now, "[]", "").error == "invalid");                                                     // not an object
  CHECK(backup::load(now, swap(plain, "armor-hmi-settings", "other-settings"), "").error == "invalid");      // another format
  CHECK(backup::load(now, swap(plain, "\"version\":1", "\"version\":2"), "").error == "invalid");            // another version
  CHECK(backup::load(now, "{\"format\":\"armor-hmi-settings\",\"version\":1}", "").error == "invalid");      // neither settings nor data
  CHECK(backup::load(now, swap(sealed, "pbkdf2-sha256", "scrypt"), "a long passphrase").error == "invalid");
  CHECK(backup::load(now, swap(sealed, "chacha20-poly1305", "aes-gcm"), "a long passphrase").error == "invalid");
  CHECK(backup::load(now, swap(sealed, "\"iterations\":10000", "\"iterations\":9999"), "a long passphrase").error == "invalid");   // fewer rounds than the least
  CHECK(backup::load(now, swap(sealed, "\"iterations\":10000", "\"iterations\":0"), "a long passphrase").error == "invalid");
  CHECK(backup::load(now, set_text(sealed, "salt", "abc"), "a long passphrase").error == "invalid");          // odd length
  CHECK(backup::load(now, set_text(sealed, "salt", std::string(30, 'a')), "a long passphrase").error == "invalid");   // not 16 bytes
  CHECK(backup::load(now, set_text(sealed, "salt", std::string(32, 'A')), "a long passphrase").error == "invalid");   // a capital letter
  CHECK(backup::load(now, set_text(sealed, "nonce", std::string(22, 'a')), "a long passphrase").error == "invalid");  // not the size of a nonce
  CHECK(backup::load(now, set_text(sealed, "data", "xyz1"), "a long passphrase").error == "invalid");        // not hex
  CHECK(backup::load(now, set_text(sealed, "data", "abc"), "a long passphrase").error == "invalid");         // odd length
  CHECK(backup::load(now, set_text(sealed, "salt", std::string(32, '0')), "a long passphrase").error == "wrong_passphrase");   // the header is authenticated with the data
  CHECK(backup::load(now, set_text(sealed, "data", ""), "a long passphrase").error == "wrong_passphrase");   // nothing to open

  // ---- a plain file whose settings are refused, and what it can never change ----
  CHECK(backup::load(now, "{\"format\":\"armor-hmi-settings\",\"version\":1,\"settings\":{\"display\":{\"brightness\":2}}}", "").error == "refused");
  config::Settings guarded = now;
  guarded.seal_secrets = guarded.ota_require_sig = guarded.control_require_sig = guarded.sensitive_lock = true;
  const backup::Loaded kept = backup::load(guarded, "{\"format\":\"armor-hmi-settings\",\"version\":1,\"settings\":{\"security\":{\"seal_secrets\":false,\"ota_require_sig\":false,\"control_require_sig\":false,\"sensitive_lock\":false}}}", "");
  CHECK(kept.error.empty() && kept.next.seal_secrets && kept.next.ota_require_sig && kept.next.control_require_sig && kept.next.sensitive_lock);   // a file never switches a protection off
  CHECK(kept.next.command_key == guarded.command_key);
  const backup::Loaded brings = backup::load(now, "{\"format\":\"armor-hmi-settings\",\"version\":1,\"settings\":{\"server\":{\"host\":\"example.org\",\"password\":\"another-secret-word\"}}}", "");
  CHECK(brings.error.empty() && brings.next.server.host == "example.org" && brings.next.server.password == "another-secret-word");   // its own password comes along
  const backup::Loaded user_moved = backup::load(now, "{\"format\":\"armor-hmi-settings\",\"version\":1,\"settings\":{\"server\":{\"user\":\"someone-else\"}}}", "");
  CHECK(user_moved.error.empty() && user_moved.next.server.user == "someone-else" && user_moved.next.server.password.empty());       // another user does not inherit the stored password
  FINISH("test_config_backup");
}
