// A.R.M.O.R. host test - the edges of the small rules shared by the nodes: the record of a slot (core/slot_trust.hpp), the match of an MQTT topic (core/mqtt_topic.hpp), the stored
// certificate authority (core/mqtt_tls.hpp), the lock of the sensitive requests (core/sensitive_lock.hpp), the link and signal watches (core/link_watch.hpp), the key of a passphrase and of the settings PIN (core/pbkdf2.hpp) and the heartbeat of the watched tasks (core/task_beat.hpp). No hardware.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "../core/json.hpp"
#include "../core/link_watch.hpp"
#include "../core/mqtt_tls.hpp"
#include "../core/mqtt_topic.hpp"
#include "../core/pbkdf2.hpp"
#include "../core/sensitive_lock.hpp"
#include "../core/slot_trust.hpp"
#include "../core/task_beat.hpp"

namespace {
int g_failures = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); ++g_failures; } } while (0)

// ---- slot_trust ----
void slot_records() {
  using namespace armor::slots;
  Record r;
  r.sha256 = "ab";
  r.signature = "sig";
  r.ran = true;
  const Record back = read_record(record_json(r));
  CHECK(back.sha256 == "ab" && back.signature == "sig" && back.ran);
  CHECK(read_record("").sha256.empty() && !read_record("not json").ran && !read_record("[1]").ran && !read_record("\"x\"").ran);
  CHECK(read_record("{}").sha256.empty() && read_record("{}").signature.empty() && !read_record("{}").ran);

  const auto accept = [](const std::string&, const std::string&, const std::string&, const std::string&, const std::string&) { return true; };
  const auto reject = [](const std::string&, const std::string&, const std::string&, const std::string&, const std::string&) { return false; };
  Image image;
  Record record;
  CHECK(refusal(image, record, "b", "p", accept) == "slot_empty");
  image.present = true;
  image.project = "other";
  CHECK(refusal(image, record, "b", "p", accept) == "other_program");
  image.project = "p";
  CHECK(refusal(image, record, "b", "p", accept) == "image_invalid");
  image.hash = "h1";
  CHECK(refusal(image, record, "b", "p", accept) == "not_verified");          // no signature came with it
  record.signature = "sig";
  CHECK(refusal(image, record, "b", "p", accept).empty());                    // a good signature
  CHECK(refusal(image, record, "b", "p", reject) == "not_verified");          // a bad one
  record.ran = true;
  record.sha256 = "h2";
  CHECK(refusal(image, record, "b", "p", reject) == "not_verified");          // ran, but other bytes
  record.sha256 = "h1";
  CHECK(refusal(image, record, "b", "p", reject).empty());                    // these bytes ran and were confirmed
  CHECK(refusal(image, record, "b", "p") .empty());                           // the default check is not asked for what ran

  Record before;
  before.sha256 = "h1";
  before.signature = "sig";
  const Record same = confirmed(before, "h1");
  CHECK(same.sha256 == "h1" && same.signature == "sig" && same.ran);          // the same image keeps its signature
  const Record other = confirmed(before, "h2");
  CHECK(other.sha256 == "h2" && other.signature.empty() && other.ran);        // another image does not
}

// ---- mqtt_topic ----
void topics() {
  using namespace armor::mqtt;
  CHECK(!topic_matches("", "a") && !topic_matches("a", ""));
  CHECK(topic_matches("a/b", "a/b") && !topic_matches("a/b", "a/c") && !topic_matches("a/b", "a"));
  CHECK(topic_matches("a/+", "a/b") && !topic_matches("a/+", "a/b/c") && !topic_matches("a/+/c", "a/b"));
  CHECK(topic_matches("a/+/c", "a/b/c") && !topic_matches("a/+/c", "a/b/d"));
  CHECK(topic_matches("#", "a/b/c") && topic_matches("a/#", "a/b/c") && topic_matches("a/#", "a"));   // a/# also matches the parent
  CHECK(!topic_matches("a/#/c", "a/b/c"));                                                           // # only as the last level
  CHECK(!topic_matches("$SYS/x", "a") && topic_matches("$SYS/x", "$SYS/x"));
  CHECK(!topic_matches("#", "$SYS/x") && !topic_matches("+/x", "$SYS/x") && topic_matches("$SYS/#", "$SYS/x"));
  CHECK(!topic_matches("a/b/c", "a/b") && !topic_matches("a/b", "a/b/c"));
  CHECK(!topic_matches("a/b/+", "a/b"));                                                             // a + still needs its level
  CHECK(will_id_is_safe("node-1_a") && !will_id_is_safe("") && !will_id_is_safe(std::string(65, 'a')) && will_id_is_safe(std::string(64, 'a')));
  CHECK(!will_id_is_safe("Node") && !will_id_is_safe("a b") && !will_id_is_safe("a\"b") && !will_id_is_safe("a/b"));
  CHECK(will_topic("n1") == "armor/health/n1" && will_topic("N1").empty());
  CHECK(will_payload("n1") == "{\"node_id\":\"n1\",\"online\":false}" && will_payload("N1").empty());
  CHECK(birth_payload("n1") == "{\"node_id\":\"n1\",\"online\":true}" && birth_payload("").empty());
}

// ---- mqtt_tls ----
std::string pem_with(std::size_t characters, const std::string& tail = "") {
  std::string body;
  while (body.size() < characters) body += "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"[body.size() % 64];
  std::string wrapped;
  for (std::size_t i = 0; i < body.size(); i += 64) wrapped += body.substr(i, 64) + "\n";
  return std::string(armor::mqtt_tls::kBegin) + "\n" + wrapped + tail + std::string(armor::mqtt_tls::kEnd) + "\n";
}

struct Backup { bool enabled = false; std::string uri; };
struct Mqtt { bool enabled = false, tls = false; std::string uri, ca_pem; std::vector<Backup> backup; };
struct Problem { std::string path, code; };
bool has(const std::vector<Problem>& problems, const std::string& path, const std::string& code) {
  for (const Problem& p : problems) if (p.path == path && p.code == code) return true;
  return false;
}

void certificates() {
  using namespace armor::mqtt_tls;
  CHECK(normalize("").empty() && normalize("  \r\n\t ").empty());
  CHECK(normalize("  a\r\nb \n\n") == "a\nb\n");
  CHECK(ca_pem_is_valid(pem_with(256)));
  CHECK(ca_pem_is_valid("\n  " + pem_with(256) + "  \r\n"));                         // spaces and CRLF are normalised
  CHECK(ca_pem_is_valid(pem_with(252)));                                            // a multiple of four
  CHECK(!ca_pem_is_valid(""));
  CHECK(!ca_pem_is_valid(pem_with(kMaxCaPem)));                                     // too big once the lines are counted
  CHECK(!ca_pem_is_valid(std::string("-----BEGIN ") + "PRIVATE" + " KEY-----\n" + pem_with(256).substr(kBegin.size() + 1)));   // not a certificate
  CHECK(!ca_pem_is_valid(std::string(kBegin) + "\n" + std::string(kEnd) + "\n"));                       // nothing between
  CHECK(!ca_pem_is_valid(std::string(kBegin) + std::string(kEnd)));                                     // too short
  CHECK(!ca_pem_is_valid(pem_with(256) + "trailing text\n"));                                           // text after END
  CHECK(!ca_pem_is_valid(pem_with(256, "AB=C\n")));                                                     // data after padding
  CHECK(!ca_pem_is_valid(pem_with(256, "AB*D\n")));                                                     // not Base64
  CHECK(!ca_pem_is_valid(pem_with(255)));                                                               // not a multiple of four
  CHECK(!ca_pem_is_valid(pem_with(100)));                                                               // too few characters
  CHECK(ca_pem_is_valid(pem_with(252, "AB==\n")));                                                      // padding at the end, 256 characters
  CHECK(!ca_pem_is_valid(pem_with(252, "A===\n")));                                                     // three paddings
  std::string glued = pem_with(256);
  glued.erase(kBegin.size(), 1);                                                                        // the BEGIN line must end its line
  CHECK(!ca_pem_is_valid(glued));
  CHECK(uri_is_tls("mqtts://host") && !uri_is_tls("mqtt://host") && !uri_is_tls("") && !uri_is_tls("mqtts:/"));

  std::vector<Problem> problems;
  Mqtt m;
  validate(m, problems);
  CHECK(problems.empty());                                                                              // off: nothing to say
  m.ca_pem = "junk";
  validate(m, problems);
  CHECK(has(problems, "mqtt.ca_pem", "bad_pem"));
  problems.clear();
  m.ca_pem = pem_with(256);
  m.tls = true;
  validate(m, problems);
  CHECK(problems.empty());                                                                              // tls on but the broker is off
  m.enabled = true;
  m.uri = "mqtt://host";
  m.backup = {{true, "mqtt://other"}, {false, "mqtt://off"}, {true, ""}, {true, "mqtts://good"}};
  validate(m, problems);
  CHECK(has(problems, "mqtt.uri", "need_mqtts") && has(problems, "mqtt.backup.0.uri", "need_mqtts"));
  CHECK(problems.size() == 2);                                                                          // a disabled or empty or secure backup says nothing
  problems.clear();
  m.ca_pem.clear();
  m.uri.clear();
  m.backup.clear();
  validate(m, problems);
  CHECK(problems.size() == 1 && has(problems, "mqtt.ca_pem", "required"));
}

// ---- sensitive_lock ----
bool loose(const char* text, const armor::sensitive::Protections& now) {
  armor::json::Value document;
  CHECK(armor::json::parse(text, document));
  return armor::sensitive::loosens(document, now);
}

void locks() {
  using namespace armor::sensitive;
  std::string out;
  CHECK(decode_password("abc", out) && out == "abc");
  CHECK(decode_password("a%20b", out) && out == "a b");
  CHECK(decode_password("%7e%7E", out) && out == "~~");
  CHECK(decode_password("%AF%af" , out) == true && out.size() == 2);                  // bytes outside ASCII may be written escaped
  CHECK(!decode_password("", out) && out.empty());
  CHECK(!decode_password("a%", out) && out.empty());                                   // a cut escape
  CHECK(!decode_password("a%2", out) && !decode_password("%zz", out) && !decode_password("%2z", out) && !decode_password("%z2", out));
  CHECK(!decode_password("%00", out) && out.empty());                                  // never a NUL
  CHECK(!decode_password("a\tb", out) && !decode_password("a\x7F", out) && !decode_password("\xC3\xA9", out));
  CHECK(decode_password(std::string(kLongestPassword, 'p'), out) && out.size() == kLongestPassword);
  CHECK(!decode_password(std::string(kLongestPassword + 1, 'p'), out) && out.empty());
  CHECK(hex_digit('0') == 0 && hex_digit('9') == 9 && hex_digit('a') == 10 && hex_digit('F') == 15 && hex_digit('g') == -1 && hex_digit('G') == -1 && hex_digit('/') == -1);

  CHECK(decide(false, false, "", out) == Verdict::kOpen);
  CHECK(decide(true, false, "x", out) == Verdict::kNeedsHttps);
  CHECK(decide(true, true, "", out) == Verdict::kNeedsPassword);
  CHECK(decide(true, true, "pw", out) == Verdict::kCheckPassword && out == "pw");

  Protections all;
  all.sensitive_lock = all.ota_require_sig = all.control_require_sig = all.battery_require_sig = true;
  const Protections none;
  CHECK(!loose("[]", all));
  CHECK(!loose("{}", all));
  CHECK(loose("{\"security\":{\"sensitive_lock\":false}}", all) && !loose("{\"security\":{\"sensitive_lock\":false}}", none));
  CHECK(loose("{\"security\":{\"ota_require_sig\":false}}", all) && loose("{\"security\":{\"control_require_sig\":false}}", all));
  CHECK(loose("{\"server\":{\"control_require_sig\":false}}", all) && loose("{\"battery\":{\"require_sig\":false}}", all));
  CHECK(!loose("{\"security\":{\"sensitive_lock\":true}}", all));                      // on stays on
  CHECK(!loose("{\"security\":{\"sensitive_lock\":0}}", all) && !loose("{\"security\":\"off\"}", all));
  CHECK(loose("{\"command_key\":\"k\"}", all) && loose("{\"security\":{\"command_key\":\"k\"}}", all));
  CHECK(loose("{\"battery\":{\"command_key\":\"k\"}}", all) && loose("{\"server\":{\"command_key\":\"k\"}}", all));
  Protections lock_only;
  lock_only.sensitive_lock = true;
  CHECK(loose("{\"command_key\":\"k\"}", lock_only));
  Protections no_lock = all;
  no_lock.sensitive_lock = false;
  CHECK(!loose("{\"command_key\":\"k\"}", no_lock));                                    // with the lock off the key may be replaced
  CHECK(!loose("{\"security\":{\"other\":1},\"battery\":5,\"server\":null}", all));
}

// ---- link_watch ----
void watches() {
  using namespace armor::linkwatch;
  CHECK(round_answered(0, 0) && round_answered(1, 3) && !round_answered(0, 3));
  Watch w(0);
  CHECK(w.limit() == 1);
  w.set_limit(100);
  CHECK(w.limit() == kMaxBadRounds);
  w.set_limit(5);
  CHECK(w.limit() == 5);

  Watch never(2);                                                                       // a gateway that never answers a ping
  CHECK(never.round(false) == Verdict::kSuspect && never.bad_rounds() == 1);
  CHECK(never.round(false) == Verdict::kReconnect && !never.stood_down());              // one fresh association is tried
  CHECK(never.round(false) == Verdict::kSuspect && never.round(false) == Verdict::kSuspect && never.stood_down());   // then it stands down
  CHECK(never.round(true) == Verdict::kHealthy && !never.stood_down() && never.gateway_answers_pings());
  Watch real(2);                                                                        // one that answered before: silence is an outage
  CHECK(real.round(true) == Verdict::kHealthy);
  CHECK(real.round(false) == Verdict::kSuspect && real.round(false) == Verdict::kReconnect);
  CHECK(real.round(false) == Verdict::kSuspect && real.round(false) == Verdict::kReconnect);   // each time, a reconnect
  CHECK(real.idle() == Verdict::kHealthy && real.bad_rounds() == 0 && !real.gateway_answers_pings() && !real.stood_down());

  BackupReturn back(100);
  const auto up = [] { return true; };
  const auto down = [] { return false; };
  CHECK(back.connected_round(0, 20, up) == BackStep::kStay && back.rounds() == 0);       // on the first broker
  CHECK(back.connected_round(1, 20, up) == BackStep::kStay && back.rounds() == 1);
  CHECK(back.connected_round(1, 20, up) == BackStep::kStay && back.connected_round(1, 20, up) == BackStep::kStay && back.connected_round(1, 20, up) == BackStep::kStay);
  CHECK(back.connected_round(1, 20, down) == BackStep::kFirstStillDown && back.rounds() == 0);      // the fifth round has come
  for (int i = 0; i < 4; ++i) back.connected_round(2, 20, up);
  CHECK(back.connected_round(2, 20, up) == BackStep::kGoBack);
  back.connected_round(1, 20, up);
  back.reset();
  CHECK(back.rounds() == 0);
  BackupReturn fast(0);                                                                  // a period of zero is one second
  CHECK(fast.connected_round(1, 0, up) == BackStep::kGoBack);

  SignalSettings on;
  on.enabled = true;
  SignalWatch off;
  CHECK(off.observe(0, true, -90, false) == SignalAction::kNone);                        // disabled
  SignalWatch s(on);
  CHECK(s.observe(0, false, -90, false) == SignalAction::kNone);                         // not associated
  CHECK(s.observe(1, true, 0, false) == SignalAction::kNone);                            // no reading
  CHECK(s.observe(2, true, -60, false) == SignalAction::kNone);                          // a good signal starts the good time
  CHECK(s.observe(2 + kGoodSignalResetSeconds, true, -60, false) == SignalAction::kNone);
  const std::uint64_t t0 = 10000;
  CHECK(s.observe(t0, true, -90, true) == SignalAction::kNone);                          // held: nothing counted
  CHECK(s.observe(t0 + 1, true, -90, false) == SignalAction::kNone);                     // the weak time starts
  CHECK(s.observe(t0 + 60, true, -90, false) == SignalAction::kNone);                    // not long enough
  CHECK(s.observe(t0 + 1 + 5 * 60, true, -90, false) == SignalAction::kReassociate);    // the gentle step first
  CHECK(s.next_pause_seconds() == 2 * kFirstRoamPauseSeconds);
  CHECK(s.observe(t0 + 2 + 5 * 60, true, -90, false) == SignalAction::kNone);            // paused
  const std::uint64_t t1 = t0 + 1 + 5 * 60 + kFirstRoamPauseSeconds;
  CHECK(s.observe(t1, true, -90, false) == SignalAction::kRestartRadio);                 // still weak after the pause, without a break: the radio
  std::uint64_t t = t1;
  for (int i = 0; i < 12; ++i) {                                                         // the pause doubles up to its top
    t += kMaxRoamPauseSeconds;
    s.observe(t, true, -90, false);
    t += 5 * 60;
    s.observe(t, true, -90, false);
  }
  CHECK(s.next_pause_seconds() == kMaxRoamPauseSeconds);
  CHECK(s.observe(t + 10, true, -50, false) == SignalAction::kNone);                     // the signal came back
  CHECK(s.observe(t + 20 + kGoodSignalResetSeconds, true, -50, false) == SignalAction::kNone);
  CHECK(s.next_pause_seconds() == kFirstRoamPauseSeconds);                               // a long good time resets the pause
}

// ---- task_beat: when a watched task counts as stuck and what excuses it ----
void task_beat_rules() {
  using namespace armor::taskbeat;
  constexpr std::uint64_t kMinute = 60ull * 1000ull;
  CHECK(!is_stuck(10 * kMinute, 10 * kMinute, 0, kLimitMs));                // it just beat
  CHECK(!is_stuck(10 * kMinute + kLimitMs, 10 * kMinute, 0, kLimitMs));     // exactly at the limit is not over it
  CHECK(is_stuck(10 * kMinute + kLimitMs + 1, 10 * kMinute, 0, kLimitMs));
  CHECK(!is_stuck(5, 10, 0, 1));                                            // a beat from the future (a clock that went back) is not a stuck task
  CHECK(!is_stuck(100 * kMinute, 1 * kMinute, 99 * kMinute, kLimitMs));     // the excused time does not count
  CHECK(is_stuck(99 * kMinute + kLimitMs + 1, 1 * kMinute, 99 * kMinute, kLimitMs));
  CHECK(!is_stuck(30 * kMinute, 1 * kMinute, 30 * kMinute, kLimitMs));      // excused right now

  Excuses none;
  CHECK(!excused(none, kStartGraceMs) && excused(none, kStartGraceMs - 1) && excused(none, 0));   // the first minutes of a run
  for (int which = 0; which < 4; ++which) {
    Excuses e;
    if (which == 0) e.battery_busy = true;
    if (which == 1) e.writing_firmware = true;
    if (which == 2) e.not_working = true;
    if (which == 3) e.restart_pending = true;
    CHECK(excused(e, 10 * kMinute));
  }

  Board board;
  const int a = board.add("port1", 1000);
  const int b = board.add("port2", 1000);
  CHECK(a == 0 && b == 1 && board.size() == 2);
  CHECK(board.add("port1", 5000) == a && board.size() == 2 && board.last(a) == 5000);   // the same name is the same task
  CHECK(board.add("", 0) == -1 && board.add(nullptr, 0) == -1);
  CHECK(board.stuck(1000 + kLimitMs, 0).empty());
  board.beat(a, 2000);
  const std::vector<std::string> stuck = board.stuck(1000 + kLimitMs + 1, 0);
  CHECK(stuck.size() == 1 && stuck[0] == "port2");                                       // port1 beat later
  board.beat(b, 1000 + kLimitMs + 1);
  CHECK(board.stuck(1000 + kLimitMs + 1, 0).empty());
  board.beat(-1, 5);
  board.beat(99, 5);                                                                     // an index that is nobody's changes nothing
  CHECK(board.last(-1) == 0 && board.last(99) == 0);
  board.remove(b);                                                                       // a task that ended on purpose is not waited for, and one that starts again is
  CHECK(board.stuck(10 * kLimitMs, 0).size() == 1);
  CHECK(board.add("port2", 10 * kLimitMs) == b);
  CHECK(board.stuck(10 * kLimitMs, 0).size() == 1);
  CHECK(board.stuck(10 * kLimitMs, 10 * kLimitMs).empty());                              // the excuse

  Board full;
  for (std::size_t i = 0; i < kMaxWatched; ++i) CHECK(full.add(("task" + std::to_string(i)).c_str(), 0) == static_cast<int>(i));
  CHECK(full.add("one-too-many", 0) == -1 && full.size() == kMaxWatched);
  Board longer;
  CHECK(longer.add("a-name-that-is-longer-than-the-slot-holds", 0) == 0);
  CHECK(longer.add("a-name-that-is-longer-than-the-slot-holds", 7) == 0 && longer.size() == 1);   // cut the same way both times
  const std::vector<std::string> names = longer.stuck(10 * kLimitMs, 0);
  CHECK(names.size() == 1 && names[0].size() == kNameBytes - 1);

  Excuse excuse;
  Board watched;
  const int id = watched.add("port1", 0);
  CHECK(excuse.until_ms() == 0);
  for (std::uint64_t now = 0; now <= 120 * kMinute; now += 2000) {                       // a battery operation of two hours: no beats, nothing judged
    excuse.look(true, now);
    CHECK(watched.stuck(now, excuse.until_ms()).empty());
  }
  const std::uint64_t ended = 120 * kMinute;                                             // it ends and the task does not come back: judged after a whole limit from the end
  CHECK(watched.stuck(ended + kLimitMs, excuse.until_ms()).empty());
  excuse.look(false, ended + 2000);
  CHECK(excuse.until_ms() == ended);
  CHECK(watched.stuck(ended + kLimitMs + 1, excuse.until_ms()).size() == 1);
  watched.beat(id, ended + 1000);
  CHECK(watched.stuck(ended + kLimitMs + 1, excuse.until_ms()).empty());
}

// ---- pbkdf2: the key of the settings copy and the stored form of the PIN, against values made by an independent implementation ----
std::string derive(const std::string& secret, const std::string& salt, std::uint32_t iterations) {
  return armor::hash::to_hex(armor::hash::pbkdf2_block(secret, reinterpret_cast<const std::uint8_t*>(salt.data()), salt.size(), iterations));
}
void pbkdf2_vectors() {
  CHECK(derive("password", "salt", 1) == "120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b");
  CHECK(derive("password", "salt", 2) == "ae4d0c95af6b46d32d0adff928f06dd02a303f8ef3c251dfd6e2d85a95474c43");
  CHECK(derive("password", "salt", 4096) == "c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a");
  CHECK(derive("passphrase of ten", "NaCl", 3) == "a8ec1e3e4d5960ac096efbf4654c6db5d08b1aa68775f3555bf9ea3fea97c813");
  CHECK(derive("", "salt", 2) == "62384466264daadc4144018c6bd864648272b34da8980d31521ffcce92ae003b");   // an empty secret still gives a key
  CHECK(derive(std::string(100, 'k'), std::string("\x00\x01\x02\xff", 4), 3) == "e5d6df3d1766805c854fbab4f074bfdc5cf5c9179aa743869e756294eb119b8d");   // a secret longer than the block, a salt with zero and high bytes
  CHECK(derive("password", "salt", 0) == derive("password", "salt", 1));                                  // no round is one round, never an empty key
  CHECK(derive("password", "salt", 5) != derive("password", "salt", 6) && derive("password", "salt", 5) != derive("passworD", "salt", 5) && derive("password", "salt", 5) != derive("password", "Salt", 5));
}

// ---- task_beat: when a silent task is found, and what excuses the node ----
void task_beats() {
  using namespace armor::taskbeat;
  CHECK(!is_stuck(kLimitMs, 0, 0, kLimitMs) && is_stuck(kLimitMs + 1, 0, 0, kLimitMs));                  // the limit itself is still allowed
  CHECK(!is_stuck(0, 0, 0, kLimitMs) && !is_stuck(5, 10, 0, kLimitMs));                                    // a clock that has not moved, or a beat that is in the future, never finds a task
  CHECK(!is_stuck(kLimitMs + 100, 0, 200, kLimitMs) && is_stuck(kLimitMs + 201, 0, 200, kLimitMs));        // the time that was excused does not count
  CHECK(is_stuck(kLimitMs + 101, 100, 50, kLimitMs) && !is_stuck(kLimitMs + 100, 100, 50, kLimitMs));      // the later of the last beat and the excuse is the start

  Excuses none;
  CHECK(!excused(none, kStartGraceMs) && excused(none, kStartGraceMs - 1) && excused(none, 0));            // the first minutes of a run are excused
  Excuses e = none;
  e.battery_busy = true;
  CHECK(excused(e, kStartGraceMs * 2));
  e = none;
  e.writing_firmware = true;
  CHECK(excused(e, kStartGraceMs * 2));
  e = none;
  e.not_working = true;
  CHECK(excused(e, kStartGraceMs * 2));
  e = none;
  e.restart_pending = true;
  CHECK(excused(e, kStartGraceMs * 2));

  Excuse excuse;
  CHECK(excuse.until_ms() == 0);
  excuse.look(false, 500);
  CHECK(excuse.until_ms() == 0);
  excuse.look(true, 700);
  excuse.look(false, 900);
  CHECK(excuse.until_ms() == 700);                                                                        // it moves only while the node is excused
  excuse.look(true, 1200);
  CHECK(excuse.until_ms() == 1200);

  Board board;
  CHECK(board.size() == 0 && board.add(nullptr, 1) == -1 && board.add("", 1) == -1 && board.size() == 0);
  const int a = board.add("ports", 1000);
  const int b = board.add("radar", 2000);
  CHECK(a == 0 && b == 1 && board.size() == 2 && board.add("ports", 3000) == a && board.size() == 2);     // the same name is the same task
  CHECK(board.last(a) == 3000 && board.last(b) == 2000 && board.last(-1) == 0 && board.last(static_cast<int>(kMaxWatched)) == 0);
  board.beat(-1, 5);
  board.beat(static_cast<int>(kMaxWatched), 5);                                                           // an index out of range is ignored
  CHECK(board.last(a) == 3000);
  CHECK(board.stuck(2000 + kLimitMs, 0).empty());
  std::vector<std::string> stuck = board.stuck(2000 + kLimitMs + 1, 0);
  CHECK(stuck.size() == 1 && stuck[0] == "radar");                                                         // radar beat last at 2000
  board.beat(b, 3000 + kLimitMs);
  stuck = board.stuck(3000 + kLimitMs + 1, 0);
  CHECK(stuck.size() == 1 && stuck[0] == "ports");                                                         // now it is the other one that is silent
  stuck = board.stuck(10 * kLimitMs, 0);
  CHECK(stuck.size() == 2 && stuck[0] == "ports" && stuck[1] == "radar");
  CHECK(board.stuck(10 * kLimitMs, 10 * kLimitMs).empty());                                                // all of it excused
  CHECK(board.stuck(10 * kLimitMs, 0, 20 * kLimitMs).empty());                                             // a longer limit given by the caller
  board.remove(a);
  stuck = board.stuck(10 * kLimitMs, 0);
  CHECK(stuck.size() == 1 && stuck[0] == "radar");                                                         // a task that ended on purpose is not waited for
  board.remove(-1);
  CHECK(board.add("ports", 10 * kLimitMs) == a && board.stuck(10 * kLimitMs, 0).size() == 1);              // started again, it is watched again
  // a name is kept to 15 characters: two names that agree in them are one task
  Board names;
  CHECK(names.add("abcdefghijklmnop", 1) == 0 && names.add("abcdefghijklmnoX", 1) == 0 && names.size() == 1);
  CHECK(names.stuck(5 * kLimitMs, 0).size() == 1 && names.stuck(5 * kLimitMs, 0)[0] == "abcdefghijklmno");
  // the board holds kMaxWatched tasks and then refuses
  Board full;
  for (std::size_t i = 0; i < kMaxWatched; ++i) CHECK(full.add(("t" + std::to_string(i)).c_str(), 1) == static_cast<int>(i));
  CHECK(full.add("one more", 1) == -1 && full.size() == kMaxWatched && full.add("t3", 2) == 3);
}
}  // namespace

int main() {
  task_beat_rules();
  slot_records();
  topics();
  certificates();
  locks();
  watches();
  pbkdf2_vectors();
  task_beats();
  std::printf(g_failures == 0 ? "small edges: all checks passed\n" : "small edges: %d checks failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
