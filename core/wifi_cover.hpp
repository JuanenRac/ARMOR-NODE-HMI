// ARMOR-NODE-HMI - the Wi-Fi coverage icon of the header: how many bars a signal is worth, which of the five states the icon is in and the text of the signal for the About page. Pure:
// nothing here asks the radio; the screen hands over the figures the network last gave (steadied by core/wifi_smooth.hpp). Tested on a computer.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#pragma once
#include <array>
#include <string>

namespace armor::hmi::cover {

constexpr int kMostBars = 4;
constexpr int kHysteresisDb = 3;   // a bar is lost only when the signal is more than this many dB under its level, and gained as soon as it reaches it

// A signal (dBm) is worth n bars when it reaches the n-th level; the four levels grow with the bars.
struct Bars {
  std::array<int, kMostBars> dbm{{-85, -75, -67, -55}};
};

// 0 to 4. A figure of 0 or above is a radio that has not measured: no bars.
inline int bars_of(int rssi_dbm, const Bars& bars = Bars{}) {
  if (rssi_dbm >= 0) return 0;
  int count = 0;
  for (const int level : bars.dbm)
    if (rssi_dbm >= level) ++count;
  return count;
}

// The bars with a margin so that a signal on the line between two levels does not flicker. `previous` is what the icon showed before. A signal not measured (0 or above) is no bars at once.
inline int steady_bars(int rssi_dbm, int previous, const Bars& bars = Bars{}, int margin_db = kHysteresisDb) {
  const int now = bars_of(rssi_dbm, bars);
  if (rssi_dbm >= 0 || now >= previous) return now;
  return bars_of(rssi_dbm + (margin_db < 0 ? 0 : margin_db), bars) >= previous ? previous : now;
}

// What the icon says.
enum class Kind {
  kOff,            // no Wi-Fi network is set up (or the node is only an access point): empty bars, struck out in grey
  kDisconnected,   // a network is set up but the node is not joined to it: empty bars, struck out in red
  kOk,             // joined, and the server answers (or none is asked): the bars of the signal
  kNoServer,       // joined, but the server does not answer: the bars and a warning
  kEthernet,       // the cable carries the traffic: the cable, not the radio
};

struct Cover {
  Kind kind = Kind::kOff;
  int bars = 0;   // only for kOk and kNoServer
  bool operator==(const Cover& other) const { return kind == other.kind && bars == other.bars; }
  bool operator!=(const Cover& other) const { return !(*this == other); }
};

// `ethernet_up`: the cable has an address and carries the traffic. `server_expected`: a server is set up and being asked; `server_answers`: its last turn was answered recently.
// `previous_bars`: what the icon showed before (-1: nothing, the bars are the signal as it is).
inline Cover cover_of(bool wifi_on, bool joined, int rssi_dbm, bool ethernet_up, bool server_expected, bool server_answers, int previous_bars = -1, const Bars& bars = Bars{},
                      int margin_db = kHysteresisDb) {
  Cover out;
  if (ethernet_up) {
    out.kind = Kind::kEthernet;
    return out;
  }
  if (!wifi_on) return out;
  if (!joined) {
    out.kind = Kind::kDisconnected;
    return out;
  }
  out.bars = previous_bars < 0 ? bars_of(rssi_dbm, bars) : steady_bars(rssi_dbm, previous_bars, bars, margin_db);
  out.kind = server_expected && !server_answers ? Kind::kNoServer : Kind::kOk;
  return out;
}

// The bars an icon of this state lights (what is drawn): only a joined network lights any.
inline int lit_bars(const Cover& cover) { return cover.kind == Kind::kOk || cover.kind == Kind::kNoServer ? cover.bars : 0; }

// The signal for the About page: "-62 dBm", or "-" while the node is not joined or has no reading.
inline std::string signal_text(bool joined, int rssi_dbm) { return joined && rssi_dbm < 0 ? std::to_string(rssi_dbm) + " dBm" : std::string("-"); }

}  // namespace armor::hmi::cover
