// ARMOR-NODE-HMI - the copy of the settings (core/config_backup.hpp) made and taken by the screen and the web access. NOT VERIFIED ON A BOARD.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#pragma once
#include <functional>
#include <string>

#include "core/hmi_config.hpp"

namespace armor::settings_file {

// The text of the file with the settings of now; "" with `error` when it cannot be made ("secrets_off": a passphrase with card.passwords off, "short_passphrase").
std::string make(const std::string& passphrase, std::string& error);

// Applies a file: "" when the settings were stored (they act after a restart), else why not.
// `check`, when given, sees what would be stored and says why not ("" to go on).
std::string apply(const std::string& text, const std::string& passphrase, const std::function<std::string(const config::Settings&)>& check = {});

// The same with the card: armor-settings.json at its top folder. "" or why not ("no_card", "write_failed").
std::string to_card(const std::string& passphrase);
std::string from_card(const std::string& passphrase);

}  // namespace armor::settings_file
