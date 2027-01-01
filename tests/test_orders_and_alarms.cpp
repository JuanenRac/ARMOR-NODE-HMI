// Host tests of the screen's answers to a refused order, a recording that ends by its time limit and an image of another program.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "../core/ack_flow.hpp"
#include "../core/local_update.hpp"
#include "../core/view_model.hpp"
#include "../core/voice_session.hpp"
#include "check.hpp"

using namespace armor;

static void test_refused_arm() {
  CHECK(hmi::order_error(409, "{\"error\":\"the mode away has no zones\",\"code\":\"no_zones_assigned\"}") == "no_zones");
  CHECK(hmi::order_error(409, "{\"code\":\"something_else\"}") == "failed");
  // the same refusal twice is two answers: the screen tells the second one too
  const hmi::Summary summary;
  const hmi::ViewModel first = hmi::make_view(summary, hmi::Link::kNotConfigured, false, false, false, "wrong_pin", 1);
  const hmi::ViewModel second = hmi::make_view(summary, hmi::Link::kNotConfigured, false, false, false, "wrong_pin", 2);
  CHECK(!(first == second));
}

static void test_listening_limit() {
  voice::Session session;
  session.set_enabled(true, 0);
  session.on_event(voice::Event::kWake, 100000);
  CHECK(session.state() == voice::State::kListening);
  CHECK(!session.still(voice::State::kListening, 200000));   // the limit of listening has passed: the recording stops
  CHECK(session.finish_listening(200000));                   // and what was said is sent, not thrown away
  CHECK(session.state() == voice::State::kThinking);
  session.on_event(voice::Event::kTouch, 200100);            // cancelled
  CHECK(!session.finish_listening(200200));
}

static void test_another_program() {
  std::vector<std::uint8_t> head(256, 0);
  head[0] = 0xE9;
  head[32] = 0x32; head[33] = 0x54; head[34] = 0xCD; head[35] = 0xAB;
  std::memcpy(head.data() + 80, "armor-hmi", 9);
  CHECK(!localupdate::another_program(head.data(), head.size(), "armor-hmi"));
  CHECK(localupdate::another_program(head.data(), head.size(), "armor-alarm"));
  CHECK(!localupdate::another_program(head.data(), 100, "armor-alarm"));   // too few bytes to tell
  head[32] = 0;
  CHECK(!localupdate::another_program(head.data(), head.size(), "armor-alarm"));   // no description: left to the check after the download
  CHECK(!localupdate::another_program(nullptr, 0, "armor-alarm"));
}

int main() {
  test_refused_arm();
  test_listening_limit();
  test_another_program();
  FINISH("test_orders_and_alarms");
}
