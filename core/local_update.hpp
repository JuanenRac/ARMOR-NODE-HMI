// ARMOR-NODE-HMI - a newer firmware of the panel taken from ARMOR-SERVER or from the microSD card: the paths, the answer of the server and the names of the card. No hardware:
// main/local_update.cpp does the work. Nothing of it is trusted: the image is installed only through the checks of every update (signed with the key of the releases for this program and this
// board, and newer than the one that runs).
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#pragma once
#include <cstddef>
#include <string>
#include <string_view>

#include "json.hpp"
#include "semver.hpp"
#include "slot_fit.hpp"

namespace armor::localupdate {

constexpr const char* kPath = "/api/v1/panel/firmware";
constexpr const char* kFolder = "/armor-update";
constexpr std::size_t kMaxOffer = 2048;

inline bool plain_word(std::string_view text, std::size_t longest) {
  if (text.empty() || text.size() > longest) return false;
  for (const char c : text)
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-')) return false;
  return true;
}

// "" when the board or the version cannot go into an address. `type` says which program is asked about (the server holds several).
inline std::string check_path(std::string_view board, std::string_view version) {
  if (!plain_word(board, 31) || !plain_word(version, 31)) return "";
  return std::string(kPath) + "?type=hmi&board=" + std::string(board) + "&current=" + std::string(version);
}
inline std::string image_path(std::string_view board, std::string_view version) {
  if (!plain_word(board, 31) || !plain_word(version, 31)) return "";
  return std::string(kPath) + "/image?type=hmi&board=" + std::string(board) + "&version=" + std::string(version);
}

struct Offer {
  std::string version;      // "" when there is nothing newer
  std::size_t size = 0;
  std::string signature;    // of the manifest of the image, as 128 hexadecimal digits
};

// "" and an offer (empty when the server holds nothing newer), or "bad_answer".
inline std::string read_offer(std::string_view body, std::string_view running, Offer& out) {
  out = Offer{};
  json::Value document;
  if (!json::parse(body, document) || !document.is_object()) return "bad_answer";
  const json::Value* latest = document.get("latest");
  if (latest == nullptr || !latest->is_object()) return "";
  const std::string version = latest->string_or("version", "");
  if (!plain_word(version, 31) || !semver::parse(version).ok) return "bad_answer";
  if (!semver::is_newer(version, running)) return "";
  const std::string signature = latest->string_or("signature", "");
  const std::size_t size = slotfit::credible_size(latest->integer_or("size", 0, 0, 1LL << 40));   // the slot decides at the install; here only a size that cannot be a firmware is refused
  if (signature.size() != 128 || size == 0) return "bad_answer";
  out.version = version;
  out.size = size;
  out.signature = signature;
  return "";
}

// An image of the card: a plain name ending in ".bin" (the signature is the file of the same name with ".sig2").
inline bool card_image_name(std::string_view name) {
  if (name.size() < 5 || name.size() > 80 || name.front() == '.') return false;
  for (const char c : name)
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_')) return false;
  return name.substr(name.size() - 4) == ".bin";
}

}  // namespace armor::localupdate
