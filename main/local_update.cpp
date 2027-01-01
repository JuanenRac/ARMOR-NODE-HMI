// ARMOR-NODE-HMI - the update from ARMOR-SERVER and from the microSD card (see local_update.hpp). NOT VERIFIED ON A BOARD.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include "local_update.hpp"

#include <dirent.h>
#include <sys/stat.h>

#include <algorithm>
#include <cstdio>
#include <mutex>

#include "esp_app_desc.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "core/board_s3.hpp"
#include "core/local_update.hpp"
#include "github_update.hpp"
#include "sd_card.hpp"
#include "server_link.hpp"

namespace armor::local_update {
namespace {

std::mutex g_lock;
Status g_status;   // under g_lock

void say(const std::string& state, const std::string& version = std::string(), const std::string& error = std::string()) {
  std::lock_guard<std::mutex> guard(g_lock);
  g_status = {state, version, error};
}

// The same reader, ending the transfer at its first piece when that already says it is another program's image: nothing of the other slot is written then.
github_update::Reader refusing_foreign(github_update::Reader read, bool& foreign) {
  return [read = std::move(read), &foreign, first = true](std::uint8_t* out, std::size_t size) mutable {
    const int n = read(out, size);
    if (first && n > 0) {
      first = false;
      if (localupdate::another_program(out, static_cast<std::size_t>(n), esp_app_get_description()->project_name)) {
        foreign = true;
        return -1;
      }
    }
    return n;
  };
}

// The offer of the server now; "" or why not.
std::string ask(localupdate::Offer& offer) {
  const std::string running = esp_app_get_description()->version;
  const std::string path = localupdate::check_path(board::kId, running);
  if (path.empty()) return "bad_answer";
  std::string body;
  const std::string reason = server_link::download(path, [&body](std::size_t length, const server_link::Reader& read) {
    if (length > localupdate::kMaxOffer) return std::string("bad_answer");
    std::uint8_t piece[256];
    while (body.size() < length) {
      const int n = read(piece, sizeof piece);
      if (n <= 0) return std::string("server_no_answer");
      body.append(reinterpret_cast<const char*>(piece), static_cast<std::size_t>(n));
    }
    return std::string();
  });
  return reason.empty() ? localupdate::read_offer(body, running, offer) : reason;
}

void look_task(void*) {
  {
    localupdate::Offer offer;
    const std::string reason = ask(offer);
    if (!reason.empty()) say("failed", "", reason);
    else say(offer.version.empty() ? "none" : "found", offer.version);
  }
  vTaskDelete(nullptr);
}

github_update::InstallResult fetch_and_install() {
  github_update::InstallResult result;
  localupdate::Offer offer;
  std::string reason = ask(offer);
  if (reason.empty() && offer.version.empty()) reason = "up_to_date";
  if (reason.empty()) {
    reason = server_link::download(localupdate::image_path(board::kId, offer.version), [&result, &offer](std::size_t length, const server_link::Reader& read) {
      if (length != offer.size) return std::string("bad_size");
      bool foreign = false;
      result = github_update::install_stream(board::kId, offer.signature, length, refusing_foreign(read, foreign), offer.version);
      if (foreign) result.error = "wrong_firmware";
      return result.error;
    });
  }
  if (!result.ok && result.error.empty()) result.error = reason;
  say(result.ok ? "idle" : "failed", offer.version, result.error);
  return result;
}

std::string read_text(const std::string& path) {
  std::FILE* file = std::fopen(path.c_str(), "rb");
  if (file == nullptr) return "";
  char text[200];
  const std::size_t got = std::fread(text, 1, sizeof text - 1, file);
  std::fclose(file);
  std::string out(text, got);
  while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ')) out.pop_back();
  return out;
}

github_update::InstallResult install_file(const std::string& path) {
  github_update::InstallResult result;
  const std::unique_lock<std::mutex> files = sdcard::lock();
  const std::string full = std::string(sdcard::kRoot) + path;
  struct stat info {};
  if (!sdcard::ready() || stat(full.c_str(), &info) != 0 || info.st_size <= 0) { result.error = "no_card"; return result; }
  const std::string signature = read_text(full.substr(0, full.size() - 4) + ".bin.sig2");
  std::FILE* file = std::fopen(full.c_str(), "rb");
  if (file == nullptr) { result.error = "no_card"; return result; }
  bool foreign = false;
  result = github_update::install_stream(board::kId, signature, static_cast<std::size_t>(info.st_size),
                                         refusing_foreign([file](std::uint8_t* out, std::size_t size) {
                                           const std::size_t got = std::fread(out, 1, size, file);
                                           return std::ferror(file) != 0 ? -1 : static_cast<int>(got);
                                         }, foreign), "");
  std::fclose(file);
  if (foreign) result.error = "wrong_firmware";
  return result;
}

void add_folder(const std::string& folder, std::vector<std::string>& out) {
  DIR* directory = opendir((std::string(sdcard::kRoot) + folder).c_str());
  if (directory == nullptr) return;
  while (const dirent* entry = readdir(directory)) {
    if (out.size() >= 12 || !localupdate::card_image_name(entry->d_name)) continue;
    const std::string path = folder + "/" + entry->d_name;
    struct stat info {};
    if (stat((std::string(sdcard::kRoot) + path + ".sig2").c_str(), &info) == 0) out.push_back(path);
  }
  closedir(directory);
}

}  // namespace

Status status() {
  std::lock_guard<std::mutex> guard(g_lock);
  return g_status;
}

bool look_server() {
  {
    std::lock_guard<std::mutex> guard(g_lock);
    if (g_status.state == "looking" || g_status.state == "installing") return false;
    g_status = {"looking", "", ""};
  }
  if (xTaskCreate(look_task, "server-fw", 10240, nullptr, 3, nullptr) != pdPASS) say("failed", "", "no_task");
  return true;
}

bool install_server() {
  if (!github_update::start_install(fetch_and_install)) return false;
  say("installing", status().version);
  return true;
}

std::vector<std::string> card_images() {
  std::vector<std::string> out;
  sdcard::ask();
  const std::unique_lock<std::mutex> files = sdcard::lock();
  if (!sdcard::ready()) return out;
  add_folder(localupdate::kFolder, out);
  add_folder("", out);
  std::sort(out.begin(), out.end());
  return out;
}

bool install_card(const std::string& path) {
  return github_update::start_install([path] { return install_file(path); });
}

}  // namespace armor::local_update
