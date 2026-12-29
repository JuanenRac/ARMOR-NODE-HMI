// ARMOR-NODE-HMI - the panel's own web page and its JSON API (settings, status, users, the firmware).
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
//
// One dispatcher serves /api/v1/*: it checks the session, reads a bounded body, calls the handler for the method and path and answers
// JSON. Errors are short codes ({"error":"invalid"}), never sentences: the panel translates them into the eight languages.
// The panel itself (index.html, app.js, style.css) is embedded compressed in the firmware, so an update of the firmware updates it too.
#include "web_server.hpp"
#include "node_diag.hpp"
#include "node_guard.hpp"

#include <memory>
#include <vector>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <atomic>
#include <string>
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_http_server.h"
#include "esp_https_server.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "mbedtls/sha256.h"
#include "sdkconfig.h"
#include "core/admin_sources.hpp"
#include "core/auth.hpp"
#include "core/board_s3.hpp"
#include "core/body_guard.hpp"
#include "core/netplan.hpp"
#include "core/json.hpp"
#include "core/sensitive_lock.hpp"
#include "core/slot_fit.hpp"
#include "core/fw_trust.hpp"
#include "core/web_access.hpp"
#include "core/web_policy.hpp"
#include "entropy.hpp"
#include "event_store.hpp"
#include "gateway_rescue.hpp"
#include "github_update.hpp"
#include "store_client.hpp"
#include "log_buffer.hpp"
#include "mqtt_link.hpp"
#include "settings_file.hpp"
#include "api_shared.hpp"
#include "clock_sync.hpp"
#include "network.hpp"
#include "server_link.hpp"
#include "voice.hpp"
#include "node_control.hpp"
#include "node_store.hpp"
#include "req_watch.hpp"
#include "tls_cert.hpp"
#include "web_access_state.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

extern const std::uint8_t index_html_gz_start[] asm("_binary_index_html_gz_start");
extern const std::uint8_t index_html_gz_end[] asm("_binary_index_html_gz_end");
extern const std::uint8_t app_js_gz_start[] asm("_binary_app_js_gz_start");
extern const std::uint8_t app_js_gz_end[] asm("_binary_app_js_gz_end");
extern const std::uint8_t style_css_gz_start[] asm("_binary_style_css_gz_start");
extern const std::uint8_t style_css_gz_end[] asm("_binary_style_css_gz_end");

namespace armor::web {
namespace {
using api::status_json;
using api::version_text;
constexpr char kTag[] = "armor-web";
constexpr char kCookie[] = "armor_session";
// The page over HTTPS gets its own cookie name: a browser will not let a plain-HTTP page overwrite a "Secure" cookie of the same name,
// so with one shared name a login over HTTP after one over HTTPS looked as if it did nothing.
constexpr char kCookieTls[] = "armor_session_tls";
constexpr std::size_t kMaxBody = 12 * 1024;

std::mutex g_lock;
std::mutex g_setup_lock;
auth::SessionTable g_sessions;
auth::LoginThrottle& g_throttle = *new auth::LoginThrottle();   // in the heap, so in the external RAM where there is one (never used by DMA or an interrupt)
auth::LoginThrottle& g_user_throttle = *new auth::LoginThrottle();   // the wrong passwords of one person, from any address
std::atomic<config::WebMode> g_wanted_mode{config::WebMode::kBoth};
std::atomic<webaccess::State> g_state{webaccess::State::kOff};
bool g_certificate = false;        // made by start(), before the web-access task runs
std::int64_t g_tried_ms = 0;       // when a start was last tried (start() and the web-access task only)
httpd_handle_t g_server = nullptr;       // plain HTTP, port 80
httpd_handle_t g_tls_server = nullptr;   // HTTPS, port 443, when the settings ask for it
tlscert::Material g_material;

// Whether a request came over TLS: it arrived on the HTTPS server.
bool is_tls(httpd_req_t* r) { return g_tls_server != nullptr && r->handle == g_tls_server; }
std::string cookie_name(httpd_req_t* r) { return is_tls(r) ? kCookieTls : kCookie; }

std::uint64_t now_ms() { return static_cast<std::uint64_t>(esp_timer_get_time()) / 1000ULL; }

// ---- answering -----------------------------------------------------------------------------------------------------------------

const char* status_line(int code) {
  switch (code) {
    case 200: return "200 OK";
    case 400: return "400 Bad Request";
    case 401: return "401 Unauthorized";
    case 403: return "403 Forbidden";
    case 404: return "404 Not Found";
    case 408: return "408 Request Timeout";
    case 409: return "409 Conflict";
    case 413: return "413 Payload Too Large";
    case 422: return "422 Unprocessable Entity";
    case 423: return "423 Locked";
    case 429: return "429 Too Many Requests";
    case 500: return "500 Internal Server Error";
    case 503: return "503 Service Unavailable";
    default: return "500 Internal Server Error";
  }
}

void security_headers(httpd_req_t* r) {
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  httpd_resp_set_hdr(r, "X-Content-Type-Options", "nosniff");
  httpd_resp_set_hdr(r, "X-Frame-Options", "DENY");
  httpd_resp_set_hdr(r, "Referrer-Policy", "no-referrer");
  httpd_resp_set_hdr(r, "Content-Security-Policy", "default-src 'self'; img-src 'self' data:; style-src 'self'; script-src 'self'; frame-ancestors 'none'");
}

esp_err_t send_json(httpd_req_t* r, int code, const std::string& body) {
  security_headers(r);
  httpd_resp_set_status(r, status_line(code));
  httpd_resp_set_type(r, "application/json");
  return httpd_resp_send(r, body.c_str(), static_cast<ssize_t>(body.size()));
}

esp_err_t send_error(httpd_req_t* r, int code, const char* error) {
  json::Writer w;
  w.begin_object().field("error", error).end_object();
  return send_json(r, code, w.str());
}

esp_err_t send_ok(httpd_req_t* r, bool restart_required = false) {
  json::Writer w;
  w.begin_object().field("ok", true).field("restart_required", restart_required).end_object();
  return send_json(r, 200, w.str());
}

esp_err_t send_asset(httpd_req_t* r, const std::uint8_t* begin, const std::uint8_t* end, const char* type) {
  security_headers(r);
  httpd_resp_set_hdr(r, "Cache-Control", "no-cache");
  httpd_resp_set_hdr(r, "Content-Encoding", "gzip");
  httpd_resp_set_type(r, type);
  return httpd_resp_send(r, reinterpret_cast<const char*>(begin), static_cast<ssize_t>(end - begin));
}

// ---- reading the request ------------------------------------------------------------------------------------------------------

std::string header(httpd_req_t* r, const char* name) {
  const std::size_t length = httpd_req_get_hdr_value_len(r, name);
  if (length == 0 || length > 1024) return "";
  std::string value(length + 1, '\0');
  if (httpd_req_get_hdr_value_str(r, name, value.data(), value.size()) != ESP_OK) return "";
  value.resize(std::strlen(value.c_str()));
  return value;
}

// The session token of a request: the cookie, or "Authorization: Bearer".
std::string token_of(httpd_req_t* r) {
  const std::string cookies = header(r, "Cookie");
  const std::string key = cookie_name(r) + "=";
  std::size_t at = 0;
  while (at < cookies.size()) {
    while (at < cookies.size() && (cookies[at] == ' ' || cookies[at] == ';')) ++at;
    if (cookies.compare(at, key.size(), key) == 0) {
      const std::size_t start = at + key.size(), end = cookies.find(';', start);
      return cookies.substr(start, end == std::string::npos ? std::string::npos : end - start);
    }
    at = cookies.find(';', at);
    if (at == std::string::npos) break;
  }
  const std::string bearer = header(r, "Authorization");
  if (bearer.compare(0, 7, "Bearer ") == 0) return bearer.substr(7);
  return "";
}

std::uint32_t source_of(httpd_req_t* r) {
  sockaddr_in6 address{};
  socklen_t length = sizeof address;
  if (getpeername(httpd_req_to_sockfd(r), reinterpret_cast<sockaddr*>(&address), &length) != 0) return 0;
  if (address.sin6_family == AF_INET) return ntohl(reinterpret_cast<sockaddr_in*>(&address)->sin_addr.s_addr);
  // an IPv4 address that lwIP reports in its IPv6 form (::ffff:a.b.c.d)
  return ntohl(*reinterpret_cast<const std::uint32_t*>(&address.sin6_addr.s6_addr[12]));
}

bool read_body(httpd_req_t* r, std::string& body, std::size_t limit = kMaxBody) {
  body.clear();
  if (r->content_len > limit) return false;
  body.resize(r->content_len);
  std::size_t got = 0;
  // Two limits (core/body_guard.hpp): fifteen seconds without a byte, because a client that announces a body and sends nothing used to keep the only thread of the server here for ever; and a total
  // one (20 s plus 1 s per KB), so that one byte now and then does not keep that thread either.
  bodyguard::BodyClock pace(esp_timer_get_time(), bodyguard::json_total_us(r->content_len));
  while (got < r->content_len) {
    if (pace.over(esp_timer_get_time())) return false;
    const int n = httpd_req_recv(r, body.data() + got, r->content_len - got);
    if (n == HTTPD_SOCK_ERR_TIMEOUT) { if (pace.stalled(esp_timer_get_time())) return false; continue; }
    if (n <= 0) return false;
    pace.got_data(esp_timer_get_time());
    got += static_cast<std::size_t>(n);
  }
  return true;
}

// What a handler left unread of the body (it refused the request before reading it, or gave up on it) is read away here, with a time limit and before the answer's connection is reused. The
// server's own clean-up would read it with none: a client that sends a byte every few seconds kept the thread of the server for as long as it liked. When the limit passes, the connection is
// closed (an error from the handler does that).
esp_err_t finish_body(httpd_req_t* r, esp_err_t result) {
  if (r->content_len == 0) return result;
  const bool done = bodyguard::drain([r](char* buffer, std::size_t size) { return httpd_req_recv(r, buffer, size); }, [] { return static_cast<std::int64_t>(esp_timer_get_time()); }, HTTPD_SOCK_ERR_TIMEOUT);
  if (done) return result;
  ESP_LOGW(kTag, "a request body was not read to its end in time: the connection is closed");
  return ESP_FAIL;
}

// The body as a JSON object, or an error already sent.
bool read_json(httpd_req_t* r, json::Value& document, std::size_t limit = kMaxBody) {
  std::string body;
  if (!read_body(r, body, limit)) { send_error(r, 413, "too_large"); return false; }
  if (!json::parse(body, document) || !document.is_object()) { send_error(r, 400, "not_json"); return false; }
  return true;
}

// ---- sessions -------------------------------------------------------------------------------------------------------------------

struct Who {
  bool ok = false;
  std::string user;
  auth::Role role = auth::Role::kViewer;
  std::string token;
};

Who authenticate(httpd_req_t* r) {
  Who who;
  who.token = token_of(r);
  if (who.token.empty()) return who;
  std::lock_guard<std::mutex> guard(g_lock);
  const auth::Session* session = g_sessions.touch(who.token, now_ms());
  if (session == nullptr) return who;
  who.ok = true;
  who.user = session->user;
  who.role = session->role;
  return who;
}

// Answers the request with an error and returns false unless the caller is signed in (and an administrator when `admin`).
bool require(httpd_req_t* r, Who& who, bool admin, bool writes) {
  if (store::users_empty()) { send_error(r, 403, "setup_required"); return false; }
  who = authenticate(r);
  if (!who.ok) { send_error(r, 401, "unauthorized"); return false; }
  // A request that changes anything must carry a header a web page from another site cannot add without permission.
  if (writes && header(r, "X-Requested-With") != "armor") { send_error(r, 403, "forbidden"); return false; }
  if (admin && who.role != auth::Role::kAdmin) { send_error(r, 403, "forbidden"); return false; }
  return true;
}

// httpd_resp_set_hdr keeps only a pointer to the header's text, not a copy of it, so that text must stay alive until the response is actually
// sent - which happens back in the caller, after this function has returned. The cookie is therefore written into a string the CALLER owns
// (cookie_out), not one of this function's own locals (one was tried first: the cookie came out as a few bytes of whatever used that stack
// slot next - the login looked to succeed but no browser ever kept a session, found for real on a radar node's own panel).
void start_session(httpd_req_t* r, const std::string& user, auth::Role role, std::string& cookie_out, bool remember = false) {
  std::uint8_t bytes[24];
  random_bytes(bytes, sizeof bytes);
  const std::string token = auth::to_hex(bytes, sizeof bytes);
  {
    std::lock_guard<std::mutex> guard(g_lock);
    g_sessions.create(token, user, role, now_ms(), remember);
  }
  const int max_age = remember ? 30 * 24 * 3600 : 1800;
  cookie_out = cookie_name(r) + "=" + token + "; " + webpolicy::cookie_attributes(is_tls(r), max_age);
  httpd_resp_set_hdr(r, "Set-Cookie", cookie_out.c_str());
}

// ---- handlers -----------------------------------------------------------------------------------------------------------------------

bool web_edit_on() {
  bool on = false;
  store::with_settings([&on](const config::Settings& s) { on = s.web_edit; });
  return on;
}

esp_err_t get_session(httpd_req_t* r) {
  const Who who = authenticate(r);
  std::string node_id, language;   // only the two texts the answer needs, taken under the lock: the whole settings are not copied for every request
  store::with_settings([&](const config::Settings& s) { node_id = s.node_id; language = s.language; });
  const network::Status n = network::status();
  json::Writer w;
  w.begin_object().field("setup", store::users_empty()).field("authenticated", who.ok).field("user", who.ok ? who.user : "").field("role", who.ok ? auth::to_text(who.role) : "")
      .field("node_id", node_id).field("language", language).field("version", version_text()).field("setup_ssid", n.ap_setup ? n.ap_ssid : "").field("mac", n.mac)
      .field("setup_on_screen", true).field("edit", web_edit_on()).field("kind", "hmi").field("board", board::kId).field("cert_sha256", tls_status().fingerprint).field("ethernet", board::kHasEthernet).end_object();
  return send_json(r, 200, w.str());
}

// The node's own limit on wrong passwords per minute (system.login_limit_per_minute: 30 by default, 0 for none), read from the settings each time somebody tries to sign in.
unsigned login_limit() {
  long long limit = 0;
  store::with_settings([&](const config::Settings& s) { limit = s.login_limit_per_minute; });
  return static_cast<unsigned>(limit);
}

// The answer when the node as a whole has seen too many wrong passwords this minute.
esp_err_t send_minute_wait(httpd_req_t* r, unsigned wait_s) {
  json::Writer w;
  w.begin_object().field("error", "too_many_attempts").field("wait_s", static_cast<int>(wait_s)).end_object();
  return send_json(r, 429, w.str());
}

// The first account is made on the screen of the panel, never from a browser.
esp_err_t post_setup(httpd_req_t* r) { return send_error(r, 403, "setup_on_screen"); }

esp_err_t post_login(httpd_req_t* r) {
  // A login or a set-up, like every request that changes something, must carry the header a page from another site cannot add: another site could otherwise sign a person in to an account it chose.
  if (header(r, "X-Requested-With") != "armor") return send_error(r, 403, "forbidden");
  if (store::users_empty()) return send_error(r, 403, "setup_required");
  json::Value in;
  if (!read_json(r, in, bodyguard::kLoginBodyMax)) return ESP_OK;   // nobody has signed in yet: a kilobyte is plenty
  const std::uint32_t source = source_of(r);
  const std::string user = in.string_or("user", ""), password = in.string_or("password", "");
  // Wrong passwords are counted for the person as well as for the address: a guess against one account is slowed down wherever it comes from, and behind the server's proxy (where every
  // request has the same address) one mistyped name does not stop everybody.
  const std::uint32_t person = auth::user_key(user);
  bool blocked = false;
  unsigned blocked_wait = 0, minute_wait = 0;
  {
    std::lock_guard<std::mutex> guard(g_lock);
    const bool address_ok = g_throttle.allowed(source, now_ms()), person_ok = g_user_throttle.allowed(person, now_ms());
    if (!address_ok || !person_ok) {
      const unsigned by_address = address_ok ? 0u : g_throttle.wait_s(source, now_ms()), by_person = person_ok ? 0u : g_user_throttle.wait_s(person, now_ms());
      blocked = true;
      blocked_wait = by_address > by_person ? by_address : by_person;
    } else {
      // However many addresses and names are tried, the node as a whole lets through only so many wrong passwords per minute.
      g_throttle.set_minute_limit(login_limit());
      if (!g_throttle.minute_allowed(now_ms())) minute_wait = g_throttle.minute_wait_s(now_ms());
    }
  }
  if (blocked) {
    json::Writer w;
    w.begin_object().field("error", "too_many_attempts").field("wait_s", static_cast<int>(blocked_wait)).end_object();
    return send_json(r, 429, w.str());
  }
  if (minute_wait != 0) return send_minute_wait(r, minute_wait);
  auth::Role role = auth::Role::kViewer;
  if (!store::user_verify(user, password, role)) {
    {
      std::lock_guard<std::mutex> guard(g_lock);
      g_throttle.failure(source, now_ms());
      g_throttle.minute_failure(now_ms());
      g_user_throttle.failure(person, now_ms());
    }
    return send_error(r, 401, "wrong_credentials");
  }
  {
    std::lock_guard<std::mutex> guard(g_lock);
    g_throttle.success(source);
    g_user_throttle.success(person);
  }
  std::string cookie;
  start_session(r, user, role, cookie, in.bool_or("remember", false));
  return send_ok(r);
}

esp_err_t post_logout(httpd_req_t* r) {
  // Like every request that changes something, it must carry the header a page from another site cannot add: another site could otherwise sign the person out.
  if (header(r, "X-Requested-With") != "armor") return send_error(r, 403, "forbidden");
  const std::string token = token_of(r);
  if (!token.empty()) {
    std::lock_guard<std::mutex> guard(g_lock);
    g_sessions.end(token);
  }
  const std::string expired = cookie_name(r) + "=; " + webpolicy::cookie_attributes(is_tls(r), 0);
  httpd_resp_set_hdr(r, "Set-Cookie", expired.c_str());
  return send_ok(r);
}

esp_err_t get_config(httpd_req_t* r) {
  Who who;
  if (!require(r, who, false, false)) return ESP_OK;
  return send_json(r, 200, api::config_get_json());
}

// The password of the signed-in administrator, asked again; wrong ones are counted like those of a login. False when an error was sent.
bool same_password(httpd_req_t* r, const Who& who, const std::string& password) {
  const std::uint32_t source = source_of(r), person = auth::user_key(who.user);
  bool blocked = false;
  {
    std::lock_guard<std::mutex> guard(g_lock);
    blocked = !g_throttle.allowed(source, now_ms()) || !g_user_throttle.allowed(person, now_ms());
  }
  if (blocked) { send_error(r, 429, "too_many_attempts"); return false; }
  auth::Role role = auth::Role::kViewer;
  const bool good = store::user_verify(who.user, password, role) && role == auth::Role::kAdmin;
  {
    std::lock_guard<std::mutex> guard(g_lock);
    if (good) { g_throttle.success(source); g_user_throttle.success(person); }
    else { g_throttle.failure(source, now_ms()); g_user_throttle.failure(person, now_ms()); }
  }
  if (!good) send_error(r, 403, "wrong_password");   // not 401: the session is still good
  return good;
}

// What a session alone may not do (sensitive_lock.hpp): over HTTPS and with the password again, unless security.sensitive_lock is off. False when an error was sent.
bool sensitive_gate(httpd_req_t* r, const Who& who) {
  bool lock = true;
  store::with_settings([&lock](const config::Settings& s) { lock = s.sensitive_lock; });
  std::string password;
  switch (sensitive::decide(lock, is_tls(r), header(r, sensitive::kPasswordHeader), password)) {
    case sensitive::Verdict::kOpen: return true;
    case sensitive::Verdict::kNeedsHttps: send_error(r, 403, "https_required"); return false;
    case sensitive::Verdict::kNeedsPassword: send_error(r, 403, "password_required"); return false;
    case sensitive::Verdict::kCheckPassword: break;
  }
  return same_password(r, who, password);
}

// The download of the settings. The key that signs the orders of the server is in it only when asked for (?order_key=1).
esp_err_t get_config_export(httpd_req_t* r) {
  Who who;
  if (!require(r, who, true, false)) return ESP_OK;
  if (!sensitive_gate(r, who)) return ESP_OK;
  bool order_key = false;
  char query[48];
  if (httpd_req_get_url_query_str(r, query, sizeof query) == ESP_OK) {
    char value[4];
    order_key = httpd_query_key_value(query, "order_key", value, sizeof value) == ESP_OK && std::strcmp(value, "1") == 0;
  }
  return send_json(r, 200, api::config_export_json(order_key));
}

// The encrypted copy: a passphrase only travels over HTTPS, whatever security.sensitive_lock says.
esp_err_t post_config_export(httpd_req_t* r) {
  Who who;
  if (!require(r, who, true, true)) return ESP_OK;
  if (!sensitive_gate(r, who)) return ESP_OK;
  std::string body;
  json::Value document;
  if (!read_body(r, body)) return send_error(r, 413, "too_large");
  if (!json::parse(body, document) || !document.is_object()) return send_error(r, 400, "not_json");
  const std::string passphrase = document.string_or("passphrase", "");
  if (!passphrase.empty() && !is_tls(r)) return send_error(r, 403, "https_required");
  std::string error;
  const std::string text = settings_file::make(passphrase, error);
  if (text.empty()) return send_error(r, 422, error.c_str());
  return send_json(r, 200, text);
}

esp_err_t post_config_import(httpd_req_t* r) {
  Who who;
  if (!require(r, who, true, true)) return ESP_OK;
  if (!sensitive_gate(r, who)) return ESP_OK;
  std::string body;
  json::Value document;
  if (!read_body(r, body, 48 * 1024)) return send_error(r, 413, "too_large");
  if (!json::parse(body, document) || !document.is_object()) return send_error(r, 400, "not_json");
  const std::string passphrase = document.string_or("passphrase", "");
  if (!passphrase.empty() && !is_tls(r)) return send_error(r, 403, "https_required");
  const std::string file = document.string_or("file", "");
  // a list of networks that would shut out the person who is importing is refused
  const std::string error = settings_file::apply(file, passphrase, [r](const config::Settings& next) {
    return !adminsrc::allowed(source_of(r), next.admin_sources) && !gatewayrescue::admits_source(source_of(r)) ? std::string("would_lock_out") : std::string();
  });
  if (!error.empty()) return send_error(r, 422, error.c_str());
  ESP_LOGI(kTag, "settings imported by \"%s\"", who.user.c_str());
  return send_ok(r, true);
}

esp_err_t put_config(httpd_req_t* r) {
  Who who;
  if (!require(r, who, true, true)) return ESP_OK;
  std::string body;
  if (!read_body(r, body)) return send_error(r, 413, "too_large");
  // A list of networks that would shut out the person who is saving it is refused: they would need a factory reset to come back.
  {
    json::Value document;
    if (json::parse(body, document) && document.is_object()) {
      // Switching a protection off (or replacing the key of the orders) needs the same lock as what it protects.
      sensitive::Protections on;
      store::with_settings([&on](const config::Settings& s) { on = {s.sensitive_lock, s.ota_require_sig, s.control_require_sig, false}; });
      store::with_settings([&on](const config::Settings& s) {
        on.ota_check_board = s.ota_check_board;
        on.ota_require_board_mark = s.ota_require_board_mark;
        on.web_mode = config::to_text(s.web);
        on.admin_sources = s.admin_sources;
      });
      if (sensitive::loosens(document, on) && !sensitive_gate(r, who)) return ESP_OK;
      const json::Value* web = document.get("web");
      if (web != nullptr && web->is_object() && web->get("admin_sources") != nullptr) {
        const std::string wanted = web->string_or("admin_sources", "");
        if (adminsrc::valid_list(wanted) && !adminsrc::allowed(source_of(r), wanted) && !gatewayrescue::admits_source(source_of(r))) return send_error(r, 422, "would_lock_out");
      }
    }
  }
  config::Problems problems;
  bool restart_required = false;
  switch (api::put_config(body, problems, restart_required)) {
    case api::PutResult::kSaved:
      ESP_LOGI(kTag, "settings saved by \"%s\"", who.user.c_str());
      return send_ok(r, restart_required);
    case api::PutResult::kInvalid: {
      json::Writer w;
      w.begin_object().field("error", "invalid").key("problems").raw(api::problems_json(problems)).end_object();
      return send_json(r, 422, w.str());
    }
    case api::PutResult::kStorage: break;
  }
  return send_error(r, 500, "storage");
}

esp_err_t get_wifi_scan(httpd_req_t* r) {
  Who who;
  if (!require(r, who, true, false)) return ESP_OK;
  std::string data, error;
  if (!api::wifi_scan_json(data, error)) return send_error(r, 503, error.empty() ? "scan_failed" : error.c_str());
  return send_json(r, 200, data);
}

esp_err_t get_status(httpd_req_t* r) {
  Who who;
  if (!require(r, who, false, false)) return ESP_OK;
  return send_json(r, 200, status_json());
}

// What the screen is showing right now: the link to the server, the summary it has and the voice assistant. For the page's Overview and for a person who wants to know why the
// screen says what it says.
esp_err_t get_screen(httpd_req_t* r) {
  Who who;
  if (!require(r, who, false, false)) return ESP_OK;
  return send_json(r, 200, api::screen_json());
}

const char* result_code(auth::Result result) {
  switch (result) {
    case auth::Result::kOk: return "ok";
    case auth::Result::kInvalidName: return "invalid_name";
    case auth::Result::kWeakPassword: return "weak_password";
    case auth::Result::kExists: return "exists";
    case auth::Result::kNotFound: return "not_found";
    case auth::Result::kTooMany: return "too_many_users";
    case auth::Result::kLastAdmin: return "last_admin";
    case auth::Result::kWrongPassword: return "wrong_password";
    case auth::Result::kStorage: return "storage";
  }
  return "error";
}

esp_err_t answer_user_result(httpd_req_t* r, auth::Result result) {
  if (result == auth::Result::kOk) return send_ok(r);
  return send_error(r, result == auth::Result::kStorage ? 500 : result == auth::Result::kNotFound ? 404 : (result == auth::Result::kExists || result == auth::Result::kLastAdmin) ? 409 : 422, result_code(result));
}

esp_err_t get_users(httpd_req_t* r) {
  Who who;
  if (!require(r, who, true, false)) return ESP_OK;
  return send_json(r, 200, store::users_json());
}

esp_err_t get_ble_pin(httpd_req_t* r) {
  // The PIN a phone is asked for when it pairs over Bluetooth (see ble_provision.cpp): shown to an administrator only, on demand.
  Who who;
  if (!require(r, who, true, false)) return ESP_OK;
  if (store::setup_code().empty()) return send_json(r, 200, "{\"pin\":null}");
  bool random_pin = false;
  std::string fixed_pin;   // the PIN the operator chose (ble.passkey_mode "fixed"), empty otherwise
  store::with_settings([&](const config::Settings& s) { random_pin = s.ble_passkey == config::BlePasskeyMode::kRandomDisplay; if (s.ble_passkey == config::BlePasskeyMode::kFixed) fixed_pin = s.ble_passkey_pin; });
  if (random_pin) return send_json(r, 200, "{\"pin\":null,\"random\":true}");   // the PIN is made for each pairing and shown only on the node's console
  char pin[12];
  std::snprintf(pin, sizeof pin, "%06u", static_cast<unsigned>(auth::ble_effective_passkey(fixed_pin, store::setup_code())));
  return send_json(r, 200, std::string("{\"pin\":\"") + pin + "\"}");
}

esp_err_t post_user(httpd_req_t* r) {
  Who who;
  if (!require(r, who, true, true)) return ESP_OK;
  json::Value in;
  if (!read_json(r, in)) return ESP_OK;
  const std::string role = in.string_or("role", "viewer");
  if (role != "admin" && role != "viewer") return send_error(r, 422, "invalid_role");
  return answer_user_result(r, store::user_add(in.string_or("name", ""), in.string_or("password", ""), role == "admin" ? auth::Role::kAdmin : auth::Role::kViewer));
}

esp_err_t put_user(httpd_req_t* r, const std::string& name) {
  Who who;
  if (!require(r, who, true, true)) return ESP_OK;
  json::Value in;
  if (!read_json(r, in)) return ESP_OK;
  const std::string role = in.string_or("role", ""), password = in.string_or("password", "");
  // Everything is checked before anything is applied: a role is not changed and then the password refused.
  if (!role.empty() && role != "admin" && role != "viewer") return send_error(r, 422, "invalid_role");
  if (!password.empty() && !auth::valid_password(password)) return send_error(r, 422, "weak_password");
  if (!role.empty()) {
    const auth::Result result = store::user_set_role(name, role == "admin" ? auth::Role::kAdmin : auth::Role::kViewer);
    if (result != auth::Result::kOk) return answer_user_result(r, result);
  }
  if (!password.empty()) {
    const auth::Result result = store::user_set_password(name, password);
    if (result != auth::Result::kOk) return answer_user_result(r, result);
  }
  {
    std::lock_guard<std::mutex> guard(g_lock);
    g_sessions.end_user(name);   // a changed password or role ends that user's sessions
  }
  return send_ok(r);
}

esp_err_t delete_user(httpd_req_t* r, const std::string& name) {
  Who who;
  if (!require(r, who, true, true)) return ESP_OK;
  const auth::Result result = store::user_remove(name);
  if (result == auth::Result::kOk) { std::lock_guard<std::mutex> guard(g_lock); g_sessions.end_user(name); }
  return answer_user_result(r, result);
}

// Anyone signed in may change their own password, with the current one.
esp_err_t put_account(httpd_req_t* r) {
  Who who;
  if (!require(r, who, false, true)) return ESP_OK;
  json::Value in;
  if (!read_json(r, in)) return ESP_OK;
  // The current password is a guess that a stolen session could repeat: wrong ones are counted for the person like those of a login.
  const std::uint32_t person = auth::user_key(who.user);
  bool blocked = false;
  {
    std::lock_guard<std::mutex> guard(g_lock);
    blocked = !g_user_throttle.allowed(person, now_ms());
  }
  if (blocked) return send_error(r, 429, "too_many_attempts");
  auth::Role role;
  if (!store::user_verify(who.user, in.string_or("current", ""), role)) {
    {
      std::lock_guard<std::mutex> guard(g_lock);
      g_user_throttle.failure(person, now_ms());
    }
    return send_error(r, 403, "wrong_password");
  }
  {
    std::lock_guard<std::mutex> guard(g_lock);
    g_user_throttle.success(person);
  }
  const auth::Result result = store::user_set_password(who.user, in.string_or("password", ""));
  if (result != auth::Result::kOk) return answer_user_result(r, result);
  {
    std::lock_guard<std::mutex> guard(g_lock);
    g_sessions.end_user(who.user);
  }
  return send_ok(r);
}

esp_err_t post_reboot(httpd_req_t* r) {
  Who who;
  if (!require(r, who, true, true)) return ESP_OK;
  ESP_LOGI(kTag, "restart requested by \"%s\"", who.user.c_str());
  restart_after(1500);
  return send_ok(r);
}

// Boots the other firmware slot (ota_0 <-> ota_1): the way back to the version that ran before an update, or forward to the one just installed.
// The other slot must hold a firmware of this same node type, and setting it as the boot slot checks the whole image first.
esp_err_t post_ota_switch(httpd_req_t* r) {
  Who who;
  if (!require(r, who, true, true)) return ESP_OK;
  if (!sensitive_gate(r, who)) return ESP_OK;
  if (!github_update::begin_manual_write()) return send_error(r, 409, "ota_busy");   // the slot is being written by an upload, an installation or a copy
  struct Release { ~Release() { github_update::end_manual_write(); } } release;
  if (github_update::on_probation()) return send_error(r, 409, "on_probation");   // the other slot is the way back
  const esp_partition_t* other = esp_ota_get_next_update_partition(nullptr);
  esp_app_desc_t description{};
  if (other == nullptr || esp_ota_get_partition_description(other, &description) != ESP_OK) return send_error(r, 409, "slot_empty");
  if (std::strcmp(description.project_name, esp_app_get_description()->project_name) != 0) return send_error(r, 422, "wrong_firmware");
  const std::string unproved = github_update::switch_refusal(board::kId);   // never an image that is not proved (core/slot_trust.hpp)
  if (!unproved.empty()) return send_error(r, 422, unproved.c_str());
  if (esp_ota_set_boot_partition(other) != ESP_OK) return send_error(r, 500, "ota_boot");
  ESP_LOGW(kTag, "boot slot changed to %s (firmware %s) by \"%s\"; restarting", other->label, description.version, who.user.c_str());
  json::Writer w;
  w.begin_object().field("ok", true).field("restart_required", true).field("slot", other->label).field("version", description.version).end_object();
  restart_after(1500);
  return send_json(r, 200, w.str());
}

esp_err_t get_ota_copy(httpd_req_t* r) {
  Who who;
  if (!require(r, who, true, false)) return ESP_OK;
  const github_update::CopyProgress p = github_update::copy_progress();
  json::Writer w;
  w.begin_object().field("state", p.state).field("done", static_cast<long long>(p.done)).field("total", static_cast<long long>(p.total)).field("error", p.error).field("version", p.version).end_object();
  return send_json(r, 200, w.str());
}

// Copies the firmware that runs into the other slot, so both hold the same version. Nothing is switched and the node does not restart.
esp_err_t post_ota_copy(httpd_req_t* r) {
  Who who;
  if (!require(r, who, true, true)) return ESP_OK;
  if (!sensitive_gate(r, who)) return ESP_OK;
  if (github_update::on_probation()) return send_error(r, 409, "on_probation");
  if (!github_update::start_copy()) return send_error(r, 409, "ota_busy");
  ESP_LOGW(kTag, "copy of the running firmware to the other slot, started by \"%s\"", who.user.c_str());
  json::Writer w;
  w.begin_object().field("ok", true).field("started", true).end_object();
  return send_json(r, 200, w.str());
}

esp_err_t post_factory_reset(httpd_req_t* r) {
  Who who;
  if (!require(r, who, true, true)) return ESP_OK;
  json::Value in;
  if (!read_json(r, in)) return ESP_OK;
  if (in.string_or("confirm", "") != "RESET") return send_error(r, 422, "confirm_required");
  ESP_LOGW(kTag, "factory reset requested by \"%s\"", who.user.c_str());
  if (!store::factory_reset()) return send_error(r, 500, "storage");
  restart_after(1500);
  return send_ok(r, true);
}

// The core dump of the last crash. ONLY an administrator who is logged in to this panel may read it, see it described or erase it: it holds the memory the node had when it crashed, which can
// include a secret. Nothing here is reachable without the session, and the dump is never written to the log.
esp_err_t get_coredump_info(httpd_req_t* r) {
  Who who;
  if (!require(r, who, true, false)) return ESP_OK;
  return send_json(r, 200, node_diag::core_info_json());
}

// The panel's own record of events (setting storage.enabled, off by default), as text. Only an administrator.
esp_err_t get_events_log(httpd_req_t* r) {
  Who who;
  if (!require(r, who, true, false)) return ESP_OK;
  if (!event_store::active()) return send_error(r, 404, "events_log_off");
  const std::string text = event_store::text(64 * 1024);
  security_headers(r);
  httpd_resp_set_status(r, status_line(200));
  httpd_resp_set_type(r, "text/plain; charset=utf-8");
  httpd_resp_set_hdr(r, "Content-Disposition", "attachment; filename=\"panel_events.log\"");
  return httpd_resp_send(r, text.c_str(), static_cast<ssize_t>(text.size()));
}

esp_err_t get_coredump(httpd_req_t* r) {
  Who who;
  if (!require(r, who, true, false)) return ESP_OK;
  ESP_LOGW(kTag, "the core dump is being downloaded by \"%s\"", who.user.c_str());
  return node_diag::send_core_dump(r);
}

esp_err_t post_coredump_erase(httpd_req_t* r) {
  Who who;
  if (!require(r, who, true, true)) return ESP_OK;
  if (!node_diag::erase_core_dump()) return send_error(r, 404, "no_coredump");
  return send_ok(r);
}

esp_err_t get_log(httpd_req_t* r) {
  Who who;
  if (!require(r, who, false, false)) return ESP_OK;
  std::uint32_t from = 0;
  char query[48];
  if (httpd_req_get_url_query_str(r, query, sizeof query) == ESP_OK) {
    char value[16];
    if (httpd_query_key_value(query, "from", value, sizeof value) == ESP_OK) from = static_cast<std::uint32_t>(std::strtoul(value, nullptr, 10));
  }
  std::uint32_t next = 0;
  const std::string text = logbuf::read_from(from, next);
  json::Writer w;
  w.begin_object().field("next", static_cast<long long>(next)).field("text", text).end_object();
  return send_json(r, 200, w.str());
}

// The firmware update: the raw image as the body. The image is checked by the OTA machinery (its own hash) and by its project name
// before the boot partition changes; the new firmware must then come up and mark itself valid, or the boot loader goes back.
// Setting the time by hand (the browser sends its own clock), for a node with no time server. Admins only.
esp_err_t post_time(httpd_req_t* r) {
  Who who;
  if (!require(r, who, true, true)) return ESP_OK;
  json::Value in;
  if (!read_json(r, in)) return ESP_OK;
  const long long seconds = in.integer_or("epoch", -1, 0, 4102444800LL);
  if (seconds < 0 || !clocksync::set_unix(seconds)) return send_error(r, 422, "invalid_time");
  ESP_LOGI(kTag, "clock set by \"%s\"", who.user.c_str());
  return send_ok(r);
}

// The panel is served on two ports (HTTP and HTTPS), each by a thread of its own, and a release can be installed from GitHub at the same time: only ONE write of a firmware image runs at
// any moment (they would write the same partition, and the 2 KiB buffer below is shared), and a second one is told so.
std::atomic<bool> g_ota_writing{false};
struct OtaWriteLock {
  bool held;
  OtaWriteLock() : held(!g_ota_writing.exchange(true)) {}
  ~OtaWriteLock() { if (held) g_ota_writing.store(false); }
  OtaWriteLock(const OtaWriteLock&) = delete;
  OtaWriteLock& operator=(const OtaWriteLock&) = delete;
};

esp_err_t post_ota(httpd_req_t* r) {
  Who who;
  if (!require(r, who, true, true)) return ESP_OK;
  if (!sensitive_gate(r, who)) return ESP_OK;
  const node_control::UploadGuard upload_guard;   // the node does not restart, pause or go to standby in the middle of an upload
  OtaWriteLock writing;
  if (!writing.held) return send_error(r, 409, "ota_busy");
  { const std::string installing = github_update::progress().state; if (installing == "downloading" || installing == "verifying") return send_error(r, 409, "ota_busy"); }
  const std::size_t total = r->content_len;
  if (total < slotfit::kMinImage || total > slotfit::kSafetyCap) return send_error(r, 413, "bad_size");   // the safety cap only: the real limit is the size of the slot, below
  store::snapshot_settings(esp_app_get_description()->version);   // a copy of the settings, for the start to use if the new firmware cannot read them
  // One writer of the slot at a time: an installation from GitHub, a copy of the slot or another upload would write the same flash.
  if (!github_update::begin_manual_write()) return send_error(r, 409, "ota_busy");
  struct Release { ~Release() { github_update::end_manual_write(); } } release;
  const esp_partition_t* target = esp_ota_get_next_update_partition(nullptr);
  if (target == nullptr) return send_error(r, 500, "no_partition");
  if (const std::string fit = slotfit::verdict(total, target->size); !fit.empty()) return send_error(r, fit == "image_too_big_for_slot" ? 413 : 500, fit.c_str());   // the slot is the partition table's to size: nothing is written when the image does not fit
  esp_ota_handle_t handle = 0;
  if (esp_ota_begin(target, total, &handle) != ESP_OK) return send_error(r, 500, "ota_begin");
  github_update::SlotWrite written(target);   // an upload that is cut or refused does not stay able to start
  mbedtls_sha256_context sha;
  mbedtls_sha256_init(&sha);
  mbedtls_sha256_starts(&sha, 0);
  std::vector<std::uint8_t> chunk_buffer(2048);   // of its own: the two servers (80 and 443) run in different tasks
  std::uint8_t* const chunk = chunk_buffer.data();
  std::size_t got = 0;
  bool first = true;
  std::int64_t last_chunk_us = esp_timer_get_time();
  while (got < total) {
    const int n = httpd_req_recv(r, reinterpret_cast<char*>(chunk), chunk_buffer.size() < total - got ? chunk_buffer.size() : total - got);
    if (n == HTTPD_SOCK_ERR_TIMEOUT) { if (esp_timer_get_time() - last_chunk_us > 15000000) { esp_ota_abort(handle); mbedtls_sha256_free(&sha); return send_error(r, 408, "upload_stalled"); } continue; }
    last_chunk_us = esp_timer_get_time();
    if (n <= 0) { esp_ota_abort(handle); mbedtls_sha256_free(&sha); return send_error(r, 400, "upload_interrupted"); }
    if (first) {
      first = false;
      if (chunk[0] != 0xE9) { esp_ota_abort(handle); mbedtls_sha256_free(&sha); return send_error(r, 422, "not_firmware"); }   // the magic byte of an ESP32 image
    }
    if (esp_ota_write(handle, chunk, static_cast<std::size_t>(n)) != ESP_OK) { esp_ota_abort(handle); mbedtls_sha256_free(&sha); return send_error(r, 500, "ota_write"); }
    mbedtls_sha256_update(&sha, chunk, static_cast<std::size_t>(n));
    got += static_cast<std::size_t>(n);
  }
  std::uint8_t digest[32];
  mbedtls_sha256_finish(&sha, digest);
  mbedtls_sha256_free(&sha);
  if (esp_ota_end(handle) != ESP_OK) return send_error(r, 422, "image_invalid");
  esp_app_desc_t description{};
  if (esp_ota_get_partition_description(target, &description) != ESP_OK || std::strcmp(description.project_name, esp_app_get_description()->project_name) != 0) return send_error(r, 422, "wrong_firmware");
  {   // security.ota_require_sig: the manifest of this image, signed with the key of the releases, in the header X-Armor-Signature
    bool signed_only = true;
    store::with_settings([&signed_only](const config::Settings& s) { signed_only = s.ota_require_sig; });
    if (signed_only && !fw_trust::manifest_signature_ok(description.project_name, board::kId, description.version, auth::to_hex(digest, sizeof digest), header(r, "X-Armor-Signature"))) {
      ESP_LOGW(kTag, "firmware upload refused: no valid signature of its manifest in X-Armor-Signature (security.ota_require_sig)");
      return send_error(r, 422, "bad_signature");
    }
  }
  if (esp_ota_set_boot_partition(target) != ESP_OK) return send_error(r, 500, "ota_boot");
  written.accept(auth::to_hex(digest, sizeof digest), header(r, "X-Armor-Signature"));
  ESP_LOGW(kTag, "firmware %s (%u bytes) installed in %s by \"%s\"; restarting", description.version, static_cast<unsigned>(total), target->label, who.user.c_str());
  json::Writer w;
  w.begin_object().field("ok", true).field("restart_required", true).field("version", description.version).field("bytes", static_cast<long long>(total)).field("sha256", auth::to_hex(digest, sizeof digest)).end_object();
  restart_after(2000);
  return send_json(r, 200, w.str());
}

// The GitHub counterpart of post_ota(): checking for a release, and installing it, next to (never instead of) the manual upload above.
std::atomic<bool> g_ota_restart_scheduled{false};   // two web threads and a timer read and set it

// The restart after an installation from GitHub used to be scheduled only when the panel asked how far it was: with the browser closed the new image was set to boot and the node went
// on with the old one until the next restart of any kind (a power cut) switched it, unannounced. Now a timer of its own watches the installation and restarts the node when it is done.
void watch_install(void*) {
  const github_update::Progress p = github_update::progress();
  if (p.state == "done" && !g_ota_restart_scheduled.exchange(true)) restart_after(2500);
}
void start_install_watch() {
  static std::mutex watch_lock;
  std::lock_guard<std::mutex> guard(watch_lock);
  static esp_timer_handle_t timer = nullptr;
  if (timer == nullptr) {
    esp_timer_create_args_t args{};
    args.callback = &watch_install;
    args.name = "ota-watch";
    if (esp_timer_create(&args, &timer) != ESP_OK) return;
  }
  esp_timer_stop(timer);
  esp_timer_start_periodic(timer, 1000000ULL);   // it keeps looking: a new installation starts it again, and a restart ends it
}

// The look for a newer release runs in a task of its own (a TLS request to GitHub takes seconds and the web server has one thread): POST starts it, GET says how it stands.
esp_err_t post_ota_check(httpd_req_t* r) {
  Who who;
  if (!require(r, who, true, true)) return ESP_OK;
  if (!github_update::start_check(board::kId)) return send_error(r, 409, "ota_busy");
  json::Writer w;
  w.begin_object().field("ok", true).field("started", true).end_object();
  return send_json(r, 200, w.str());
}

esp_err_t get_ota_check(httpd_req_t* r) {
  Who who;
  if (!require(r, who, true, false)) return ESP_OK;
  const github_update::CheckProgress progress = github_update::check_progress();
  json::Writer w;
  w.begin_object().field("state", progress.state).field("ok", progress.state == "done");
  if (progress.state == "done") w.field("current_version", esp_app_get_description()->version).field("latest_version", progress.result.latest_version).field("update_available", progress.result.update_available);
  else if (progress.state == "failed") w.field("error", progress.result.error);
  w.end_object();
  return send_json(r, 200, w.str());
}

// The question to the server's store of firmware packages ("is there a version newer than mine?"): POST starts it, in a task of its own, only when somebody presses the button of the panel (never on
// a timer, and nothing is installed from the answer); GET says how it stands. The token the question carries is never given back: the answer holds only the notice.
esp_err_t post_store_check(httpd_req_t* r) {
  Who who;
  if (!require(r, who, true, true)) return ESP_OK;
  store_client::Started started = store_client::Started::kNotReady;
  store::with_settings([&](const config::Settings& s) { started = store_client::ask(s.firmware_store, s.mqtt.ca_pem, std::string(), board::kId, s.node_id); });
  if (started == store_client::Started::kBusy) return send_error(r, 409, "store_busy");
  ESP_LOGI(kTag, "the store of firmware packages was asked about, started by \"%s\" (%s)", who.user.c_str(), started == store_client::Started::kStarted ? "asking" : "not asked: the settings do not allow it");
  json::Writer w;
  w.begin_object().field("ok", true).field("started", started == store_client::Started::kStarted).end_object();
  return send_json(r, 200, w.str());
}

esp_err_t get_store_check(httpd_req_t* r) {
  Who who;
  if (!require(r, who, false, false)) return ESP_OK;
  return send_json(r, 200, store_client::notice_json());
}

// The install runs in a task of its own (the download takes a while): this only starts it and the panel asks how far it is.
esp_err_t post_ota_install(httpd_req_t* r) {
  Who who;
  if (!require(r, who, true, true)) return ESP_OK;
  // The task looks for the newest release and installs it: the request is answered at once.
  if (g_ota_writing.load()) return send_error(r, 409, "ota_busy");
  if (!github_update::start_latest(board::kId)) return send_error(r, 409, "ota_busy");
  ESP_LOGW(kTag, "installing the newest firmware from GitHub, started by \"%s\"", who.user.c_str());
  g_ota_restart_scheduled = false;
  start_install_watch();
  json::Writer w;
  w.begin_object().field("ok", true).field("started", true).end_object();
  return send_json(r, 200, w.str());
}

esp_err_t get_ota_progress(httpd_req_t* r) {
  Who who;
  if (!require(r, who, true, false)) return ESP_OK;
  const github_update::Progress p = github_update::progress();
  // Once the new image is set to boot the node restarts, a moment after the panel has been told.
  if (p.state == "done" && !g_ota_restart_scheduled.exchange(true)) restart_after(2500);
  json::Writer w;
  w.begin_object().field("state", p.state).field("got", static_cast<long long>(p.got)).field("total", static_cast<long long>(p.total));
  if (!p.error.empty()) w.field("error", p.error);
  if (!p.version.empty()) w.field("version", p.version);
  w.end_object();
  return send_json(r, 200, w.str());
}

// The set-up reads the fingerprint of the certificate the server presents; the person compares it with the server's and saves it, and from then on the panel requires it.
esp_err_t post_server_fingerprint(httpd_req_t* r) {
  Who who;
  if (!require(r, who, true, true)) return ESP_OK;
  json::Value in;
  if (!read_json(r, in)) return ESP_OK;
  std::string host;
  long long port = 0;
  store::with_settings([&](const config::Settings& s) { host = s.server.host; port = s.server.port; });
  if (const json::Value* typed = in.get("host"); typed != nullptr && typed->is_string()) host = typed->text;
  port = in.integer_or("port", port, 1, 65535);
  if (host.empty() || !net::valid_host(host)) return send_error(r, 422, "invalid_host");
  std::string error;
  const std::string fingerprint = server_link::probe_fingerprint(host, static_cast<int>(port), error);
  if (fingerprint.empty()) return send_error(r, 502, error.empty() ? "no_certificate" : error.c_str());
  json::Writer w;
  w.begin_object().field("ok", true).field("cert_sha256", fingerprint).end_object();
  return send_json(r, 200, w.str());
}

// ---- dispatch -----------------------------------------------------------------------------------------------------------------------

esp_err_t api_handler(httpd_req_t* r) {
  const std::string uri = r->uri;
  const std::string path = uri.substr(0, uri.find('?'));
  const std::string prefix = "/api/v1/";
  if (path.compare(0, prefix.size(), prefix) != 0) return send_error(r, 404, "not_found");
  const std::string route = path.substr(prefix.size());
  const int method = r->method;
  // The panel is for the house (or a VPN into it): a request from another network is refused, except the public look at the node's identity. A port opened by mistake on the router
  // therefore does not let the Internet try passwords here.
  if (!(method == HTTP_GET && route == "session")) {
    const auto source = source_of(r);
    bool allowed = false;
    store::with_settings([&](const config::Settings& s) { allowed = adminsrc::allowed(source, s.admin_sources); });
    if (!allowed && !gatewayrescue::admits_source(source)) return send_error(r, 403, "outside_network");
  }
  // While changes from the web are off the pages only read; the secrets of the node are not handed out either.
  if (webaccess::needs_edit(method == HTTP_GET, route) && !web_edit_on()) return send_error(r, 403, "edit_off");
  if (method == HTTP_GET) {
    if (route == "session") return get_session(r);
    if (route == "status") return get_status(r);
    if (route == "wifi/scan") return get_wifi_scan(r);
    if (route == "config") return get_config(r);
    if (route == "config/export") return get_config_export(r);
    if (route == "screen") return get_screen(r);
    if (route == "users") return get_users(r);
    if (route == "ble-pin") return get_ble_pin(r);
    if (route == "log") return get_log(r);
    if (route == "coredump") return get_coredump(r);
    if (route == "events-log") return get_events_log(r);
    if (route == "coredump/info") return get_coredump_info(r);
    if (route == "ota/check") return get_ota_check(r);
    if (route == "store/check") return get_store_check(r);
    if (route == "ota/progress") return get_ota_progress(r);
    if (route == "ota/copy") return get_ota_copy(r);
  } else if (method == HTTP_POST) {
    if (route == "setup") return post_setup(r);
    if (route == "config/export") return post_config_export(r);
    if (route == "config/import") return post_config_import(r);
    if (route == "login") return post_login(r);
    if (route == "logout") return post_logout(r);
    if (route == "users") return post_user(r);
    if (route == "reboot") return post_reboot(r);
    if (route == "factory-reset") return post_factory_reset(r);
    if (route == "ota") return post_ota(r);
    if (route == "coredump/erase") return post_coredump_erase(r);
    if (route == "ota/switch") return post_ota_switch(r);
    if (route == "ota/copy") return post_ota_copy(r);
    if (route == "ota/install") return post_ota_install(r);
    if (route == "ota/check") return post_ota_check(r);
    if (route == "store/check") return post_store_check(r);
    if (route == "time") return post_time(r);
    if (route == "server/fingerprint") return post_server_fingerprint(r);
  } else if (method == HTTP_PUT) {
    if (route == "config") return put_config(r);
    if (route == "account") return put_account(r);
    if (route.compare(0, 6, "users/") == 0) return put_user(r, route.substr(6));
  } else if (method == HTTP_DELETE) {
    if (route.compare(0, 6, "users/") == 0) return delete_user(r, route.substr(6));
  }
  return send_error(r, 404, "not_found");
}

// A request that does not end is said (req_watch.hpp).
esp_err_t watched_api_handler(httpd_req_t* r) { return finish_body(r, reqwatch::run(r, is_tls(r), api_handler)); }

esp_err_t page_answer(httpd_req_t* r) {
  const std::string uri = r->uri;
  if (uri == "/app.js") return send_asset(r, app_js_gz_start, app_js_gz_end, "text/javascript");
  if (uri == "/style.css") return send_asset(r, style_css_gz_start, style_css_gz_end, "text/css");
  return send_asset(r, index_html_gz_start, index_html_gz_end, "text/html");
}

esp_err_t page_handler(httpd_req_t* r) { return finish_body(r, page_answer(r)); }

// In https mode the plain-HTTP port sends the browser to the same address over HTTPS, while the HTTPS server runs; without it the panel stays on plain HTTP.
esp_err_t redirect_answer(httpd_req_t* r) {
  const std::string location = webpolicy::redirect_location(header(r, "Host"), r->uri);
  if (location.empty()) return send_error(r, 400, "bad_host");
  httpd_resp_set_status(r, "308 Permanent Redirect");
  httpd_resp_set_hdr(r, "Location", location.c_str());
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  return httpd_resp_send(r, nullptr, 0);
}

std::atomic<bool> g_https_up{false}, g_http_up{false};

// Every request of the plain server in https mode comes here: which of the two answers is decided each time.
esp_err_t redirect_handler(httpd_req_t* r) {
  if (g_https_up.load()) return finish_body(r, redirect_answer(r));
  const std::string uri = r->uri;
  if (uri.compare(0, 5, "/api/") == 0) return watched_api_handler(r);
  return page_handler(r);
}

void register_handlers(httpd_handle_t server, bool redirect_only) {
  const httpd_method_t methods[] = {HTTP_GET, HTTP_POST, HTTP_PUT, HTTP_DELETE};
  if (redirect_only) {
    for (httpd_method_t method : methods) {
      httpd_uri_t any{};
      any.uri = "/*";
      any.method = method;
      any.handler = redirect_handler;
      httpd_register_uri_handler(server, &any);
    }
    return;
  }
  for (httpd_method_t method : methods) {
    httpd_uri_t api{};
    api.uri = "/api/*";
    api.method = method;
    api.handler = watched_api_handler;
    httpd_register_uri_handler(server, &api);
  }
  for (const char* path : {"/", "/app.js", "/style.css"}) {
    httpd_uri_t page{};
    page.uri = path;
    page.method = HTTP_GET;
    page.handler = page_handler;
    httpd_register_uri_handler(server, &page);
  }
}

void restart_now(void*) { network::disconnect_before_restart(); esp_restart(); }
}  // namespace

void restart_after(unsigned delay_ms) {
  static std::mutex timer_lock;   // two handlers may ask at once: the timer is made once and started by one of them at a time
  std::lock_guard<std::mutex> guard(timer_lock);
  static esp_timer_handle_t timer = nullptr;
  if (timer == nullptr) {
    esp_timer_create_args_t args{};
    args.callback = &restart_now;
    args.name = "restart";
    if (esp_timer_create(&args, &timer) != ESP_OK) { esp_restart(); return; }
  }
  esp_timer_stop(timer);
  esp_timer_start_once(timer, static_cast<std::uint64_t>(delay_ms) * 1000ULL);
}

TlsStatus tls_status() {
  TlsStatus s;
  s.mode = to_text(g_wanted_mode.load());
  s.running = g_https_up.load();
  s.fingerprint = g_material.sha256;
  return s;
}

Access access() {
  Access a;
  a.state = g_state.load();
  a.http = g_http_up.load();
  a.https = g_https_up.load();
  return a;
}

namespace {
// The two servers, each on its own: plain HTTP first, since it costs far less memory and must not depend on the other.
bool start_http(config::WebMode mode) {
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.stack_size = 16384;   // a node of the family overflowed 10240 once its settings had grown
  config.max_uri_handlers = 12;
  config.max_open_sockets = 4;
  config.lru_purge_enable = true;
  config.open_fn = nodeguard::http_open_gate;   // no new connection while the internal memory is short (the guard)
  config.recv_wait_timeout = 10;
  config.send_wait_timeout = 10;
  config.uri_match_fn = httpd_uri_match_wildcard;
  if (httpd_start(&g_server, &config) != ESP_OK) { g_server = nullptr; ESP_LOGE(kTag, "the web server could not be started"); return false; }
  register_handlers(g_server, webpolicy::http_redirects(mode));
  g_http_up.store(true);
  ESP_LOGI(kTag, "the panel is on port 80 (HTTP)");
  return true;
}

bool start_https() {
  httpd_ssl_config_t ssl = HTTPD_SSL_CONFIG_DEFAULT();
  ssl.httpd.stack_size = 18432;   // the TLS handshake of a login needs most of it, and the settings it reads and writes grow with each version
  ssl.httpd.max_uri_handlers = 12;
  ssl.httpd.max_open_sockets = 4;
  ssl.httpd.lru_purge_enable = true;
  ssl.httpd.open_fn = nodeguard::http_open_gate;   // no new connection while the internal memory is short (the guard)
  ssl.httpd.recv_wait_timeout = 10;
  ssl.httpd.send_wait_timeout = 10;
  ssl.httpd.ctrl_port = 32769;   // the plain server keeps the default control port
  ssl.httpd.uri_match_fn = httpd_uri_match_wildcard;
  ssl.servercert = reinterpret_cast<const uint8_t*>(g_material.certificate_pem.data());
  ssl.servercert_len = g_material.certificate_pem.size();
  ssl.prvtkey_pem = reinterpret_cast<const uint8_t*>(g_material.key_pem.data());
  ssl.prvtkey_len = g_material.key_pem.size();
  if (httpd_ssl_start(&g_tls_server, &ssl) != ESP_OK) {
    g_tls_server = nullptr;
    ESP_LOGE(kTag, "the HTTPS server could not be started: the panel stays on plain HTTP");
    return false;
  }
  register_handlers(g_tls_server, false);
  g_https_up.store(true);
  ESP_LOGI(kTag, "the panel is also on port 443 (HTTPS), certificate SHA-256 %s", g_material.sha256.c_str());
  return true;
}

void stop_servers() {
  g_https_up.store(false);
  g_http_up.store(false);
  if (g_tls_server != nullptr) httpd_ssl_stop(g_tls_server);
  g_tls_server = nullptr;
  if (g_server != nullptr) httpd_stop(g_server);
  g_server = nullptr;
}

// What the settings ask for, against what runs. Called by start() and then by the web-access task only, so no lock is needed for the handles.
void apply() {
  bool enabled = true;
  config::WebMode mode = config::WebMode::kBoth;
  store::with_settings([&](const config::Settings& s) { enabled = s.web_enabled; mode = s.web; });
  if (!enabled || mode != g_wanted_mode.load()) stop_servers();
  g_wanted_mode.store(mode);
  const bool wants_https = enabled && webpolicy::serves_https(mode);
  const bool missing = (enabled && !g_http_up.load()) || (wants_https && !g_https_up.load());
  const std::int64_t now = esp_timer_get_time() / 1000;
  const bool due = g_state.load() == webaccess::State::kOff || now - g_tried_ms >= static_cast<std::int64_t>(webaccess::kRetryMs);
  if (!enabled) { g_state.store(webaccess::State::kOff); return; }
  if (!missing) { g_state.store(webaccess::State::kOk); return; }
  if (!due) return;
  g_tried_ms = now;
  const bool http_memory = webaccess::may_start_http(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  if (!g_http_up.load() && http_memory) start_http(mode);
  bool https_memory = true;
  if (wants_https && !g_https_up.load() && g_http_up.load() && g_certificate) {
    https_memory = webaccess::may_start_https(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (https_memory) start_https();
  }
  g_state.store(webaccess::judge(enabled, mode, g_http_up.load(), g_https_up.load(), g_certificate, http_memory, https_memory));
}

void access_task(void*) {
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(2000));
    apply();
  }
}
}  // namespace

bool start(const config::Settings& settings) {
  g_wanted_mode.store(settings.web);
  reqwatch::start();
  // The certificate is made the first time (a second or two) and kept; it is made here, on the big stack of the main task, whatever the switch says now. Without one the node stays on plain HTTP.
  g_certificate = tlscert::load_or_create(settings.node_id, g_material);
  apply();
  // httpd_ssl_start reads the key on the stack of its caller
  if (xTaskCreate(access_task, "web-access", 8192, nullptr, 2, nullptr) != pdPASS) ESP_LOGE(kTag, "no task for the web access: a change of its switch needs a restart");
  // true when the web access does what was asked of it (a switched-off one does): the confirmation of a new firmware asks this
  return !settings.web_enabled || g_http_up.load();
}

}  // namespace armor::web
