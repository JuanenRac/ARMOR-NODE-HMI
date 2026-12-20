// ARMOR-NODE-HMI - host tests of the answers and names of the update from the server and from the card.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include <string>

#include "../core/local_update.hpp"
#include "check.hpp"

using namespace armor::localupdate;

int main() {
  CHECK(check_path("jc1060-rev3", "0.5.9") == "/api/v1/panel/firmware?type=hmi&board=jc1060-rev3&current=0.5.9");
  CHECK(check_path("a&b", "0.5.9").empty() && image_path("jc1060-rev3", "").empty());
  Offer offer;
  const std::string good = "{\"latest\":{\"version\":\"0.6.0\",\"size\":2000000,\"signature\":\"" + std::string(128, 'a') + "\"}}";
  CHECK(read_offer(good, "0.5.9", offer).empty() && offer.version == "0.6.0" && offer.size == 2000000);
  CHECK(read_offer(good, "0.6.0", offer).empty() && offer.version.empty());   // not newer
  CHECK(read_offer("{\"latest\":null}", "0.5.9", offer).empty() && offer.version.empty());
  CHECK(read_offer("nonsense", "0.5.9", offer) == "bad_answer");
  CHECK(read_offer("{\"latest\":{\"version\":\"0.6.0\",\"size\":10,\"signature\":\"ab\"}}", "0.5.9", offer) == "bad_answer");
  CHECK(card_image_name("armor_hmi-jc1060-rev3.bin") && !card_image_name("../x.bin") && !card_image_name(".bin") && !card_image_name("x.bin.sig2"));
  FINISH("test_local_update");
}
