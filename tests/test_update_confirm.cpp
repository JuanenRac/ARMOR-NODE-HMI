// ARMOR-NODE-HMI host tests - whether a new image is confirmed, waited for or rolled back.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include <cstdio>
#if __has_include("../core/update_confirm.hpp")
#include "../core/update_confirm.hpp"
#else
#include "../main/core/update_confirm.hpp"
#endif

using namespace armor::update_confirm;

static int failures = 0;
#define CHECK(condition) do { if (!(condition)) { ++failures; std::printf("FAIL line %d: %s\n", __LINE__, #condition); } } while (0)

int main() {
  Facts facts;
  facts.needs_address = true;
  facts.has_address = true;
  facts.up_s = kMinRunS - 1;
  CHECK(judge(facts, 300) == Verdict::kWait);
  facts.up_s = kMinRunS;
  CHECK(judge(facts, 300) == Verdict::kConfirm);

  // a network is set up: its own access point does not stand for an address
  facts.has_address = false;
  facts.own_ap = true;
  CHECK(!reachable(facts));
  CHECK(judge(facts, 300) == Verdict::kWait);
  facts.up_s = 299;
  CHECK(judge(facts, 300) == Verdict::kWait);
  facts.up_s = 300;
  CHECK(judge(facts, 300) == Verdict::kGoBack);
  facts.has_address = true;   // an address that arrives at the last look still counts
  CHECK(judge(facts, 300) == Verdict::kConfirm);

  // no network set up (set-up mode, access point alone): the access point is the way in
  facts.needs_address = false;
  facts.has_address = false;
  facts.up_s = kMinRunS;
  CHECK(judge(facts, 300) == Verdict::kConfirm);
  facts.own_ap = false;
  CHECK(judge(facts, 300) == Verdict::kWait);
  facts.up_s = 300;
  CHECK(judge(facts, 300) == Verdict::kGoBack);
  facts.has_address = true;
  CHECK(reachable(facts));

  // a deadline shorter than the minimum run never rolls back an image before that
  facts.has_address = false;
  facts.up_s = kMinRunS - 1;
  CHECK(judge(facts, 10) == Verdict::kWait);

  std::printf("test_update_confirm: %d failures\n", failures);
  return failures == 0 ? 0 : 1;
}
