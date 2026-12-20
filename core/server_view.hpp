// ARMOR-NODE-HMI - what the panel knows of ARMOR-SERVER: the summary it asks for, the state of the link, and what a change in the summary asks of the screen.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
//
// The panel signs in with the login an administrator made for it (POST /api/v1/studio/session), then asks GET /api/v1/panel/summary every few seconds: a few hundred bytes
// with the mode, the nodes that are online and the alarms that need a person. This file reads that answer and decides what the screen shows; the HTTP itself is in
// main/server_link.cpp. Nothing here touches the network or the hardware, so all of it is tested on a computer.
//
// A screen that shows stale data as if it were fresh is worse than a blank one, so the link keeps its own clock: after a few missed answers the summary is marked stale
// and the screen says so.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include "audio_queue.hpp"
#include "json.hpp"

namespace armor::hmi {

enum class Mode { kUnknown, kDisarmed, kArmed };
enum class Severity { kInfo, kWarning, kHigh, kCritical };

struct AlarmLine {
  std::string id, code, source_type, source_id, raised_at;
  Severity severity = Severity::kWarning;
  bool acknowledged = false;
};

// The energy block of the summary: what the panels make, what the house draws, and the battery. Absent (`reporting` false) when no solar equipment has said anything lately.
struct Energy {
  bool present = false;         // the server sent the block at all (an older one does not)
  bool reporting = false;
  int pv_w = 0, load_w = 0;
  bool has_battery = false;     // the battery's power and charge are known
  int battery_w = 0;            // positive while charging
  int soc_percent = 0;
};

// The countdown the server says is running: the time left to leave after arming (exit) or to disarm after a door opened (entry). Absent when none runs, and from a server that does not send it.
struct Delay {
  bool present = false;
  bool entry = false;
  int remaining_s = 0;
};

struct Summary {
  Mode mode = Mode::kUnknown;
  long long revision = 0;
  long long server_time_ms = 0;
  int nodes_online = 0, nodes_total = 0;
  int alarms_active = 0, alarms_unacknowledged = 0;
  std::vector<AlarmLine> alarms;   // at most six, the ones nobody has seen first
  Energy energy;                   // what the solar equipment says (a server older than this block sends none)
  Delay delay;                     // the exit or entry countdown that runs, if any
};

inline Severity severity_from(std::string_view text) {
  if (text == "critical") return Severity::kCritical;
  if (text == "high") return Severity::kHigh;
  if (text == "info") return Severity::kInfo;
  return Severity::kWarning;
}

// Alarms the panel never shows, never sounds and does not count. A person forced to disarm types the duress PIN: the house disarms like any other time and the server raises a critical alarm
// IN SILENCE for the people who must hear of it. A wall panel that rang its siren and turned red for that alarm would tell the person who is standing there with the victim. (The server
// leaves it out of the summary as well; this is the second lock.)
inline bool is_silent_code(std::string_view code) { return code == "duress_disarm"; }

inline const char* to_text(Mode mode) { return mode == Mode::kArmed ? "armed" : mode == Mode::kDisarmed ? "disarmed" : "unknown"; }

// A number from the server as a whole number; one that is not finite or is beyond what a double holds exactly counts as 0 (checked before converting, as converting it would be undefined).
inline long long whole_number(double value) {
  return std::isfinite(value) && value > -9007199254740992.0 && value < 9007199254740992.0 ? static_cast<long long>(value) : 0;
}

// The summary as a JSON value already read: the answer of /api/v1/panel/summary, or the `summary` of a frame of the live channel. False when it is not what the server sends.
inline bool summary_from_value(const json::Value& document, Summary& out) {
  if (!document.is_object()) return false;
  const std::string mode = document.string_or("mode", "");
  if (mode != "armed" && mode != "disarmed") return false;
  const json::Value* nodes = document.get("nodes");
  const json::Value* alarms = document.get("alarms");
  if (nodes == nullptr || !nodes->is_object() || alarms == nullptr || !alarms->is_object()) return false;
  Summary summary;
  summary.mode = mode == "armed" ? Mode::kArmed : Mode::kDisarmed;
  summary.revision = whole_number(document.number_or("revision", 0));
  summary.server_time_ms = whole_number(document.number_or("time_ms", 0));
  summary.nodes_online = static_cast<int>(nodes->integer_or("online", 0, 0, 100000));
  summary.nodes_total = static_cast<int>(nodes->integer_or("total", 0, 0, 100000));
  summary.alarms_active = static_cast<int>(alarms->integer_or("active", 0, 0, 100000));
  summary.alarms_unacknowledged = static_cast<int>(alarms->integer_or("unacknowledged", 0, 0, 100000));
  if (const json::Value* items = alarms->get("items"); items != nullptr && items->is_array()) {
    for (const json::Value& item : items->items) {
      if (!item.is_object()) continue;
      AlarmLine line;
      line.id = item.string_or("id", "");
      line.code = item.string_or("code", "");
      if (line.id.empty() || line.code.empty()) continue;
      line.source_type = item.string_or("source_type", "");
      line.source_id = item.string_or("source_id", "");
      line.raised_at = item.string_or("raised_at", "");
      line.severity = severity_from(item.string_or("severity", "warning"));
      line.acknowledged = item.bool_or("acknowledged", false);
      if (is_silent_code(line.code)) {   // not shown and not counted
        if (summary.alarms_active > 0) --summary.alarms_active;
        if (!line.acknowledged && summary.alarms_unacknowledged > 0) --summary.alarms_unacknowledged;
        continue;
      }
      if (summary.alarms.size() >= 6) continue;   // only six lines fit; the silent ones above are counted whatever their place
      summary.alarms.push_back(std::move(line));
    }
  }
  if (const json::Value* energy = document.get("energy"); energy != nullptr && energy->is_object()) {
    summary.energy.present = true;
    summary.energy.reporting = energy->bool_or("reporting", false);
    summary.energy.pv_w = static_cast<int>(energy->integer_or("pv_w", 0, 0, 10000000));
    summary.energy.load_w = static_cast<int>(energy->integer_or("load_w", 0, 0, 10000000));
    const json::Value* soc = energy->get("soc_percent");
    const json::Value* power = energy->get("battery_w");
    if (soc != nullptr && soc->is_number() && power != nullptr && power->is_number()) {
      summary.energy.has_battery = true;
      summary.energy.soc_percent = static_cast<int>(energy->integer_or("soc_percent", 0, 0, 100));
      summary.energy.battery_w = static_cast<int>(energy->integer_or("battery_w", 0, -10000000, 10000000));
    }
  }
  if (const json::Value* delay = document.get("delay"); delay != nullptr && delay->is_object()) {
    const std::string phase = delay->string_or("phase", "");
    const int left = static_cast<int>(delay->integer_or("remaining_s", 0, 0, 3600));
    if ((phase == "exit" || phase == "entry") && left > 0) {
      summary.delay.present = true;
      summary.delay.entry = phase == "entry";
      summary.delay.remaining_s = left;
    }
  }
  out = std::move(summary);
  return true;
}

// The answer of /api/v1/panel/summary. False when it is not what the server sends (the panel then keeps what it had).
inline bool parse_summary(std::string_view text, Summary& out) {
  json::Value document;
  if (!json::parse(text, document)) return false;
  return summary_from_value(document, out);
}

// A power in the words of a wall: "850 W" under a kilowatt, "1.2 kW" up to ten, "12 kW" above.
inline std::string power_text(int watts) {
  const bool negative = watts < 0;
  const int w = negative ? -watts : watts;
  char buffer[24];
  if (w < 1000) std::snprintf(buffer, sizeof buffer, "%d W", w);
  else if (w < 10000) std::snprintf(buffer, sizeof buffer, "%.1f kW", w / 1000.0);
  else std::snprintf(buffer, sizeof buffer, "%d kW", (w + 500) / 1000);
  return std::string(negative ? "-" : "") + buffer;
}

// ---- the state of the link ------------------------------------------------------------------------------------------------------------------------

enum class Link {
  kNotConfigured,   // the settings do not say where the server is yet
  kNoNetwork,       // the panel has no address yet
  kConnecting,      // signing in
  kOnline,          // an answer within the last few polls
  kStale,           // answers stopped: what is on the screen is old
  kDenied,          // the server refused the login of the panel: someone has to fix the user in the settings
};

// What went wrong with one request, as the HTTP layer reports it.
enum class Failure { kNoReply, kUnauthorized, kForbidden, kServerError, kBadAnswer };

class LinkTracker {
 public:
  // `poll_s`: how often the panel asks. The summary is stale after `kStaleAfterPolls` polls without an answer.
  explicit LinkTracker(int poll_s = 3) : poll_ms_(std::max(1, poll_s) * 1000LL) {}

  void configure(bool server_enabled, int poll_s) {
    configured_ = server_enabled;
    poll_ms_ = std::max(1, poll_s) * 1000LL;
    live_heartbeat_ms_ = 0;
    if (!configured_) link_ = Link::kNotConfigured;
    else if (link_ == Link::kNotConfigured) link_ = Link::kConnecting;
  }
  void set_network(bool has_address) { has_network_ = has_address; }

  void on_signed_in(std::int64_t now_ms) { signed_in_ = true; failures_ = 0; last_ok_ms_ = now_ms; link_ = Link::kOnline; }
  void on_summary(std::int64_t now_ms, const Summary& summary) { summary_ = summary; have_summary_ = true; last_ok_ms_ = now_ms; failures_ = 0; old_ = false; link_ = Link::kOnline; signed_in_ = true; }
  void on_failure(std::int64_t now_ms, Failure why) {
    ++failures_;
    if (why == Failure::kUnauthorized) {
      // the session ended or the login is wrong: sign in again; two refusals in a row mean the login itself is wrong
      signed_in_ = false;
      if (++refusals_ >= 2) { link_ = Link::kDenied; return; }
    } else if (why == Failure::kForbidden) {
      link_ = Link::kDenied;
      return;
    }
    update(now_ms);
  }
  void on_login_accepted() { refusals_ = 0; }

  // Call now and then (the HTTP task does it at every poll): decides between online, stale and the rest from the clock.
  void update(std::int64_t now_ms) {
    // How old what is on the screen is does not depend on why the answers stopped (no address, a refused login, a server that is down): it is old after a few missed polls.
    old_ = have_summary_ && now_ms - last_ok_ms_ > stale_after_ms();
    if (!configured_) { link_ = Link::kNotConfigured; return; }
    if (!has_network_) { link_ = Link::kNoNetwork; return; }
    if (link_ == Link::kDenied) return;
    if (!have_summary_ && !signed_in_) { link_ = Link::kConnecting; return; }
    link_ = (have_summary_ && now_ms - last_ok_ms_ > stale_after_ms()) ? Link::kStale : (have_summary_ || signed_in_ ? Link::kOnline : Link::kConnecting);
  }

  // How long to wait before the next try: the poll interval while things work, then longer after each failure (never more than a minute), so a server that is down is
  // not asked every three seconds.
  std::int64_t next_delay_ms() const {
    if (failures_ == 0) return poll_ms_;
    std::int64_t delay = poll_ms_;
    for (int i = 1; i < failures_ && delay < 60000; ++i) delay *= 2;
    return std::min<std::int64_t>(delay, 60000);
  }

  // A person asked for a try now (the refresh icon): the pause that grew with the failures starts again from the poll interval. Nothing else about the link changes.
  void restart_pause() { failures_ = 0; }

  // The summary on the screen is older than a few polls, whatever state the link is in. Together with `current()` it is what the screen uses to dim and to refuse an order.
  bool old() const { return old_; }
  // Only an online link gives news the person may act on: with no network, a refused login or a stale summary the screen shows what it knew, dimmed, and orders nothing.
  bool current() const { return link_ == Link::kOnline && !old_; }
  bool signed_in() const { return signed_in_; }
  Link link() const { return link_; }
  bool has_summary() const { return have_summary_; }
  const Summary& summary() const { return summary_; }
  int failures() const { return failures_; }

  static constexpr int kStaleAfterPolls = 4;

  // While the live channel is the way the summary arrives, news comes when something changes and, at least, at the heartbeat the server announced: the summary is stale only after a few
  // heartbeats have not come (and never sooner than the polls would have taken). 0 when the panel asks (the channel is off or not connected).
  void set_live_heartbeat_ms(std::int64_t heartbeat_ms) { live_heartbeat_ms_ = heartbeat_ms > 0 ? heartbeat_ms : 0; }
  std::int64_t stale_after_ms() const { return std::max<std::int64_t>(kStaleAfterPolls * poll_ms_, live_heartbeat_ms_ > 0 ? kStaleAfterHeartbeats * live_heartbeat_ms_ : 0); }
  static constexpr int kStaleAfterHeartbeats = 3;

 private:
  bool configured_ = false, has_network_ = false, signed_in_ = false, have_summary_ = false, old_ = false;
  Link link_ = Link::kNotConfigured;
  std::int64_t poll_ms_ = 3000, last_ok_ms_ = 0, live_heartbeat_ms_ = 0;
  int failures_ = 0, refusals_ = 0;
  Summary summary_;
};

// ---- what a change asks of the screen -------------------------------------------------------------------------------------------------------------------

// The alarms in `now` that are new and nobody has acknowledged since `before` (the ids the panel already knew of): these wake the screen and, when the settings say so,
// make a sound. The first summary after a start only teaches the panel what exists, so a panel that was just switched on does not ring for old alarms.
inline std::vector<AlarmLine> new_unacknowledged(const std::vector<std::string>& known_ids, bool first, const Summary& now) {
  std::vector<AlarmLine> fresh;
  if (first) return fresh;
  for (const AlarmLine& line : now.alarms) {
    if (line.acknowledged) continue;
    if (std::find(known_ids.begin(), known_ids.end(), line.id) == known_ids.end()) fresh.push_back(line);
  }
  return fresh;
}

inline std::vector<std::string> ids_of(const Summary& summary) {
  std::vector<std::string> ids;
  for (const AlarmLine& line : summary.alarms) ids.push_back(line.id);
  return ids;
}

// The ids the panel has already seen: the ones it knew plus those of `summary`, the newest last, at most `limit` of them. The summary carries only a few lines, so an alarm that
// drops out of it and comes back (when others are acknowledged) is still known and does not ring again as if it were new.
inline void remember_ids(std::vector<std::string>& known, const Summary& summary, std::size_t limit = 64) {
  for (const AlarmLine& line : summary.alarms) {
    if (std::find(known.begin(), known.end(), line.id) == known.end()) known.push_back(line.id);
  }
  if (known.size() > limit) known.erase(known.begin(), known.begin() + static_cast<std::ptrdiff_t>(known.size() - limit));
}

// The most severe unacknowledged alarm decides the colour of the screen.
enum class Tone { kCalm, kReview, kAlert };
// What the speaker does for the alarms that have just arrived: nothing, a notice (a warning), the rising pattern of an alarm (a high one) or a siren (a critical one), by the most serious of them.
// `floor` is the least serious that sounds: 0 any alarm, 1 only high and critical, 2 only critical.
enum class Cue { kNone, kNotice, kAlarm, kSiren };
inline Cue cue_for(const std::vector<AlarmLine>& fresh, int floor) {
  int worst = -1;
  for (const AlarmLine& alarm : fresh) {
    const int rank = alarm.severity == Severity::kCritical ? 2 : alarm.severity == Severity::kHigh ? 1 : 0;
    if (rank > worst) worst = rank;
  }
  if (worst < 0 || worst < floor) return Cue::kNone;
  return worst == 2 ? Cue::kSiren : worst == 1 ? Cue::kAlarm : Cue::kNotice;
}

// The same by origin: an alarm of a kind that has a tone chosen makes that tone (and sounds whatever `floor` says), one of a kind set to "none" makes nothing, and the rest go by severity and
// `floor` as above. The sound goes with the most serious of them (a siren before an alarm tone before a notice).
inline Cue cue_for(const std::vector<AlarmLine>& fresh, int floor, const std::array<ToneChoice, kSourceKinds>& by_source) {
  Cue best = Cue::kNone;
  const auto rank = [](Cue cue) { return cue == Cue::kSiren ? 3 : cue == Cue::kAlarm ? 2 : cue == Cue::kNotice ? 1 : 0; };
  for (const AlarmLine& alarm : fresh) {
    Cue cue = Cue::kNone;
    switch (by_source[static_cast<std::size_t>(source_kind(alarm.source_type))]) {
      case ToneChoice::kNotice: cue = Cue::kNotice; break;
      case ToneChoice::kAlarm: cue = Cue::kAlarm; break;
      case ToneChoice::kSiren: cue = Cue::kSiren; break;
      case ToneChoice::kOff: cue = Cue::kNone; break;
      case ToneChoice::kAuto: cue = cue_for(std::vector<AlarmLine>{alarm}, floor); break;
      case ToneChoice::kSpoken:
      case ToneChoice::kCustom: cue = cue_for(std::vector<AlarmLine>{alarm}, 0); break;   // the tone of its severity, the one that sounds if the server does not give the audio
    }
    if (rank(cue) > rank(best)) best = cue;
  }
  return best;
}

inline Tone tone_of(const Summary& summary) {
  Tone tone = Tone::kCalm;
  for (const AlarmLine& line : summary.alarms) {
    if (line.acknowledged) continue;
    if (line.severity == Severity::kHigh || line.severity == Severity::kCritical) return Tone::kAlert;
    tone = Tone::kReview;
  }
  if (tone == Tone::kCalm && summary.alarms_unacknowledged > 0) tone = Tone::kReview;   // more than the six that were sent
  return tone;
}

// The brightness the screen has now: the day's, or the night's between `night_from` and `night_to` (both hours 0..23; the night may cross midnight).
inline int effective_brightness(int hour, int day, int night, int night_from, int night_to) {
  if (night_from == night_to) return day;
  const bool in_night = night_from < night_to ? (hour >= night_from && hour < night_to) : (hour >= night_from || hour < night_to);
  return in_night ? night : day;
}

}  // namespace armor::hmi
