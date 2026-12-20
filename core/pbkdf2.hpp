// ARMOR-NODE-HMI - PBKDF2-HMAC-SHA256, one block of 32 bytes: the key of a passphrase (the settings copy) and the stored form of the settings PIN. No hardware.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "hmac_sha256.hpp"

namespace armor::hash {

inline Digest pbkdf2_block(std::string_view secret, const std::uint8_t* salt, std::size_t salt_size, std::uint32_t iterations) {
  const auto* key = reinterpret_cast<const std::uint8_t*>(secret.data());
  std::string message(reinterpret_cast<const char*>(salt), salt_size);
  message.append("\0\0\0\1", 4);
  Digest step = hmac_sha256(key, secret.size(), message);
  Digest out = step;
  for (std::uint32_t i = 1; i < iterations; ++i) {
    step = hmac_sha256(key, secret.size(), std::string_view(reinterpret_cast<const char*>(step.data()), step.size()));
    for (std::size_t j = 0; j < out.size(); ++j) out[j] = static_cast<std::uint8_t>(out[j] ^ step[j]);
  }
  return out;
}

}  // namespace armor::hash
