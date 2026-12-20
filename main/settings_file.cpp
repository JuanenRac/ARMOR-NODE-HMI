// ARMOR-NODE-HMI - the copy of the settings (see settings_file.hpp). NOT VERIFIED ON A BOARD.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include "settings_file.hpp"

#include <cstdio>
#include <memory>
#include <mutex>
#include <new>

#include "esp_random.h"
#include "core/config_backup.hpp"
#include "node_store.hpp"
#include "sd_card.hpp"

namespace armor::settings_file {

std::string make(const std::string& passphrase, std::string& error) {
  error.clear();
  const std::unique_ptr<config::Settings> held(new (std::nothrow) config::Settings(store::settings()));
  if (!held) { error = "no_memory"; return ""; }
  if (!passphrase.empty()) {
    if (!held->card.passwords) error = "secrets_off";
    else if (!backup::passphrase_usable(passphrase)) error = "short_passphrase";
    if (!error.empty()) return "";
  }
  std::uint8_t salt[backup::kSaltBytes], nonce[seal::kNonceBytes];
  esp_fill_random(salt, sizeof salt);
  esp_fill_random(nonce, sizeof nonce);
  return backup::save(*held, passphrase, salt, nonce);
}

std::string apply(const std::string& text, const std::string& passphrase, const std::function<std::string(const config::Settings&)>& check) {
  const std::unique_ptr<config::Settings> held(new (std::nothrow) config::Settings(store::settings()));
  if (!held) return "no_memory";
  const std::unique_ptr<backup::Loaded> loaded(new (std::nothrow) backup::Loaded(backup::load(*held, text, passphrase)));
  if (!loaded) return "no_memory";
  if (!loaded->error.empty()) return loaded->error;
  if (check) {
    const std::string why = check(loaded->next);
    if (!why.empty()) return why;
  }
  return store::save_settings(loaded->next) ? "" : "storage";
}

std::string to_card(const std::string& passphrase) {
  std::string error;
  const std::string text = make(passphrase, error);
  if (text.empty()) return error;
  sdcard::ask();
  const std::unique_lock<std::mutex> files = sdcard::lock();
  if (!sdcard::ready()) return "no_card";
  std::FILE* file = std::fopen((std::string(sdcard::kRoot) + backup::kCardPath).c_str(), "wb");
  if (file == nullptr) return "write_failed";
  const bool written = std::fwrite(text.data(), 1, text.size(), file) == text.size();
  const bool closed = std::fclose(file) == 0;
  sdcard::refresh_space();
  return written && closed ? "" : "write_failed";
}

std::string from_card(const std::string& passphrase) {
  std::string text;
  {
    sdcard::ask();
    const std::unique_lock<std::mutex> files = sdcard::lock();
    if (!sdcard::ready()) return "no_card";
    std::FILE* file = std::fopen((std::string(sdcard::kRoot) + backup::kCardPath).c_str(), "rb");
    if (file == nullptr) return "no_file";
    char piece[512];
    std::size_t got = 0;
    while (text.size() <= backup::kMaxFile && (got = std::fread(piece, 1, sizeof piece, file)) > 0) text.append(piece, got);
    std::fclose(file);
  }
  return apply(text, passphrase);
}

}  // namespace armor::settings_file
