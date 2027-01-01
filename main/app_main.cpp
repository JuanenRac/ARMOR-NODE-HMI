/*
 * ARMOR-NODE-HMI - the A.R.M.O.R. touch panel: a Guition JC1060P470C (ESP32-P4, 7-inch 1024x600 touch screen, one microphone, a speaker, Ethernet, Wi-Fi through an ESP32-C6) that
 * shows the state of the system and lets a person arm, disarm and acknowledge from the wall, and that will be where the voice assistant lives.
 * Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
 *
 * The hardware-independent core under core/ (the settings, what the panel knows of the server, the voice conversation, the board's pins, the words of the screen) is built and
 * tested on a computer (tests/); the files beside this one are built with ESP-IDF 5.5.5 (tools/build_node.sh does it in a container). None of it has run on a board yet.
 *
 * What the panel is, in one paragraph: a node like the others of the family (the same settings store, Wi-Fi, web page, Bluetooth set-up and firmware update; see
 * ARMOR-COMMON/firmware_base) and, beside that, a CLIENT of ARMOR-SERVER like the Android app: it signs in with the login an administrator made for it and asks the server what
 * it needs to draw. It also tells the server it exists (armor/node/<id>/health and /info over MQTT) so that Studio lists it with its web page. The screen never decides
 * anything: arming and disarming are the person's, confirmed on the screen, and the server's.
 */
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <atomic>
#include <memory>
#include <new>
#include <string>
#include <vector>
#include <cstring>
#include <ctime>
#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_hosted.h"
#include "esp_mac.h"
#include "esp_psram.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "sdkconfig.h"
#include "audio.hpp"
#include "ble_provision.hpp"
#include "gateway_rescue.hpp"
#include "screen_watchdog.hpp"
#include "github_update.hpp"
#include "clock_sync.hpp"
#include "contract_version.hpp"
#include "improv_serial.hpp"
#include "core/alarm_clip.hpp"
#include "core/board_s3.hpp"
#include "core/fw_trust.hpp"
#include "core/netplan.hpp"
#include "core/screen_text.hpp"
#include "core/wifi_cover.hpp"
#include "core/wifi_smooth.hpp"
#include "core/update_confirm.hpp"
#include "core/server_view.hpp"
#include "display.hpp"
#include "event_store.hpp"
#include "power_watch.hpp"
#include "screen_net.hpp"
#include "sd_card.hpp"
#include "log_buffer.hpp"
#include "psram_mem.hpp"
#include "rtc.hpp"
#include "mqtt_link.hpp"
#include "node_health.hpp"
#include "core/command_sig.hpp"
#include "node_control.hpp"
#include "network.hpp"
#include "node_store.hpp"
#include "server_link.hpp"
#include "ui.hpp"
#include "voice.hpp"
#include "web_server.hpp"

namespace {
constexpr char kTag[] = "armor-hmi";

// While the panel has no user, says every 15 seconds how to set it up. The code appears only here, on the USB console and (the address only) on the screen.
void setup_reminder_task(void*) {
  for (;;) {
    if (!armor::store::users_empty()) vTaskDelete(nullptr);
    const armor::network::Status n = armor::network::status();
    bool random_pin = false;
    std::string fixed_pin;   // the PIN the operator chose (ble.passkey_mode "fixed"), empty otherwise
    armor::store::with_settings([&](const armor::config::Settings& s) { random_pin = s.ble_passkey == armor::config::BlePasskeyMode::kRandomDisplay; if (s.ble_passkey == armor::config::BlePasskeyMode::kFixed) fixed_pin = s.ble_passkey_pin; });
    char pin_text[40];
    if (random_pin) std::snprintf(pin_text, sizeof pin_text, "random, shown here when a phone pairs");
    else std::snprintf(pin_text, sizeof pin_text, "%06u", static_cast<unsigned>(armor::auth::ble_effective_passkey(fixed_pin, armor::store::setup_code())));
    // To the cable's console only: the log the panel shows is read by anyone signed in, and the set-up code and the PIN made from it stay valid.
    std::printf("SETUP: this panel has no user yet. Touch \"Create account\" on its screen. The set-up Wi-Fi \"%s\" has the key %s (to pair over Bluetooth the phone asks for the PIN %s)\n",
             n.ap_ssid.empty() ? "ARMOR-SETUP-..." : n.ap_ssid.c_str(), armor::store::setup_code().c_str(), pin_text);
    vTaskDelay(pdMS_TO_TICKS(15000));
  }
}

// Once the panel has been up for a while it tells the server it exists, and keeps saying so: a health message every heartbeat and, now and then, where its web page is.
// ---- what a restart nobody asked for leaves to be read ----
// esp_hosted restarts the whole chip (with abort) when the SDIO link to the radio fails, which looks like any other crash. The linker sends its call here first (CMakeLists.txt).
// The mark is kept over a restart, not over a power cut.
constexpr std::uint32_t kLinkFailedMark = 0x51D10FA1u;
RTC_NOINIT_ATTR std::uint32_t g_link_failed_mark;

std::atomic<std::uint32_t> g_failed{0}, g_failed_bytes{0}, g_failed_caps{0};

// The screen that stops being drawn: the drawing task notes when it last ran, presence_task looks.
constexpr std::uint32_t kStuckMark = 0x5C2EE57Cu;
RTC_NOINIT_ATTR std::uint32_t g_stuck_mark;
std::atomic<std::uint32_t> g_drawn_s{0};
std::atomic<bool> g_drawing{false};
std::atomic<int> g_wifi_signal_dbm{0};   // the steadied signal of the Wi-Fi network (core/wifi_smooth.hpp), taken every few seconds for the screen; 0 while not known
std::uint32_t seconds_up() { return static_cast<std::uint32_t>(esp_timer_get_time() / 1000000); }
void check_drawing() {
  if (!g_drawing.load() || seconds_up() - g_drawn_s.load() <= 120) return;
  g_stuck_mark = kStuckMark;
  ESP_LOGE("armor-hmi", "the screen has not been drawn for two minutes: restarting");
  std::abort();
}
// Called by the allocator itself: it only counts, the log line is written by presence_task.
void on_allocation_failed(std::size_t size, std::uint32_t caps, const char*) {
  g_failed.fetch_add(1);
  g_failed_bytes.store(static_cast<std::uint32_t>(size));
  g_failed_caps.store(caps);
}

void watch_memory_and_radio() {
  if (g_link_failed_mark == kLinkFailedMark) ESP_LOGE(kTag, "the run before restarted itself because the SDIO link to the radio failed");
  g_link_failed_mark = 0;
  if (g_stuck_mark == kStuckMark && esp_reset_reason() != ESP_RST_POWERON) ESP_LOGE(kTag, "the run before restarted itself because the screen stopped being drawn");
  g_stuck_mark = 0;
  heap_caps_register_failed_alloc_callback(&on_allocation_failed);
}

void report_failed_allocations() {
  static std::uint32_t told = 0;
  const std::uint32_t failed = g_failed.load();
  if (failed == told) return;
  ESP_LOGW(kTag, "memory: %u allocations failed since the start, the last of %u bytes, caps 0x%x; DMA free %u, largest %u", static_cast<unsigned>(failed),
           static_cast<unsigned>(g_failed_bytes.load()), static_cast<unsigned>(g_failed_caps.load()), static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_DMA)),
           static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_DMA)));
  told = failed;
}

void presence_task(void*) {
  for (;;) {
    report_failed_allocations();
    check_drawing();
    struct Presence { bool mqtt_enabled = false; int heartbeat_s = 2; std::string node_id, node_name; } s;   // only what this task needs, not a copy of every setting
    armor::store::with_settings([&s](const armor::config::Settings& all) { s.mqtt_enabled = all.mqtt.enabled; s.heartbeat_s = all.mqtt.heartbeat_s; s.node_id = all.node_id; s.node_name = all.node_name; });
    const armor::network::Status n = armor::network::status();
    const std::int64_t now_ms = static_cast<std::int64_t>(std::time(nullptr)) * 1000;
    if (s.mqtt_enabled && n.has_ip && now_ms > 1700000000000LL) {
      armor::json::Writer health;
      health.begin_object().field("node_id", s.node_id).key("timestamp_ms").integer(now_ms).field("online", true).field("kind", "panel").end_object();   // a wall panel, not a radar: the server keeps it apart
      armor::mqtt_link::publish("armor/node/" + s.node_id + "/health", health.str());
      static int counter = 0;
      if (counter++ % 6 == 0) {
        armor::json::Writer info;
        info.begin_object().field("kind", "info").field("node_id", s.node_id).key("timestamp_ms").integer(now_ms).field("name", s.node_name).field("firmware", esp_app_get_description()->version)
            .field("ip", n.ip).field("port", 80).field("contract", armor::kContractVersion).end_object();
        armor::mqtt_link::publish("armor/node/" + s.node_id + "/info", info.str());
      }
    }
    vTaskDelay(pdMS_TO_TICKS(static_cast<std::uint32_t>(std::max(2, s.heartbeat_s)) * 1000));
  }
}

// The screen's brightness follows the clock (a dimmer night) and its sleep follows the touches.
void screen_task(void*) {
  for (;;) {
    armor::config::Display display;   // only the display part is copied: the whole settings are never copied once a second
    int volume = 0;
    armor::store::with_settings([&display, &volume](const armor::config::Settings& s) { display = s.display; volume = s.audio.volume; });
    armor::audio::set_volume(volume);   // a saved volume applies without a restart
    int brightness = display.brightness;
    const std::time_t now = std::time(nullptr);
    if (now > 1700000000) {
      std::tm local{};
      localtime_r(&now, &local);
      brightness = armor::hmi::effective_brightness(local.tm_hour, display.brightness, display.night_brightness, display.night_from, display.night_to);
    }
    armor::display::set_brightness(brightness);
    armor::display::tick_sleep(display.sleep_s);
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}

// A firmware installed over the network is on probation: with its web page up it is confirmed once the panel has an address (core/update_confirm.hpp; its own access point counts only when
// no network is set up); without that for CONFIG_ARMOR_OTA_CONFIRM_DEADLINE_S seconds, or when the web page could not start, the boot loader goes back to the previous image.
constexpr std::uintptr_t kPanelOk = 1, kNeedsAddress = 2;
void confirm_firmware_task(void* argument) {
  const auto flags = reinterpret_cast<std::uintptr_t>(argument);
  const esp_partition_t* running = esp_ota_get_running_partition();
  esp_ota_img_states_t state;
  if (esp_ota_get_state_partition(running, &state) == ESP_OK && state == ESP_OTA_IMG_PENDING_VERIFY) {
    if ((flags & kPanelOk) == 0) {
      ESP_LOGE(kTag, "the new firmware could not start its web page: going back to the previous one");
      esp_ota_mark_app_invalid_rollback_and_reboot();
    }
    armor::update_confirm::Facts facts;
    facts.needs_address = (flags & kNeedsAddress) != 0;
    ESP_LOGW(kTag, "the new firmware is on probation: rolled back after %d s without %s", CONFIG_ARMOR_OTA_CONFIRM_DEADLINE_S,
             facts.needs_address ? "an address from the network" : "a way to reach the panel");
    auto verdict = armor::update_confirm::Verdict::kWait;
    while (verdict == armor::update_confirm::Verdict::kWait) {
      vTaskDelay(pdMS_TO_TICKS(5000));
      const armor::network::Status link = armor::network::status();
      facts.has_address = link.has_ip;
      facts.own_ap = link.ap_active;
      facts.up_s += 5;
      verdict = armor::update_confirm::judge(facts, CONFIG_ARMOR_OTA_CONFIRM_DEADLINE_S);
    }
    if (verdict == armor::update_confirm::Verdict::kGoBack) {
      ESP_LOGE(kTag, "the new firmware has %s after %u s: going back to the previous one", facts.needs_address ? "no address from the network" : "no way to be reached",
               static_cast<unsigned>(facts.up_s));
      const esp_err_t error = esp_ota_mark_app_invalid_rollback_and_reboot();   // returns only when it could not
      ESP_LOGE(kTag, "there is no previous firmware to go back to (%s): this one stays", esp_err_to_name(error));
    } else {
      esp_ota_mark_app_valid_cancel_rollback();
      ESP_LOGI(kTag, "the new firmware is confirmed after %u s", static_cast<unsigned>(facts.up_s));
    }
  } else if (esp_ota_get_last_invalid_partition() != nullptr) {
    ESP_LOGW(kTag, "the other slot holds an update that was not confirmed: the version that runs is not that one");
  }
  // The image that runs is a good one once its panel has stayed up (nothing is written while it is still on probation): it may be gone back to by hand.
  if ((flags & kPanelOk) != 0) {
    vTaskDelay(pdMS_TO_TICKS(30000));
    armor::github_update::remember_running();
  }
  vTaskDelete(nullptr);
}
}  // namespace

namespace {
void play_cue(armor::hmi::Cue cue) {
  switch (cue) {
    case armor::hmi::Cue::kSiren: armor::audio::beep(armor::audio::Tone::kSiren); break;
    case armor::hmi::Cue::kAlarm: armor::audio::beep(armor::audio::Tone::kAlarm); break;
    case armor::hmi::Cue::kNotice: armor::audio::beep(armor::audio::Tone::kNotice); break;
    case armor::hmi::Cue::kNone: break;
  }
}

struct ClipJob {
  armor::clip::Request request;
  armor::hmi::Cue fallback;
};
std::atomic<bool> g_clip_busy{false};

void clip_task(void* argument) {
  std::unique_ptr<ClipJob> job(static_cast<ClipJob*>(argument));
  std::vector<std::int16_t> samples;
  std::string error;
  bool played = false;
  if (armor::server_link::fetch_clip(job->request, samples, error)) played = armor::audio::play_clip(samples.data(), samples.size());
  else ESP_LOGW(kTag, "no audio for the alarm (%s): its tone plays", error.c_str());
  if (!played) play_cue(job->fallback);
  g_clip_busy = false;
  vTaskDelete(nullptr);
}

// One download at a time: an alarm that arrives while one is running sounds as its severity says. False when the task could not be started (the caller plays the tone itself).
// The facts of the About page: which image this is and whether it can be trusted (the hash of the program, the start of the key its updates must be signed with), and what it runs on.
std::vector<std::pair<std::string, std::string>> about_facts() {
  const armor::network::Status wifi = armor::network::status();
  const std::string wifi_name = wifi.sta_connected ? wifi.sta_ssid : std::string();
  const esp_app_desc_t* app = esp_app_get_description();
  char hash[17] = {0};
  esp_app_get_elf_sha256(hash, sizeof hash);
  char key[17] = {0};
  for (int i = 0; i < 8; ++i) std::snprintf(key + 2 * i, 3, "%02x", armor::fw_trust::kPublicKey[i]);
  std::uint8_t mac[6] = {0};
  esp_read_mac(mac, ESP_MAC_ETH);
  char mac_text[20];
  std::snprintf(mac_text, sizeof mac_text, "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  esp_chip_info_t chip{};
  esp_chip_info(&chip);
  std::uint32_t flash = 0;
  if (esp_flash_get_size(nullptr, &flash) != ESP_OK) flash = 0;
  const std::size_t psram = esp_psram_is_initialized() ? esp_psram_get_size() : 0;
  char chip_text[48], memory[80], radio[32] = "?", uptime[32];
  std::snprintf(chip_text, sizeof chip_text, "ESP32-P4 v%u.%u, %u cores", static_cast<unsigned>(chip.revision / 100), static_cast<unsigned>(chip.revision % 100), static_cast<unsigned>(chip.cores));
  std::snprintf(memory, sizeof memory, "%u MB flash, %u MB PSRAM, %u KB", static_cast<unsigned>(flash >> 20), static_cast<unsigned>(psram >> 20),
                static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) >> 10));
  esp_hosted_coprocessor_fwver_t radio_version{};
  if (esp_hosted_get_coprocessor_fwversion(&radio_version) == 0) std::snprintf(radio, sizeof radio, "%u.%u.%u", static_cast<unsigned>(radio_version.major1), static_cast<unsigned>(radio_version.minor1), static_cast<unsigned>(radio_version.patch1));
  const unsigned long long seconds = static_cast<unsigned long long>(esp_timer_get_time() / 1000000LL);
  std::snprintf(uptime, sizeof uptime, "%llu d %02llu:%02llu", seconds / 86400, seconds / 3600 % 24, seconds / 60 % 60);
  return {
      {"about_version", std::string(app->version) + " (" + app->date + ")"},
      {"about_idf", app->idf_ver},
      {"about_image", hash},
      {"about_key", key},
      {"about_board", armor::board::kId},
      {"about_chip", chip_text},
      {"about_memory", memory},
      {"about_mac", mac_text},
      {"about_address", armor::network::status().ip.empty() ? std::string("-") : armor::network::status().ip},
      {"about_wifi_net", wifi_name.empty() ? std::string("-") : wifi_name},
      {"about_wifi_signal", armor::hmi::cover::signal_text(!wifi_name.empty(), g_wifi_signal_dbm.load())},
      {"about_radio", radio},
      {"about_uptime", uptime},
  };
}

bool start_clip_task(const armor::clip::Request& request, armor::hmi::Cue fallback) {
  bool expected = false;
  if (!g_clip_busy.compare_exchange_strong(expected, true)) return false;
  ClipJob* job = new (std::nothrow) ClipJob{request, fallback};
  if (job == nullptr) { g_clip_busy = false; return false; }
  if (xTaskCreate(clip_task, "alarm-clip", 10240, job, 2, nullptr) != pdPASS) { delete job; g_clip_busy = false; return false; }
  return true;
}
}  // namespace

extern "C" int __real_eh_host_port_restart_host(void);
extern "C" int __wrap_eh_host_port_restart_host(void) {
  g_link_failed_mark = kLinkFailedMark;
  ESP_EARLY_LOGE("armor-hmi", "the SDIO link to the radio failed: restarting");
  return __real_eh_host_port_restart_host();
}

extern "C" void app_main() {
  armor::logbuf::start();
  watch_memory_and_radio();
  armor::memory::install_tls_allocator();   // TLS memory: the external RAM, and the internal one where a board has none
  armor::memory::start_monitor();           // the log says the state of the memory every minute
  armor::store::init();
  ESP_ERROR_CHECK(esp_event_loop_create_default());
  const armor::config::Settings settings = armor::store::settings();
  const bool setup = armor::store::users_empty();
  armor::screenwatch::start(settings.watchdog_guard, settings.watchdog_s);   // system.watchdog_guard (on by default): the task watchdog restarts the node when the drawing task stops
  ESP_LOGI(kTag, "A.R.M.O.R. touch panel %s, firmware %s, MAC tail %s%s", settings.node_id.c_str(), esp_app_get_description()->version, armor::store::mac_tail().c_str(), setup ? ", NOT SET UP YET" : "");
  if (armor::store::settings_are_stored()) {
    const armor::config::Problems problems = armor::config::validate(settings);
    for (const armor::config::Problem& problem : problems) ESP_LOGE(kTag, "settings problem: %s (%s)", problem.path.c_str(), problem.code.c_str());
  }

  // What the server can order (armor/control/<node>/...: restart, pause, standby, identify, diagnostics, maintenance; two steps with a one-time token the node gives, never a factory reset).
  // A node that was put in standby boots straight into it, so this comes BEFORE the work starts. It listens from the broker's first connection, so it is set up before the link starts.
  if (!setup && settings.mqtt.enabled) {
    armor::node_control::Options control;
    control.node_id = settings.node_id;
    control.publish = [](const std::string& topic, const std::string& payload) { armor::mqtt_link::publish(topic, payload); };
    control.publish_retained = [](const std::string& topic, const std::string& payload) { armor::mqtt_link::publish_retained(topic, payload); };
    // The orders to the node itself may need the signature of the server (security.control_require_sig, on by default, once the node has a key); the nonces of the last ones are kept for the replay check.
    control.authorize = [require = settings.control_require_sig && !settings.command_key.empty(), key = settings.command_key](const std::string& payload, std::string& plain) {
      static armor::command_sig::NonceCache nonces;
      const std::int64_t wall = armor::mqtt_link::clock_is_set() ? static_cast<std::int64_t>(armor::mqtt_link::wall_clock_ms()) : 0;
      return armor::command_sig::control_authorized(require, key, payload, nonces, wall, plain);
    };
    armor::node_control::start(control);
  }
  // The screen comes first: a panel that cannot reach its server still has to say so. If the screen cannot start, the web page still runs and says why.
  const bool screen_ok = armor::display::start();
  if (!screen_ok) ESP_LOGE(kTag, "the screen could not be started: the web page still works");
  const bool sound_ok = armor::audio::start();
  if (!sound_ok) ESP_LOGW(kTag, "no sound: the voice assistant and the alarm tone are off");
  armor::audio::set_volume(settings.audio.volume);
  // The record of events and the battery of the panel: both off by default. The record comes first so that the first thing the battery says is written down; the battery is read with the converter of the chip.
  armor::event_store::start(settings);
  armor::power_watch::start();
  // The microSD card (card.enabled, off by default): its own task looks for it a few times after the start, and then only when it is asked for.
  armor::sdcard::start([] {
    bool wanted = false;
    armor::store::with_settings([&wanted](const armor::config::Settings& s) { wanted = s.card.enabled; });
    return wanted;
  });
  armor::audio::set_alarm_options(settings.audio.critical_min_volume, armor::hmi::RepeatPolicy{settings.audio.siren_repeat_s, settings.audio.siren_max_repeats});

  const armor::netplan::Plan plan = armor::netplan::plan_network(settings, setup, armor::store::setup_code(), armor::store::mac_tail(), armor::store::mac_sum());
  const bool network_ok = armor::network::start(settings, plan);
  if (network_ok && !plan.ap.enabled) {
    // Without an address after 90 s (no cable, no Wi-Fi it can join, for instance after the router's password changed) the panel would be unreachable: it opens the set-up access point again.
    armor::network::arm_rescue(armor::netplan::plan_network(settings, true, armor::store::setup_code(), armor::store::mac_tail(), armor::store::mac_sum()), 90);
  }
  if (!network_ok) ESP_LOGE(kTag, "the network could not be started: the panel stays local");
  // A fixed address that is wrong: after a while with no answer from the gateway the set-up network opens beside it, and closes when the gateway is back (system.gateway_rescue).
  if (network_ok) {
    const armor::netplan::Plan rescue_plan = armor::netplan::plan_network(settings, true, armor::store::setup_code(), armor::store::mac_tail(), armor::store::mac_sum());
    armor::gatewayrescue::Config rescue;
    rescue.enabled = settings.gateway_rescue;
    rescue.setup = setup;
    rescue.dhcp = settings.ip.dhcp;
    rescue.own_access_point = plan.ap.enabled;
    rescue.station = plan.station;
    rescue.wired = plan.wired;
    rescue.after_s = settings.gateway_rescue_after_s;
    rescue.ap.ssid = rescue_plan.ap.ssid;
    rescue.ap.password = rescue_plan.ap.password;
    rescue.ap.country = rescue_plan.ap.country;
    rescue.ap.channel = rescue_plan.ap.channel;
    rescue.ap.max_clients = rescue_plan.ap.max_clients;
    rescue.ap.tx_power_dbm = rescue_plan.ap.tx_power_dbm;
    rescue.has_ip = [] { return armor::network::status().has_ip; };
    rescue.other_access_point = [] { return armor::network::status().ap_active; };
    rescue.broker_connected = [] { return armor::mqtt_link::connected(); };
    rescue.upload_running = [] { return armor::github_update::writing(); };
    armor::gatewayrescue::start(rescue);
  }
  armor::rtc::start(settings.time.rtc_enabled);   // the board's battery-backed clock gives the node a time before any time server answers
  armor::clocksync::start(settings);
  armor::improv_serial::start();   // Improv Wi-Fi over the USB cable (ESP Web Tools)
  const bool panel_ok = network_ok && armor::web::start(settings);
  armor::mqtt_link::start(settings);
  // The health report every node says about itself (uptime, why it restarted, memory, link, broker reconnects, the last error): armor/health/<node>, see ARMOR-COMMON node_health.schema.json.
  if (!setup && settings.mqtt.enabled) {
    armor::node_health::Options health;
    health.node_id = settings.node_id;
    health.family = "hmi";
    health.publish = [](const std::string& topic, const std::string& payload) { armor::mqtt_link::publish(topic, payload); };
    health.connected = []() { return armor::mqtt_link::connected(); };
    armor::node_health::start(health);
  }

  if (!setup) {
    armor::server_link::on_new_alarms([settings](const std::vector<armor::hmi::AlarmLine>& fresh) {
      armor::display::wake();                                            // an alarm wakes the screen
      armor::config::Audio audio;
      armor::store::with_settings([&audio](const armor::config::Settings& s) { audio = s.audio; });
      if (!audio.alarm_sound || !armor::audio::ready()) return;
      const int floor = audio.min_severity == armor::config::AlarmFloor::kCritical ? 2 : audio.min_severity == armor::config::AlarmFloor::kHigh ? 1 : 0;
      const armor::clip::Plan plan = armor::clip::plan_sound(fresh, floor, audio.tone_by_source);
      // An origin set to "said out loud" or to its own sound asks the server for the audio on a task of its own (the download takes seconds); the tone of the alarm plays instead whenever the audio
      // does not come (the server has the option off, no sound was uploaded, it is slow, or what came did not pass the checks), so an alarm is never silent for that reason.
      if (plan.clip && start_clip_task(*plan.clip, plan.cue)) return;
      play_cue(plan.cue);   // the sound goes with the most serious of them
    });
    // While a critical alarm nobody has acknowledged is in the summary, the siren repeats as the settings say (never when the sound is off); acknowledging it, wherever that is done, ends it.
    armor::server_link::on_summary([](const armor::hmi::Summary& summary) {
      int critical = 0;
      for (const armor::hmi::AlarmLine& line : summary.alarms) if (line.severity == armor::hmi::Severity::kCritical && !line.acknowledged) ++critical;
      bool alarm_sound = false;
      armor::store::with_settings([&alarm_sound](const armor::config::Settings& s) { alarm_sound = s.audio.alarm_sound; });
      armor::audio::set_critical_unacknowledged(alarm_sound ? critical : 0);
    });
    armor::server_link::start(settings);
    armor::voice_task::start(settings);
  }
  armor::screen_net::init();   // the settings PIN, read once
  if (screen_ok) {
    armor::ui::start([]() {
      // The screen asks twice a second; what it takes from the settings (the language, the voice, the address) changes rarely, so it is read again every few seconds only and the settings are
      // not copied at every turn.
      static armor::ui::Context context;
      static std::int64_t read_at_ms = -1000000;
      const std::int64_t now_ms = esp_timer_get_time() / 1000;
      if (now_ms - read_at_ms >= 3000) {
        read_at_ms = now_ms;
        bool voice_enabled = false;   // read the few fields under the lock instead of copying the whole settings (about forty strings) every few seconds
        armor::store::with_settings([&](const armor::config::Settings& s) {
          context.language = s.language;
          voice_enabled = s.voice.enabled;
          context.wake_name = s.voice.wake_name;
          context.ack = armor::hmi::ack_mode_text(s.controls.ack);
          context.preflight = s.controls.preflight;
          context.countdown_beeps = s.controls.countdown_beeps;
          context.camera = s.camera.enabled && !s.camera.id.empty();
          context.camera_id = s.camera.id;
          context.camera_refresh_s = s.camera.refresh_s;
          context.update_check = s.update_check;
          context.network_password = s.controls.screen_network_password;
          context.time_zone = s.time.zone;
        });
        context.voice_enabled = voice_enabled && armor::audio::ready();
        {   // the Wi-Fi coverage icon: the signal is the mean of the last readings, and one that cannot be read is replaced by the last good one for a while (core/wifi_smooth.hpp)
          static armor::hmi::cover::Smoother smoother;
          const armor::network::Status net = armor::network::status();
          context.ip = net.ip;
          const bool joined = net.sta_connected && net.has_ip;
          const armor::hmi::cover::Smoothed steady = smoother.feed(now_ms, joined, net.sta_connected && net.sta_rssi < 0, net.sta_rssi);
          context.wifi_on = net.sta_connected || !net.sta_ssid.empty();
          context.wifi_joined = steady.joined;
          context.wifi_rssi = steady.rssi;
          context.ethernet_up = net.ethernet_available && net.ethernet_ok && net.link_up && net.has_ip && !net.sta_connected;
          g_wifi_signal_dbm.store(steady.rssi);
        }
        context.version = esp_app_get_description()->version;
        context.setup = armor::store::users_empty();
        context.board_id = armor::board::kId;
        context.about = about_facts;
        context.restart = [] { armor::web::restart_after(2500); };
      }
      return context;
    });
    armor::memory::start_task(screen_task, "screen", 4096, nullptr, 2);   // backlight and sleep only, no flash: its stack is in the external RAM
    if (armor::display::lock(2000)) {
      g_drawn_s.store(seconds_up());
      lv_timer_create([](lv_timer_t*) { g_drawn_s.store(seconds_up()); armor::screenwatch::report(); }, armor::screenwatch::kReportEveryMs, nullptr);   // runs in the drawing task, so it stops when that task does
      g_drawing.store(true);
      armor::display::unlock();
    }
  }

  // A periodic, unconditional restart the panel can turn on (0: never) - a board left running for weeks without anyone touching it.
  if (settings.auto_restart_hours > 0) armor::web::restart_after(static_cast<unsigned>(settings.auto_restart_hours) * 3600u * 1000u);

  if (setup) xTaskCreate(setup_reminder_task, "setup-hint", 3072, nullptr, 2, nullptr);
  xTaskCreate(presence_task, "presence", 4096, nullptr, 2, nullptr);
  // an address is expected when the cable or a Wi-Fi network is set up (the rescue access point opened later does not change that)
  const std::uintptr_t confirm_flags = (panel_ok ? kPanelOk : 0) | ((plan.station || plan.wired) && !plan.ap.setup ? kNeedsAddress : 0);
  xTaskCreate(confirm_firmware_task, "confirm", 4096, reinterpret_cast<void*>(confirm_flags), 2, nullptr);
  // Bluetooth goes last: its controller takes a large share of the internal memory, and every task above (the broker link, the health report, the confirmation of a new image) must already exist.
  armor::ble_provision::start(settings, setup);   // only when the settings say so: Bluetooth stays unused otherwise
}
