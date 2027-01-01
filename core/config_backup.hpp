// ARMOR-NODE-HMI - the settings of the panel saved as a file (for the microSD card or a download) and read back. Without a passphrase the file holds no password. With one it holds the whole
// document encrypted: PBKDF2-HMAC-SHA256 with a random salt, ChaCha20-Poly1305 with a random nonce, the header authenticated with it. The passphrase is never kept or written. The key of the
// orders, the settings PIN, the accounts and the certificate are never in the file. No hardware: tested on a computer.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "hmi_config.hpp"
#include "pbkdf2.hpp"
#include "secret_seal.hpp"

namespace armor::backup {

constexpr const char* kFormat = "armor-hmi-settings";
constexpr const char* kCardPath = "/armor-settings.json";
constexpr std::size_t kMinPassphrase = 10, kMaxPassphrase = 128;
constexpr std::uint32_t kDefaultIterations = 100000, kLeastIterations = 10000, kMostIterations = 500000;
constexpr std::size_t kSaltBytes = 16;
constexpr std::size_t kMaxFile = 32 * 1024;

inline bool passphrase_usable(std::string_view passphrase) { return passphrase.size() >= kMinPassphrase && passphrase.size() <= kMaxPassphrase; }

namespace detail {
inline std::string header(std::uint32_t iterations, const std::string& salt_hex) { return std::string(kFormat) + ":1:" + std::to_string(iterations) + ":" + salt_hex; }
inline seal::Key key_of(std::string_view passphrase, const std::string& salt, std::uint32_t iterations) {
  const hash::Digest digest = hash::pbkdf2_block(passphrase, reinterpret_cast<const std::uint8_t*>(salt.data()), salt.size(), iterations);
  seal::Key key{};
  for (std::size_t i = 0; i < key.size(); ++i) key[i] = digest[i];
  return key;
}
}  // namespace detail

// The text of the file. "" when the passphrase is too short or too long. `salt` and `nonce` must be new random bytes each time.
inline std::string save(const config::Settings& settings, std::string_view passphrase, const std::uint8_t (&salt)[kSaltBytes], const std::uint8_t (&nonce)[seal::kNonceBytes],
                        std::uint32_t iterations = kDefaultIterations) {
  const std::string head = std::string("{\"format\":\"") + kFormat + "\",\"version\":1,";
  if (passphrase.empty()) return head + "\"settings\":" + config::to_json(settings, false) + "}";
  if (!passphrase_usable(passphrase) || iterations < kLeastIterations || iterations > kMostIterations) return "";
  const std::string salt_bytes(reinterpret_cast<const char*>(salt), kSaltBytes), salt_hex = hash::to_hex(salt, kSaltBytes);
  const std::string sealed = seal::encrypt(detail::key_of(passphrase, salt_bytes, iterations), nonce, detail::header(iterations, salt_hex), config::to_json(settings, true, false));
  return head + "\"kdf\":\"pbkdf2-sha256\",\"cipher\":\"chacha20-poly1305\",\"iterations\":" + std::to_string(iterations) + ",\"salt\":\"" + salt_hex + "\",\"nonce\":\"" +
         hash::to_hex(nonce, seal::kNonceBytes) + "\",\"data\":\"" + hash::to_hex(reinterpret_cast<const std::uint8_t*>(sealed.data()), sealed.size()) + "\"}";
}

struct Loaded {
  std::string error;           // "" when the file can be applied; "invalid", "needs_passphrase", "wrong_passphrase" (also a changed file) or "refused" (a setting is not accepted)
  bool has_secrets = false;
  config::Settings next;       // the settings as they would be; only meaningful without an error
};

// Reads a file against the settings of now. Nothing is applied here. What a file cannot do: turn on changes from the web, switch a protection off, turn on the export of passwords, or send a
// stored password to another server (when the file moves the server and brings no password, the stored one is dropped).
inline Loaded load(const config::Settings& current, std::string_view text, std::string_view passphrase) {
  Loaded out;
  out.next = current;
  const auto fail = [&out, &current](const char* why) {
    out.error = why;
    out.next = current;
    return out;
  };
  json::Value document;
  if (text.size() > kMaxFile || !json::parse(text, document) || !document.is_object() || document.string_or("format", "") != kFormat || document.integer_or("version", 0, 0, 1000) != 1) return fail("invalid");
  std::string settings_text;
  if (document.get("data") != nullptr) {
    out.has_secrets = true;
    if (document.string_or("kdf", "") != "pbkdf2-sha256" || document.string_or("cipher", "") != "chacha20-poly1305") return fail("invalid");
    const auto iterations = static_cast<std::uint32_t>(document.integer_or("iterations", 0, 0, kMostIterations));
    const std::string salt_hex = document.string_or("salt", "");
    std::string salt, nonce, sealed;
    if (iterations < kLeastIterations || !hash::from_hex(salt_hex, salt) || salt.size() != kSaltBytes || !hash::from_hex(document.string_or("nonce", ""), nonce) || nonce.size() != seal::kNonceBytes ||
        !hash::from_hex(document.string_or("data", ""), sealed))
      return fail("invalid");
    if (passphrase.empty()) return fail("needs_passphrase");
    if (!passphrase_usable(passphrase) ||
        !seal::decrypt(detail::key_of(passphrase, salt, iterations), reinterpret_cast<const std::uint8_t*>(nonce.data()), detail::header(iterations, salt_hex), sealed, settings_text))
      return fail("wrong_passphrase");
  } else {
    // the settings object is the last member of the file: its text is taken as it was written
    const std::size_t at = text.find("\"settings\":");
    const std::size_t end = text.rfind('}');
    if (document.get("settings") == nullptr || at == std::string_view::npos || end == std::string_view::npos || end < at + 11) return fail("invalid");
    settings_text = std::string(text.substr(at + 11, end - at - 11));
  }
  config::Problems problems;
  if (!config::load(settings_text, current, out.next, problems)) return fail("refused");
  config::Settings& next = out.next;
  next.web_edit = current.web_edit;
  next.card.passwords = current.card.passwords;
  next.seal_secrets = next.seal_secrets || current.seal_secrets;
  next.ota_require_sig = next.ota_require_sig || current.ota_require_sig;
  next.control_require_sig = next.control_require_sig || current.control_require_sig;
  next.sensitive_lock = next.sensitive_lock || current.sensitive_lock;
  next.command_key = current.command_key;
  const config::ServerLink& was = current.server;
  const bool moved = next.server.host != was.host || next.server.port != was.port || next.server.tls != was.tls || next.server.cert_sha256 != was.cert_sha256 || next.server.cert_pem != was.cert_pem ||
                     next.server.user != was.user;
  if (moved && next.server.password == was.password) {
    next.server.password.clear();
    next.server.enabled = false;   // an enabled link with no password is not a valid setting: the address and the user are kept, the password is typed again and the link turned on
  }
  return out;
}

}  // namespace armor::backup
