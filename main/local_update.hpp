// ARMOR-NODE-HMI - the update from ARMOR-SERVER and from the microSD card (core/local_update.hpp), asked by a person. NOT VERIFIED ON A BOARD.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#pragma once
#include <string>
#include <vector>

namespace armor::local_update {

struct Status {
  std::string state = "idle";   // "idle", "looking", "none", "found", "installing" or "failed"
  std::string version;          // the one found on the server
  std::string error;            // of "failed": a short code
};
Status status();

// Both start a task of their own; false while one is under way. The install is then followed with github_update::progress() and the caller restarts.
bool look_server();
bool install_server();

// The images of the card with their signature (paths from the root of the card), from the update folder and from the card itself. Empty while there is no card.
std::vector<std::string> card_images();
bool install_card(const std::string& path);

}  // namespace armor::local_update
