// ARMOR-NODE-HMI host tests of the Wi-Fi coverage icon (the bars, the steadied signal, the states) and of the refresh icon (the state of a try asked for by hand).
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include <cstdint>

#include "check.hpp"
#include "../core/manual_retry.hpp"
#include "../core/server_view.hpp"
#include "../core/wifi_cover.hpp"
#include "../core/wifi_smooth.hpp"

using namespace armor::hmi::cover;
namespace rf = armor::hmi::refresh;

static void test_bars_of_edges() {
  CHECK(bars_of(0) == 0 && bars_of(1) == 0 && bars_of(50) == 0);   // a radio that has not measured: no bars
  CHECK(bars_of(-1) == 4 && bars_of(-55) == 4 && bars_of(-56) == 3);
  CHECK(bars_of(-67) == 3 && bars_of(-68) == 2);
  CHECK(bars_of(-75) == 2 && bars_of(-76) == 1);
  CHECK(bars_of(-85) == 1 && bars_of(-86) == 0);
  CHECK(bars_of(-127) == 0 && bars_of(-1000) == 0);   // the weakest the radio gives, and nonsense below it
  Bars narrow;
  narrow.dbm = {{-90, -80, -70, -60}};
  CHECK(bars_of(-60, narrow) == 4 && bars_of(-61, narrow) == 3 && bars_of(-90, narrow) == 1 && bars_of(-91, narrow) == 0);
  int last = 0;
  for (int rssi = -127; rssi < 0; ++rssi) {   // never more bars for a weaker signal
    CHECK(bars_of(rssi) >= last);
    last = bars_of(rssi);
  }
}

static void test_steady_bars_margin() {
  CHECK(steady_bars(-58, 4) == 4);   // 3 dB under the level of the fourth bar: it is kept
  CHECK(steady_bars(-59, 4) == 3);   // more than the margin under: it is lost
  CHECK(steady_bars(-55, 3) == 4);   // reaching a level gains the bar at once
  CHECK(steady_bars(-70, 3) == 3 && steady_bars(-71, 3) == 2);
  CHECK(steady_bars(-90, 1) == 0);   // far under
  CHECK(steady_bars(-60, 4, Bars{}, 0) == 3);   // margin 0: no hysteresis
  CHECK(steady_bars(-60, 4, Bars{}, -5) == 3);   // a negative margin is no margin
  CHECK(steady_bars(-60, 4, Bars{}, 10) == 4);   // a wide margin keeps the bar longer
  CHECK(steady_bars(0, 4) == 0 && steady_bars(5, 3) == 0);   // not measured: no bars at once, whatever was shown
  CHECK(steady_bars(-60, 0) == 3);                 // nothing shown before: the signal as it is
  CHECK(steady_bars(-60, 3) == 3);                 // equal: unchanged
  CHECK(steady_bars(-100, 4, Bars{}, 3) == 0);     // a drop of several bars is not held by a small margin
}

static void test_cover_states() {
  Cover cover = cover_of(true, true, -60, true, true, true);
  CHECK(cover.kind == Kind::kEthernet && lit_bars(cover) == 0);   // the cable wins over everything
  cover = cover_of(false, false, 0, true, true, false);
  CHECK(cover.kind == Kind::kEthernet);
  cover = cover_of(false, false, 0, false, true, true);
  CHECK(cover.kind == Kind::kOff && cover.bars == 0 && lit_bars(cover) == 0);
  cover = cover_of(false, true, -40, false, true, true);
  CHECK(cover.kind == Kind::kOff && cover.bars == 0);   // switched off: even a stray signal shows no bars
  cover = cover_of(true, false, -40, false, true, true);
  CHECK(cover.kind == Kind::kDisconnected && cover.bars == 0 && lit_bars(cover) == 0);
  cover = cover_of(true, true, -60, false, true, true);
  CHECK(cover.kind == Kind::kOk && cover.bars == 3 && lit_bars(cover) == 3);
  cover = cover_of(true, true, -60, false, false, false);
  CHECK(cover.kind == Kind::kOk);   // no server asked: not a warning
  cover = cover_of(true, true, -60, false, true, false);
  CHECK(cover.kind == Kind::kNoServer && cover.bars == 3 && lit_bars(cover) == 3);
  cover = cover_of(true, true, 0, false, true, true);
  CHECK(cover.kind == Kind::kOk && cover.bars == 0);   // joined with no reading: the state is right, the bars are empty
  cover = cover_of(true, true, -58, false, true, true, 4);
  CHECK(cover.bars == 4);   // the previous bars hold the icon at the line
  cover = cover_of(true, true, -59, false, true, true, 4);
  CHECK(cover.bars == 3);
  cover = cover_of(true, true, -58, false, true, true, -1);
  CHECK(cover.bars == 3);   // nothing shown before: the signal as it is
  Cover two_ok, three_ok, two_warn;   // (a brace list with a comma cannot be an argument of CHECK)
  two_ok.kind = Kind::kOk;
  two_ok.bars = 2;
  three_ok = two_ok;
  three_ok.bars = 3;
  two_warn = two_ok;
  two_warn.kind = Kind::kNoServer;
  CHECK(Cover() == Cover() && two_ok != three_ok && two_ok != two_warn);
}

static void test_signal_text() {
  CHECK(signal_text(true, -62) == "-62 dBm");
  CHECK(signal_text(true, 0) == "-" && signal_text(true, 7) == "-");
  CHECK(signal_text(false, -62) == "-");
}

static void test_smoother_basics() {
  Smoother s;
  Smoothed out = s.feed(0, false, true, -60);   // no address: not joined, nothing taken
  CHECK(!out.joined && out.rssi == 0 && !out.held);
  out = s.feed(1000, true, false, 0);           // joined, never a good reading: no signal, nothing to hold
  CHECK(out.joined && out.rssi == 0 && !out.held);
  out = s.feed(2000, true, true, -60);
  CHECK(out.joined && out.rssi == -60 && !out.held);
  out = s.feed(5000, true, true, -70);
  CHECK(out.rssi == -65);
  out = s.feed(8000, true, true, -61);
  CHECK(out.rssi == -63);   // (-60 -70 -61) / 3 = -63.67, cut towards zero
}

static void test_smoother_rejects_bad_readings() {
  Smoother s;
  CHECK(s.feed(0, true, true, 0).rssi == 0);        // 0 is not a signal even when the read says ok
  CHECK(s.feed(0, true, true, 12).rssi == 0);
  CHECK(s.feed(0, true, true, -128).rssi == 0);     // below what the radio can give
  CHECK(s.feed(0, true, true, -32768).rssi == 0);
  CHECK(s.feed(0, true, true, -127).rssi == -127);  // the extreme that is valid
  Smoother t;
  CHECK(t.feed(0, true, true, -1).rssi == -1);      // the other extreme
  CHECK(t.feed(100, true, false, -50).rssi == -1);  // read not ok: the figure given is ignored, the last good one is held
}

static void test_smoother_window() {
  Smoother s;
  const int readings[] = {-50, -60, -70, -80, -90};
  Smoothed out;
  for (int i = 0; i < 5; ++i) out = s.feed(i * 3000, true, true, readings[i]);
  CHECK(out.rssi == -75);   // only the last four count: -60 -70 -80 -90
  out = s.feed(15000, true, true, -90);
  CHECK(out.rssi == -82);   // -70 -80 -90 -90 = -82.5 cut towards zero
  for (int i = 0; i < 4; ++i) out = s.feed(20000 + i * 3000, true, true, -40);
  CHECK(out.rssi == -40);   // the window is full of the new figure
}

static void test_smoother_hold_limits() {
  Smoother s;
  s.feed(1000, true, true, -60);
  Smoothed out = s.feed(1000 + kHoldMs - 1, true, false, 0);
  CHECK(out.joined && out.held && out.rssi == -60);   // one millisecond before the limit: still held
  out = s.feed(1000 + kHoldMs, true, false, 0);
  CHECK(out.joined && !out.held && out.rssi == 0);    // at the limit: let go, but still joined (the address is there)
  out = s.feed(1000 + kHoldMs + 3000, true, true, -62);
  CHECK(out.joined && !out.held && out.rssi == -61);  // a good reading comes back into the mean
  out = s.feed(1000 + kHoldMs + 4000, true, false, 0);
  CHECK(out.held && out.rssi == -61);                 // the hold counts from the last good reading
  Smoother back;
  back.feed(50000, true, true, -60);
  out = back.feed(40000, true, false, 0);             // the clock went back: nothing is held on a time that makes no sense
  CHECK(out.joined && !out.held && out.rssi == 0);
}

static void test_smoother_cut_forgets() {
  Smoother s;
  s.feed(1000, true, true, -50);
  s.feed(4000, true, true, -52);
  Smoothed out = s.feed(5000, false, false, 0);       // the address is gone: told at once, nothing held
  CHECK(!out.joined && out.rssi == 0 && !out.held);
  out = s.feed(6000, true, false, 0);                 // back with an address but no reading yet: what was read before the cut says nothing of this network
  CHECK(out.joined && out.rssi == 0 && !out.held);
  out = s.feed(7000, true, true, -80);
  CHECK(out.rssi == -80);                             // the mean starts again
}

static void test_smoother_feeds_the_icon_without_flicker() {
  // a link that fails one read in three never drops the icon from three bars to none
  Smoother s;
  int shown = -1;
  int lowest = 4;
  for (int i = 0; i < 40; ++i) {
    const bool ok = i % 3 != 2;
    const Smoothed steady = s.feed(i * 3000, true, ok, -62);
    const Cover cover = cover_of(true, steady.joined, steady.rssi, false, true, true, shown);
    shown = lit_bars(cover);
    if (i > 0 && shown < lowest) lowest = shown;
  }
  CHECK(lowest == 3);
}

static void test_retry_flow() {
  rf::Retry r;
  CHECK(r.phase(0) == rf::Phase::kIdle);
  CHECK(r.begin(1000));
  CHECK(r.phase(1000) == rf::Phase::kBusy);
  CHECK(!r.begin(2000));   // a try is under way: the touch does nothing more
  r.ended(500, 2500, true);   // a turn that began before the touch says nothing of the try
  CHECK(r.phase(2500) == rf::Phase::kBusy);
  r.ended(1500, 3000, true);
  CHECK(r.phase(3000) == rf::Phase::kOk);
  CHECK(r.phase(3000 + rf::kShowMs - 1) == rf::Phase::kOk);
  CHECK(r.phase(3000 + rf::kShowMs) == rf::Phase::kIdle);
  r.ended(3500, 3600, false);   // nothing is asked: a later turn changes nothing
  CHECK(r.phase(3600) == rf::Phase::kOk);
  CHECK(r.begin(20000) && r.phase(20000) == rf::Phase::kBusy);   // a new try after the result went away
}

static void test_retry_failure_and_limits() {
  rf::Retry r;
  CHECK(r.begin(0));
  r.ended(0, 100, false);   // a turn that began at the very moment of the touch counts
  CHECK(r.phase(100) == rf::Phase::kFailed);
  CHECK(r.phase(100 + rf::kShowMs - 1) == rf::Phase::kFailed);
  CHECK(r.phase(100 + rf::kShowMs) == rf::Phase::kIdle);
  CHECK(r.begin(100 + 1000));   // a failed result is not busy: a new touch starts a new try at once
  CHECK(r.phase(1100) == rf::Phase::kBusy);

  rf::Retry slow;
  CHECK(slow.begin(10000));
  CHECK(slow.phase(10000 + rf::kBusyMaxMs - 1) == rf::Phase::kBusy);   // the turn has not come out yet
  CHECK(!slow.begin(10000 + rf::kBusyMaxMs - 1));
  CHECK(slow.phase(10000 + rf::kBusyMaxMs) == rf::Phase::kFailed);     // too long: told as failed
  CHECK(slow.phase(10000 + rf::kBusyMaxMs + rf::kShowMs - 1) == rf::Phase::kFailed);
  CHECK(slow.phase(10000 + rf::kBusyMaxMs + rf::kShowMs) == rf::Phase::kIdle);
  slow.ended(10000, 10000 + rf::kBusyMaxMs + 10, true);   // a turn that comes out after the limit does not turn the failure into a success
  CHECK(slow.phase(10000 + rf::kBusyMaxMs + 10) == rf::Phase::kFailed);
  CHECK(slow.begin(10000 + rf::kBusyMaxMs + 20));         // and a new touch is allowed once the time ran out

  rf::Retry idle;
  idle.ended(0, 10, true);   // a turn with nothing asked
  CHECK(idle.phase(10) == rf::Phase::kIdle);
  CHECK(idle.begin(0) && idle.phase(0) == rf::Phase::kBusy);   // the first touch at time zero
}

static void test_pause_restarts_on_touch() {
  armor::hmi::LinkTracker link(3);
  link.configure(true, 3);
  link.set_network(true);
  link.on_signed_in(0);
  CHECK(link.next_delay_ms() == 3000);
  for (int i = 0; i < 6; ++i) link.on_failure(1000 * (i + 1), armor::hmi::Failure::kNoReply);
  CHECK(link.failures() == 6 && link.next_delay_ms() > 3000);   // the pause has grown
  link.restart_pause();
  CHECK(link.failures() == 0 && link.next_delay_ms() == 3000);   // a touch on the refresh icon starts it again from the poll interval
  link.restart_pause();
  CHECK(link.failures() == 0);                                   // twice changes nothing
}

int main() {
  test_pause_restarts_on_touch();
  test_bars_of_edges();
  test_steady_bars_margin();
  test_cover_states();
  test_signal_text();
  test_smoother_basics();
  test_smoother_rejects_bad_readings();
  test_smoother_window();
  test_smoother_hold_limits();
  test_smoother_cut_forgets();
  test_smoother_feeds_the_icon_without_flicker();
  test_retry_flow();
  test_retry_failure_and_limits();
  FINISH("wifi_cover");
}
