// ARMOR-NODE-HMI - host tests of the panel's settings: the defaults, the link to the server, the screen, the voice and the stored document.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include <string>

#include "../core/hmi_config.hpp"
#include "check.hpp"

using namespace armor;

static config::Settings valid_settings() {
  config::Settings s = config::default_settings("a1b2c3");
  s.sta.enabled = true;
  s.sta.ssid = "casa";
  s.sta.password = "una-clave-larga";
  return s;
}
static bool has(const config::Problems& problems, const std::string& path, const std::string& code) {
  for (const config::Problem& p : problems) if (p.path == path && p.code == code) return true;
  return false;
}

static void test_defaults() {
  const config::Settings s = config::default_settings("a1b2c3");
  CHECK(s.node_id == "hmi-a1b2c3" && s.node_name == s.node_id);
  CHECK(!s.server.enabled && s.server.port == 18080 && s.server.poll_s == 3);
  CHECK(s.display.brightness == 80 && s.display.sleep_s == 300);
  CHECK(s.audio.volume == 60 && !s.voice.enabled && s.voice.wake_name == "armor");
  CHECK(s.audio.mic_silent_level == 3 && s.audio.mic_loud_level == 90);   // the limits of the microphone test of the screen
  CHECK(s.audio.critical_min_volume == 40 && s.audio.siren_repeat_s == 30 && s.audio.siren_max_repeats == 10);   // an alarm is heard and repeated unless the owner says otherwise
  CHECK(s.uplink == config::Uplink::kEthernet);   // this board has a cable port
  config::Settings radio_only = s;
  radio_only.uplink = config::Uplink::kWifi;
  CHECK(has(config::validate(radio_only), "sta.enabled", "required"));   // Wi-Fi with no network is not a way in
  CHECK(config::validate(valid_settings()).empty());
  CHECK(std::string(s.ap.ssid) == "ARMOR-NODE-HMI");
}

static void test_server_link() {
  config::Settings s = valid_settings();
  s.server.enabled = true;
  CHECK(has(config::validate(s), "server.host", "required") && has(config::validate(s), "server.user", "required") && has(config::validate(s), "server.password", "required"));
  s.server.host = "192.168.0.180";
  s.server.user = "panel-salon";
  s.server.password = "una-clave-larga";
  CHECK(config::validate(s).empty());
  s.server.host = "no valid host";
  CHECK(has(config::validate(s), "server.host", "invalid"));
  s.server.host = "armor-project.duckdns.org";
  CHECK(config::validate(s).empty());
  // https is always checked: the fingerprint of the server's certificate is fixed at set-up (64 hex digits) and only makes sense with TLS
  s.server.cert_sha256 = "abcd";
  CHECK(has(config::validate(s), "server.cert_sha256", "invalid") || has(config::validate(s), "server.cert_sha256", "needs_tls"));
  s.server.cert_sha256 = std::string(64, 'a');
  CHECK(has(config::validate(s), "server.cert_sha256", "needs_tls"));
  s.server.tls = true;
  CHECK(config::validate(s).empty());
  // a pinned certificate: a PEM, and only with TLS
  s.server.cert_sha256.clear();
  s.server.cert_pem = "not a certificate";
  CHECK(has(config::validate(s), "server.cert_pem", "invalid"));
  s.server.cert_pem = "-----BEGIN CERTIFICATE-----\nMIIB\n-----END CERTIFICATE-----\n";
  CHECK(config::validate(s).empty());
  s.server.tls = false;
  CHECK(has(config::validate(s), "server.cert_pem", "needs_tls"));
  s.server.tls = true;
  s.server.cert_pem.clear();
  // a disabled link asks for nothing
  config::Settings off = valid_settings();
  off.server.host = "???";
  CHECK(config::validate(off).empty());
}

static void test_screen_audio_voice() {
  config::Settings s = valid_settings();
  s.display.night_from = 8; s.display.night_to = 8; s.display.night_brightness = 10;
  CHECK(has(config::validate(s), "display.night_to", "conflict"));
  s.display.night_brightness = s.display.brightness;
  CHECK(config::validate(s).empty());
  s.voice.enabled = true;
  CHECK(has(config::validate(s), "voice.url", "required"));
  for (const char* bad : {"192.168.0.180:18090", "ftp://x", "http://user@host", "http://host/path", "http://host:0", "http://host:99999", "http://"}) { s.voice.url = bad; CHECK(has(config::validate(s), "voice.url", "invalid")); }
  for (const char* good : {"http://192.168.0.180:18090", "https://voice.local", "http://voice.local/"}) { s.voice.url = good; CHECK(config::validate(s).empty()); }
  s.voice.wake_name = "";
  CHECK(has(config::validate(s), "voice.wake_name", "required"));
  // the siren: its least volume and its repeats are kept and checked
  config::Settings siren = valid_settings();
  siren.audio.critical_min_volume = 55; siren.audio.siren_repeat_s = 90; siren.audio.siren_max_repeats = 4;
  CHECK(config::validate(siren).empty());
  config::Settings back;
  config::Problems problems;
  CHECK(config::load(config::to_json(siren, true), valid_settings(), back, problems) && back.audio.critical_min_volume == 55 && back.audio.siren_repeat_s == 90 && back.audio.siren_max_repeats == 4);
  siren.audio.siren_repeat_s = 5;
  CHECK(has(config::validate(siren), "audio.siren_repeat_s", "range"));
  siren.audio.siren_repeat_s = 30; siren.audio.siren_max_repeats = 0; siren.audio.critical_min_volume = 101;
  CHECK(has(config::validate(siren), "audio.siren_max_repeats", "range") && has(config::validate(siren), "audio.critical_min_volume", "range"));
  // the limits of the microphone test: kept, and checked
  config::Settings mic = valid_settings();
  mic.audio.mic_silent_level = 10; mic.audio.mic_loud_level = 70;
  CHECK(config::validate(mic).empty());
  CHECK(config::load(config::to_json(mic, true), valid_settings(), back, problems) && back.audio.mic_silent_level == 10 && back.audio.mic_loud_level == 70);
  mic.audio.mic_silent_level = 31; mic.audio.mic_loud_level = 49;
  CHECK(has(config::validate(mic), "audio.mic_silent_level", "range") && has(config::validate(mic), "audio.mic_loud_level", "range"));
  problems.clear();
  CHECK(!config::load("{\"audio\":{\"mic_loud_level\":101}}", valid_settings(), back, problems) && has(problems, "audio.mic_loud_level", "range"));
}

static void test_document() {
  config::Settings base = valid_settings();
  config::Settings out;
  config::Problems problems;
  CHECK(config::load("{\"server\":{\"enabled\":true,\"host\":\"10.0.0.2\",\"user\":\"p\",\"password\":\"clave-larga-1\"},\"display\":{\"brightness\":40,\"sleep_s\":0},\"audio\":{\"volume\":10},\"voice\":{\"enabled\":false}}", base, out, problems));
  CHECK(out.server.enabled && out.server.host == "10.0.0.2" && out.server.password == "clave-larga-1" && out.display.brightness == 40 && out.display.sleep_s == 0 && out.audio.volume == 10);
  // out of range and wrong types are reported, and nothing is applied
  problems.clear();
  CHECK(!config::load("{\"display\":{\"brightness\":2}}", base, out, problems) && has(problems, "display.brightness", "range"));
  problems.clear();
  CHECK(!config::load("{\"audio\":{\"volume\":101}}", base, out, problems) && has(problems, "audio.volume", "range"));
  problems.clear();
  CHECK(config::load("{\"audio\":{\"min_severity\":\"critical\"}}", base, out, problems) && out.audio.min_severity == config::AlarmFloor::kCritical);
  problems.clear();
  // the tone of the alarms of each origin: by severity until chosen; one origin at a time; written and read back; a name that is not a tone, or not an object, is refused
  CHECK(out.audio.tone_by_source[0] == hmi::ToneChoice::kAuto && out.audio.tone_by_source[5] == hmi::ToneChoice::kAuto);
  problems.clear();
  CHECK(config::load("{\"audio\":{\"tone_by_source\":{\"device\":\"siren\",\"network\":\"off\"}}}", base, out, problems) && out.audio.tone_by_source[0] == hmi::ToneChoice::kSiren && out.audio.tone_by_source[3] == hmi::ToneChoice::kOff && out.audio.tone_by_source[1] == hmi::ToneChoice::kAuto);
  {
    config::Settings tuned = out;
    config::Settings again;
    config::Problems again_problems;
    CHECK(config::load(config::to_json(tuned, true), valid_settings(), again, again_problems) && again.audio.tone_by_source == tuned.audio.tone_by_source);
  }
  problems.clear();
  CHECK(!config::load("{\"audio\":{\"tone_by_source\":{\"solar\":\"loud\"}}}", base, out, problems) && has(problems, "audio.tone_by_source.solar", "invalid"));
  problems.clear();
  CHECK(!config::load("{\"audio\":{\"tone_by_source\":\"siren\"}}", base, out, problems) && has(problems, "audio.tone_by_source", "invalid"));
  problems.clear();
  // the audio the server makes (the alarm said out loud, a sound of its own): chosen per origin, never on its own; the size limit is a setting with a range
  CHECK(config::load("{\"audio\":{\"tone_by_source\":{\"electrical\":\"spoken\",\"solar\":\"custom\"},\"clip_max_bytes\":100000}}", base, out, problems) && out.audio.tone_by_source[2] == hmi::ToneChoice::kSpoken && out.audio.tone_by_source[1] == hmi::ToneChoice::kCustom && out.audio.clip_max_bytes == 100000);
  {
    config::Settings again;
    config::Problems again_problems;
    CHECK(config::load(config::to_json(out, true), valid_settings(), again, again_problems) && again.audio.tone_by_source == out.audio.tone_by_source && again.audio.clip_max_bytes == 100000);
  }
  problems.clear();
  CHECK(!config::load("{\"audio\":{\"clip_max_bytes\":3199}}", base, out, problems) && has(problems, "audio.clip_max_bytes", "range"));
  problems.clear();
  CHECK(!config::load("{\"audio\":{\"clip_max_bytes\":262145}}", base, out, problems) && has(problems, "audio.clip_max_bytes", "range"));
  problems.clear();
  CHECK(config::Settings{}.audio.clip_max_bytes == 200000 && config::Settings{}.audio.tone_by_source[2] == hmi::ToneChoice::kAuto);   // nothing is fetched until an origin is set to it
  problems.clear();  CHECK(config::load("{\"audio\":{\"critical_min_volume\":0,\"siren_repeat_s\":0,\"siren_max_repeats\":3}}", base, out, problems) && out.audio.critical_min_volume == 0 && out.audio.siren_repeat_s == 0 && out.audio.siren_max_repeats == 3);
  problems.clear();
  CHECK(config::load("{\"audio\":{\"siren_repeat_s\":600,\"siren_max_repeats\":100}}", base, out, problems) && out.audio.siren_repeat_s == 600 && out.audio.siren_max_repeats == 100);
  problems.clear();
  CHECK(!config::load("{\"audio\":{\"critical_min_volume\":101}}", base, out, problems) && has(problems, "audio.critical_min_volume", "range"));
  problems.clear();
  CHECK(!config::load("{\"audio\":{\"siren_repeat_s\":9}}", base, out, problems) && has(problems, "audio.siren_repeat_s", "range"));   // neither none nor a period a siren can keep
  problems.clear();
  CHECK(!config::load("{\"audio\":{\"siren_repeat_s\":601}}", base, out, problems) && has(problems, "audio.siren_repeat_s", "range"));
  problems.clear();
  CHECK(!config::load("{\"audio\":{\"siren_max_repeats\":0}}", base, out, problems) && has(problems, "audio.siren_max_repeats", "range"));
  problems.clear();
  CHECK(!config::load("{\"audio\":{\"siren_max_repeats\":101}}", base, out, problems) && has(problems, "audio.siren_max_repeats", "range"));
  problems.clear();
  CHECK(config::load("{\"web\":{\"admin_sources\":\"192.168.1.0/24, 10.66.0.0/24\"}}", base, out, problems) && out.admin_sources == "192.168.1.0/24, 10.66.0.0/24");
  problems.clear();
  CHECK(!config::load("{\"web\":{\"admin_sources\":\"not a network\"}}", base, out, problems) && has(problems, "web.admin_sources", "invalid"));
  problems.clear();
  CHECK(config::load("{}", base, out, problems) && out.admin_sources.empty());
  problems.clear();
  CHECK(!config::load("{\"audio\":{\"min_severity\":\"loud\"}}", base, out, problems) && has(problems, "audio.min_severity", "invalid"));
  problems.clear();
  CHECK(!config::load("{\"server\":{\"port\":\"x\"}}", base, out, problems) && has(problems, "server.port", "invalid"));
  problems.clear();
  CHECK(!config::load("not json", base, out, problems));
  problems.clear();
  CHECK(config::load("{\"system\":{\"auto_restart_hours\":12}}", base, out, problems) && out.auto_restart_hours == 12);
  problems.clear();
  CHECK(!config::load("{\"system\":{\"auto_restart_hours\":5}}", base, out, problems) && has(problems, "system.auto_restart_hours", "invalid"));
  problems.clear();
  CHECK(base.login_limit_per_minute == 30);                                                                                    // as the node has always behaved
  CHECK(config::load("{\"system\":{\"login_limit_per_minute\":0}}", base, out, problems) && out.login_limit_per_minute == 0);   // no global limit
  problems.clear();
  CHECK(!config::load("{\"system\":{\"login_limit_per_minute\":121}}", base, out, problems) && has(problems, "system.login_limit_per_minute", "range"));
  problems.clear();
  { config::Settings zero = base; zero.login_limit_per_minute = 0; config::Settings back; CHECK(config::load(config::to_json(zero, true), base, back, problems) && back.login_limit_per_minute == 0); }
  // the rescue network of a wrong fixed address: on and 300 s until the settings say otherwise, read, written and refused out of range; a document without it keeps it
  problems.clear();
  CHECK(base.gateway_rescue && base.gateway_rescue_after_s == 300);
  CHECK(config::load("{\"system\":{\"gateway_rescue\":false,\"gateway_rescue_after_s\":600}}", base, out, problems) && !out.gateway_rescue && out.gateway_rescue_after_s == 600);
  CHECK(config::to_json(out, true).find("\"gateway_rescue\":false,\"gateway_rescue_after_s\":600") != std::string::npos);
  { config::Settings kept; problems.clear(); CHECK(config::load("{\"system\":{\"auto_restart_hours\":0}}", out, kept, problems) && !kept.gateway_rescue && kept.gateway_rescue_after_s == 600); }
  problems.clear();
  CHECK(!config::load("{\"system\":{\"gateway_rescue_after_s\":119}}", base, out, problems) && has(problems, "system.gateway_rescue_after_s", "range"));
  problems.clear();
  // the watchdog over the drawing task: on and 30 s until the settings say otherwise, read, written and refused out of range
  problems.clear();
  CHECK(base.watchdog_guard && base.watchdog_s == 30);
  { config::Settings off; problems.clear(); CHECK(config::load("{\"system\":{\"watchdog_guard\":false}}", base, off, problems) && !off.watchdog_guard && config::to_json(off, true).find("\"watchdog_guard\":false") != std::string::npos); }   // it can still be turned off
  problems.clear();
  CHECK(config::load("{\"system\":{\"watchdog_guard\":true,\"watchdog_s\":45}}", base, out, problems) && out.watchdog_guard && out.watchdog_s == 45);
  CHECK(config::to_json(out, true).find("\"watchdog_guard\":true,\"watchdog_s\":45") != std::string::npos);
  { config::Settings kept; problems.clear(); CHECK(config::load("{\"system\":{\"auto_restart_hours\":0}}", out, kept, problems) && kept.watchdog_guard && kept.watchdog_s == 45); }   // a document without it keeps what was there
  problems.clear();
  CHECK(!config::load("{\"system\":{\"watchdog_s\":9}}", base, out, problems) && has(problems, "system.watchdog_s", "range"));
  problems.clear();
  CHECK(!config::load("{\"system\":{\"watchdog_s\":121}}", base, out, problems) && has(problems, "system.watchdog_s", "range"));
  problems.clear();
  // sealing the stored secrets is a setting: on until it says otherwise, read from "security", refused when it is not a flag, and written back
  problems.clear();
  CHECK(base.seal_secrets && base.sensitive_lock && base.ota_require_sig);
  CHECK(!config::load("{\"security\":{\"seal_secrets\":\"yes\"}}", base, out, problems) && has(problems, "security.seal_secrets", "invalid"));
  problems.clear();
  CHECK(config::load("{\"security\":{\"seal_secrets\":true}}", base, out, problems) && out.seal_secrets);
  { config::Settings on = out; config::Settings back; problems.clear(); CHECK(config::to_json(on, true).find("\"security\":{\"seal_secrets\":true,\"ota_invalidate_rejected\":false,\"control_require_sig\":true,\"ota_require_sig\":true,\"sensitive_lock\":true,\"command_key\":\"\"}") != std::string::npos && config::load(config::to_json(on, true), base, back, problems) && back.seal_secrets); }
  // a password never leaves: the panel's copy says only that there is one
  config::Settings with_secret = base;
  with_secret.server.password = "secreto-secreto";
  const std::string panel = config::to_json(with_secret, false), flash = config::to_json(with_secret, true);
  CHECK(panel.find("secreto") == std::string::npos && panel.find("\"password_set\":true") != std::string::npos);
  CHECK(flash.find("secreto-secreto") != std::string::npos);
  // a section without a password keeps the stored one; "_clear" erases it
  problems.clear();
  CHECK(config::load("{\"server\":{\"user\":\"other\"}}", with_secret, out, problems) && out.server.password == "secreto-secreto");
  problems.clear();
  CHECK(config::load("{\"server\":{\"host\":\"" + with_secret.server.host + "\"}}", with_secret, out, problems) && out.server.password == "secreto-secreto");   // the same host keeps it
  problems.clear();
  CHECK(config::load("{\"server\":{\"host\":\"10.0.0.9\"}}", with_secret, out, problems) && out.server.password.empty());   // another host does not receive it
  problems.clear();
  CHECK(config::load("{\"server\":{\"password_clear\":true}}", with_secret, out, problems) && out.server.password.empty());
  // what is stored is read back as it was
  problems.clear();
  config::Settings round;
  CHECK(config::load(flash, config::default_settings("000000"), round, problems) && round.server.password == "secreto-secreto" && round.sta.ssid == "casa");
}

// Settings kept by another version of the firmware are read as far as they can be: what this version does not know is ignored and what it cannot accept falls back alone.
static void test_stored_settings_after_an_update() {
  const config::Settings base = valid_settings();
  config::Settings out;
  config::Problems dropped;
  CHECK(config::load_stored(R"({"node":{"name":"kept"},"future":{"a":[1,2]},"ap":{"channel":99},"ui":{"language":5},"time":{"zone":"Europe/Madrid"},"mqtt":{"heartbeat_s":99999}})", base, out, dropped));
  CHECK(out.node_name == "kept" && out.time.zone == "Europe/Madrid");
  CHECK(out.ap.channel == base.ap.channel && out.language == base.language && out.mqtt.heartbeat_s == base.mqtt.heartbeat_s && dropped.size() == 3);
  CHECK(config::load_stored(config::to_json(base, true), base, out, dropped) && dropped.empty());
  CHECK(!config::load_stored("{broken", base, out, dropped));
}

// The question to the server's store of firmware packages: off by default, kept with the settings, the token sealed away from the panel and never written back to it.
static void test_firmware_store_settings() {
  const config::Settings base = valid_settings();
  CHECK(!base.firmware_store.check && base.firmware_store.url.empty() && base.firmware_store.token.empty());
  const std::string panel_before = config::to_json(base, false);
  CHECK(panel_before.find("\"firmware_store\":{\"check\":false,\"url\":\"\",\"token_set\":false}") != std::string::npos);
  config::Settings out;
  config::Problems problems;
  const std::string token = "abcdefghij0123456789ABCDEF";
  CHECK(config::load("{\"firmware_store\":{\"check\":true,\"url\":\"https://armor.example.org:8443\",\"token\":\"" + token + "\"}}", base, out, problems) && problems.empty());
  CHECK(out.firmware_store.check && out.firmware_store.url == "https://armor.example.org:8443" && out.firmware_store.token == token);
  // what is stored comes back the same, with the token; what the panel gets says only that a token is set
  config::Settings back;
  CHECK(config::load(config::to_json(out, true), base, back, problems) && back.firmware_store.check && back.firmware_store.token == token && back.firmware_store.url == out.firmware_store.url);
  const std::string panel = config::to_json(out, false);
  CHECK(panel.find(token) == std::string::npos && panel.find("\"token_set\":true") != std::string::npos);
  // a document that does not mention the token keeps it; the switch alone changes only the switch
  config::Settings kept;
  CHECK(config::load("{\"firmware_store\":{\"check\":false}}", out, kept, problems) && !kept.firmware_store.check && kept.firmware_store.token == token && kept.firmware_store.url == out.firmware_store.url);
  auto flagged = [](const config::Problems& list, const char* path, const char* code) {
    for (const config::Problem& p : list) if (p.path == path && p.code == code) return true;
    return false;
  };
  problems.clear();
  CHECK(!config::load(R"({"firmware_store":{"check":true}})", base, out, problems) && flagged(problems, "firmware_store.url", "required"));
  problems.clear();
  CHECK(!config::load(R"({"firmware_store":{"url":"http://armor.example.org"}})", base, out, problems) && flagged(problems, "firmware_store.url", "invalid"));
  problems.clear();
  CHECK(!config::load(R"({"firmware_store":{"token":"short"}})", base, out, problems) && flagged(problems, "firmware_store.token", "invalid"));
  problems.clear();
  CHECK(!config::load(R"({"firmware_store":{"check":"yes"}})", base, out, problems) && flagged(problems, "firmware_store.check", "invalid"));
}

int main() {
  test_stored_settings_after_an_update();
  test_firmware_store_settings();
  test_defaults();
  test_server_link();
  test_screen_audio_voice();
  test_document();
  FINISH("test_config");
}
