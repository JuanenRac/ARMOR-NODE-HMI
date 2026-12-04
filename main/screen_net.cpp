// ARMOR-NODE-HMI - the work behind the network page of the screen: the same store, the same checks and the same search the web page uses. Nothing here has run on a board.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D). GPL-3.0-or-later.
#include "screen_net.hpp"

#include <memory>
#include <mutex>
#include <new>
#include <utility>

extern "C" {
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
}

#include "api_shared.hpp"
#include "core/auth.hpp"
#include "core/board_s3.hpp"
#include "core/json.hpp"
#include "core/netplan.hpp"
#include "network.hpp"
#include "node_store.hpp"
#include "web_access_state.hpp"
#include "web_server.hpp"

namespace armor::screen_net {
namespace {
constexpr char kTag[] = "armor-screen-net";
constexpr int kSearchTries = 6;   // a station that is joining a network that is not there refuses a search for a moment

std::mutex g_lock;
Result g_result;
// The wrong passwords typed on the screen: five in a row and it waits, longer each time.
auth::LoginThrottle& g_throttle = *new auth::LoginThrottle();   // in the heap, so in the external RAM where there is one (never used by DMA or an interrupt)

struct Task {
  Job job = Job::kNone;
  std::string first, second;   // user and password, or the document
};

std::uint64_t now_ms() { return static_cast<std::uint64_t>(esp_timer_get_time()) / 1000ULL; }

void run_sign_in(const Task& task, Result& out) {
  if (!g_throttle.shared_allowed(now_ms())) {
    out.wait_s = g_throttle.shared_wait_s(now_ms());
    return;
  }
  auth::Role role = auth::Role::kViewer;
  if (store::user_verify(task.first, task.second, role) && role == auth::Role::kAdmin) {
    out.ok = true;
    g_throttle = auth::LoginThrottle{};
    return;
  }
  g_throttle.shared_failure(now_ms(), 5);
  out.wait_s = g_throttle.shared_wait_s(now_ms());
  ESP_LOGW(kTag, "a wrong user or password on the screen");
}

void run_search(Result& out) {
  std::vector<network::ScanEntry> found;
  for (int attempt = 0; attempt < kSearchTries; ++attempt) {
    if (network::scan(found, out.error)) {
      out.ok = true;
      out.error.clear();
      break;
    }
    if (out.error != "wifi_busy") return;
    vTaskDelay(pdMS_TO_TICKS(1500));
  }
  for (const network::ScanEntry& entry : found) out.networks.push_back({entry.ssid, entry.rssi});
}

void run_save(const Task& task, Result& out) {
  config::Problems problems;
  bool restart_required = false;
  switch (api::put_config(task.first, problems, restart_required, true)) {
    case api::PutResult::kSaved:
      out.ok = true;
      out.restart_needed = restart_required;
      ESP_LOGI(kTag, "settings were saved from the screen");
      return;
    case api::PutResult::kInvalid: out.error = problems.empty() ? "invalid" : problems.front().path; return;
    case api::PutResult::kStorage: out.error = "storage"; return;
  }
}

// The first administrator of the panel, made at the screen. The set-up network gets the setup code as its key when the panel needs a network of its own, as the old web set-up did.
void run_account(const Task& task, Result& out) {
  if (!store::users_empty()) {
    out.error = "exists";
    return;
  }
  const auth::Result made = store::user_add(task.first, task.second, auth::Role::kAdmin);
  if (made != auth::Result::kOk) {
    out.error = made == auth::Result::kInvalidName ? "account_bad_name" : made == auth::Result::kWeakPassword ? "account_weak" : "storage";
    return;
  }
  const std::unique_ptr<config::Settings> s(new (std::nothrow) config::Settings(store::settings()));
  if (s) {
    if (config::needs_own_network_after_setup(*s)) {
      s->ap.enabled = true;
      s->ap.ssid = "ARMOR-NODE-HMI-" + netplan::upper(store::mac_tail());
      s->ap.security = config::WifiSecurity::kWpa2;
      s->ap.password = store::setup_code();
    }
    if (config::validate(*s).empty()) store::save_settings(*s);
  }
  out.ok = true;
  out.restart_needed = true;
  ESP_LOGI(kTag, "the first administrator was made at the screen");
}

void work(void* argument) {
  {
    std::unique_ptr<Task> task(static_cast<Task*>(argument));
    Result out;
    out.job = task->job;
    if (task->job == Job::kSignIn) run_sign_in(*task, out);
    else if (task->job == Job::kSearch) run_search(out);
    else if (task->job == Job::kAccount) run_account(*task, out);
    else run_save(*task, out);   // kSave and kWeb: a settings document
    for (char& c : task->first) c = 0;   // what was typed (a password, or a document with one) is not left in freed memory
    for (char& c : task->second) c = 0;
    std::lock_guard<std::mutex> guard(g_lock);
    out.serial = g_result.serial + 1;
    g_result = std::move(out);
  }
  vTaskDelete(nullptr);
}

bool begin(Job job, std::string first, std::string second) {
  std::lock_guard<std::mutex> guard(g_lock);
  if (g_result.busy) return false;
  Task* task = new (std::nothrow) Task{job, std::move(first), std::move(second)};
  if (task == nullptr) return false;
  g_result.busy = true;
  // A save writes the flash: the stack stays in the internal memory.
  if (xTaskCreate(work, "screen-net", 12288, task, 3, nullptr) != pdPASS) {
    delete task;
    g_result.busy = false;
    return false;
  }
  return true;
}
}  // namespace

Current current() {
  Current out;
  out.form.cable_available = board::kHasEthernet;
  store::with_settings([&out](const config::Settings& s) {
    out.form.cable = board::kHasEthernet && s.uplink == config::Uplink::kEthernet;
    out.form.dhcp = s.ip.dhcp;
    out.form.address = s.ip.address;
    out.form.netmask = s.ip.netmask;
    out.form.gateway = s.ip.gateway;
    out.form.dns1 = s.ip.dns1;
    out.form.dns2 = s.ip.dns2;
    out.form.ssid = out.stored.ssid = s.sta.ssid;
    out.stored.password_set = !s.sta.password.empty();
  });
  const network::Status status = network::status();
  if (status.has_ip) {
    out.ip = status.ip;
    out.gateway = status.gateway;
  }
  return out;
}

Result result() {
  std::lock_guard<std::mutex> guard(g_lock);
  return g_result;
}

bool sign_in(const std::string& user, const std::string& password) { return begin(Job::kSignIn, user, password); }
bool search() { return begin(Job::kSearch, {}, {}); }
bool save(const std::string& document) { return begin(Job::kSave, document, {}); }
bool set_web(bool enabled, bool edit) {
  json::Writer w;
  w.begin_object().key("web").begin_object().field("enabled", enabled).field("edit", edit).end_object().end_object();
  return begin(Job::kWeb, w.str(), {});
}
bool create_account(const std::string& user, const std::string& password) { return begin(Job::kAccount, user, password); }

Web web() {
  Web out;
  store::with_settings([&out](const config::Settings& s) {
    out.enabled = s.web_enabled;
    out.edit = s.web_edit;
  });
  const web::Access access = web::access();
  out.state = access.state;
  out.http = access.http;
  out.https = access.https;
  if (access.https) out.fingerprint = web::tls_status().fingerprint;
  const network::Status status = network::status();
  if (status.has_ip) out.address = status.ip;
  return out;
}

}  // namespace armor::screen_net
