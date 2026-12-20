// ARMOR-NODE-HMI host tests - the web access: what runs with the memory there is and why not, what a browser may do while changes from the web are off, the two settings and the words.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include <string>

#include "../core/hmi_config.hpp"
#include "../core/screen_text.hpp"
#include "../core/web_access.hpp"
#include "check.hpp"

using namespace armor;
using config::WebMode;
using webaccess::State;

int main() {
  // memory: HTTP is cheap, HTTPS is not
  CHECK(!webaccess::may_start_http(webaccess::kHttpFloorBytes - 1));
  CHECK(webaccess::may_start_http(webaccess::kHttpFloorBytes));
  CHECK(!webaccess::may_start_https(webaccess::kHttpsFloorBytes - 1));
  CHECK(webaccess::may_start_https(webaccess::kHttpsFloorBytes));

  // what is said
  CHECK(webaccess::judge(false, WebMode::kBoth, false, false, true, true, true) == State::kOff);
  CHECK(webaccess::judge(true, WebMode::kBoth, true, true, true, true, true) == State::kOk);
  CHECK(webaccess::judge(true, WebMode::kHttp, true, false, false, true, true) == State::kOk);   // HTTPS was not asked for
  CHECK(webaccess::judge(true, WebMode::kBoth, false, false, true, false, true) == State::kLowMemory);
  CHECK(webaccess::judge(true, WebMode::kBoth, false, false, true, true, true) == State::kStartFailed);
  CHECK(webaccess::judge(true, WebMode::kBoth, true, false, false, true, true) == State::kCertificate);
  CHECK(webaccess::judge(true, WebMode::kHttps, true, false, true, true, false) == State::kHttpsMemory);
  CHECK(webaccess::judge(true, WebMode::kHttps, true, false, true, true, true) == State::kStartFailed);

  // every reason has its words in the eight languages
  for (const State state : {State::kOff, State::kLowMemory, State::kHttpsMemory, State::kCertificate, State::kStartFailed}) {
    for (const auto language : screen::kLanguages) {
      const std::string key = webaccess::state_word(state);
      CHECK(!key.empty() && std::string(screen::text(std::string(language), key)) != key);
    }
  }
  CHECK(std::string(webaccess::state_word(State::kOk)).empty());

  // with changes off: signing in and out and looking for an update work; everything that changes, and what holds secrets, does not
  for (const char* route : {"session", "status", "config", "users", "log", "ota/progress"}) CHECK(!webaccess::needs_edit(true, route));
  for (const char* route : {"config/export", "coredump", "events-log"}) CHECK(webaccess::needs_edit(true, route));
  for (const char* route : {"login", "logout", "ota/check", "setup"}) CHECK(!webaccess::needs_edit(false, route));
  for (const char* route : {"config", "account", "users", "users/owner", "reboot", "factory-reset", "ota", "ota/install", "ota/switch", "ota/copy", "coredump/erase", "time", "server/fingerprint"})
    CHECK(webaccess::needs_edit(false, route));

  // the settings: the access is on and changes are off unless something says otherwise, and both are kept
  const config::Settings base = config::default_settings("a1b2c3");
  CHECK(base.web_enabled && !base.web_edit);
  config::Settings read;
  config::Problems problems;
  CHECK(config::load(R"({"web":{"enabled":false,"edit":true}})", base, read, problems));
  CHECK(!read.web_enabled && read.web_edit);
  config::Settings again;
  CHECK(config::load(config::to_json(read, true), base, again, problems));
  CHECK(!again.web_enabled && again.web_edit);
  CHECK(config::load(R"({})", base, again, problems));
  CHECK(again.web_enabled && !again.web_edit);
  CHECK(!config::load(R"({"web":{"edit":"yes"}})", base, again, problems));

  FINISH("test_web_access");
}
