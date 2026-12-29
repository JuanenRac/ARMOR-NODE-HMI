// A.R.M.O.R. nodes - host tests of the second lock of the requests that change what a node runs or hand out its secrets (sensitive_lock.hpp).
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include <cstdio>
#include <string>
#include <vector>

#include "../core/sensitive_lock.hpp"

using namespace armor;

static int g_failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_failures; } } while (0)

static void test_the_lock() {
  std::string password;
  CHECK(sensitive::decide(false, false, "", password) == sensitive::Verdict::kOpen);                        // switched off by the owner
  CHECK(sensitive::decide(true, false, "secret", password) == sensitive::Verdict::kNeedsHttps);             // never over plain HTTP, with a password or not
  CHECK(password.empty());
  CHECK(sensitive::decide(true, true, "", password) == sensitive::Verdict::kNeedsPassword);                 // a session alone is not enough
  CHECK(sensitive::decide(true, true, "correct%20horse%3A%C3%B1", password) == sensitive::Verdict::kCheckPassword);
  CHECK(password == "correct horse:\xC3\xB1");
}

static void test_the_header() {
  std::string out;
  for (const char* bad : {"", "%", "%4", "%zz", "abc%", "a%00b", "a\nb", "\x80"}) CHECK(!sensitive::decode_password(bad, out) && out.empty());
  CHECK(sensitive::decode_password("%41%62c", out) && out == "Abc");
  CHECK(sensitive::decode_password(std::string(sensitive::kLongestPassword, 'a'), out));
  CHECK(!sensitive::decode_password(std::string(sensitive::kLongestPassword + 1, 'a'), out));
}

static bool loosens(const char* text, const sensitive::Protections& now) {
  json::Value document;
  CHECK(json::parse(text, document));
  return sensitive::loosens(document, now);
}

static void test_switching_a_protection_off_needs_the_lock() {
  const sensitive::Protections all{true, true, true, true};
  CHECK(loosens(R"({"security":{"sensitive_lock":false}})", all));
  CHECK(loosens(R"({"security":{"ota_require_sig":false}})", all));
  CHECK(loosens(R"({"security":{"control_require_sig":false}})", all));
  CHECK(loosens(R"({"battery":{"require_sig":false}})", all));
  CHECK(loosens(R"({"battery":{"command_key":"00"}})", all));                      // a new key would sign anything
  CHECK(loosens(R"({"security":{"command_key":"00"}})", all));
  CHECK(loosens(R"({"server":{"command_key":"00"}})", all));
  CHECK(loosens(R"({"command_key":"00"})", all));
  CHECK(loosens(R"({"server":{"control_require_sig":false}})", all));
  CHECK(!loosens(R"({"security":{"sensitive_lock":true,"ota_require_sig":true}})", all));
  CHECK(!loosens(R"({"node":{"name":"roof"},"web":{"mode":"both"}})", all));
  CHECK(!loosens(R"({"security":{"ota_require_sig":false}})", sensitive::Protections{}));   // it is already off
  CHECK(!loosens("[]", all));
}

static void test_every_other_way_of_loosening_needs_the_lock() {
  sensitive::Protections on{true, true, true, true};
  on.ota_check_board = true;
  on.ota_require_board_mark = true;
  on.web_mode = "https";
  CHECK(loosens(R"({"security":{"command_key_clear":true}})", on));                  // no key, no signature asked for
  CHECK(loosens(R"({"battery":{"command_key_clear":true}})", on));
  CHECK(loosens(R"({"server":{"command_key_clear":true}})", on));
  CHECK(!loosens(R"({"security":{"command_key_clear":false}})", on));
  CHECK(loosens(R"({"security":{"ota_check_board":false}})", on));
  CHECK(loosens(R"({"security":{"ota_require_board_mark":false}})", on));
  CHECK(loosens(R"({"web":{"mode":"both"}})", on));
  CHECK(!loosens(R"({"web":{"mode":"https","admin_sources":""}})", on));             // a save that repeats what there is
  CHECK(loosens(R"({"web":{"admin_sources":"0.0.0.0/0"}})", on));
  on.web_mode = "both";
  CHECK(loosens(R"({"web":{"mode":"http"}})", on));
  CHECK(!loosens(R"({"web":{"mode":"https"}})", on));
}

static void test_moving_the_broker_needs_the_lock() {
  struct Broker { std::string uri; };
  struct Mqtt { std::string uri; std::vector<Broker> backup; };
  sensitive::Protections on;
  on.sensitive_lock = true;
  on.brokers = sensitive::broker_list(Mqtt{"mqtt://10.0.0.2:1883", {{"mqtt://10.0.0.3:1883"}}});
  CHECK(loosens(R"({"mqtt":{"uri":"mqtt://10.0.0.9:1883"}})", on));                  // another host
  CHECK(loosens(R"({"mqtt":{"uri":"mqtt://10.0.0.2:8883"}})", on));                  // another port
  CHECK(loosens(R"({"mqtt":{"uri":""}})", on));
  CHECK(loosens(R"({"mqtt":{"backup":[{"uri":"mqtt://10.0.0.9:1883"}]}})", on));     // a new backup broker is obeyed too
  CHECK(!loosens(R"({"mqtt":{"uri":"mqtt://10.0.0.2:1883","backup":[{"uri":"mqtt://10.0.0.3:1883"}],"username":"a"}})", on));   // what is saved already
  CHECK(!loosens(R"({"mqtt":{"backup":[]}})", on));
  CHECK(!loosens(R"({"node":{"name":"roof"}})", on));
  on.sensitive_lock = false;
  CHECK(!loosens(R"({"mqtt":{"uri":"mqtt://10.0.0.9:1883"}})", on));                 // the lock was switched off by the owner
  on.sensitive_lock = true;
  on.brokers = {""};
  CHECK(!loosens(R"({"mqtt":{"uri":"mqtt://10.0.0.9:1883"}})", on));                 // the first broker of a new node
}

int main() {
  test_the_lock();
  test_the_header();
  test_switching_a_protection_off_needs_the_lock();
  test_every_other_way_of_loosening_needs_the_lock();
  test_moving_the_broker_needs_the_lock();
  if (g_failures != 0) { std::printf("%d failure(s)\n", g_failures); return 1; }
  std::printf("sensitive lock: all passed\n");
  return 0;
}
