// ARMOR-NODE-HMI host tests - whether a firmware image fits the slot it would be written to (the size of the slot is read at run time; only a safety cap is fixed).
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include <string>

#include "../core/local_update.hpp"
#include "../core/slot_fit.hpp"
#include "check.hpp"

using namespace armor::slotfit;

static void test_verdict() {
  const std::size_t six = 0x600000, six_and_half = 0x680000;
  CHECK(std::string(verdict(2'400'000, six)).empty());                           // the image of today in a slot of the old table
  CHECK(std::string(verdict(six, six)).empty());                                  // exactly the slot
  CHECK(std::string(verdict(six + 1, six)) == "image_too_big_for_slot");          // one byte more
  CHECK(std::string(verdict(six + 1, six_and_half)).empty());                     // the same image fits the bigger slot: the limit follows the table
  CHECK(std::string(verdict(six_and_half, six_and_half)).empty());
  CHECK(std::string(verdict(0x300001, 0x300000)) == "image_too_big_for_slot");    // a node that still has the first, smaller table
  CHECK(std::string(verdict(kMinImage - 1, six)) == "bad_size");                  // too small to be a firmware
  CHECK(std::string(verdict(0, six)) == "bad_size");
  CHECK(std::string(verdict(kMinImage, six)).empty());
  CHECK(std::string(verdict(kSafetyCap + 1, 0x1000000)) == "bad_size");           // above the safety cap, whatever the slot says
  CHECK(std::string(verdict(kSafetyCap, 0x900000)).empty());
  CHECK(std::string(verdict(2'400'000, 0)) == "no_partition");                    // no slot to write to
}

static void test_offer_size() {
  CHECK(credible_size(2'000'000) == 2'000'000);
  CHECK(credible_size(0) == 0);
  CHECK(credible_size(-5) == 0);
  CHECK(credible_size(static_cast<long long>(kSafetyCap)) == kSafetyCap);
  CHECK(credible_size(static_cast<long long>(kSafetyCap) + 1) == 0);
  CHECK(credible_size(1LL << 40) == 0);
}

static void test_offer_is_not_limited_by_a_table() {
  // an offer of the server bigger than the slot of the table of before (6 MB) is read: the slot, not the reader of the answer, says whether it fits
  armor::localupdate::Offer offer;
  const std::string body = "{\"latest\":{\"version\":\"0.7.0\",\"size\":6700000,\"signature\":\"" + std::string(128, 'b') + "\"}}";
  CHECK(armor::localupdate::read_offer(body, "0.6.0", offer).empty() && offer.size == 6700000);
  CHECK(std::string(verdict(offer.size, 0x600000)) == "image_too_big_for_slot");
  CHECK(std::string(verdict(offer.size, 0x680000)).empty());
  const std::string huge = "{\"latest\":{\"version\":\"0.7.0\",\"size\":99999999,\"signature\":\"" + std::string(128, 'b') + "\"}}";
  CHECK(armor::localupdate::read_offer(huge, "0.6.0", offer) == "bad_answer");
}

int main() {
  test_verdict();
  test_offer_size();
  test_offer_is_not_limited_by_a_table();
  FINISH("test_slot_fit");
}
