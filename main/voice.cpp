// ARMOR-NODE-HMI - the voice task (see voice.hpp).
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include "voice.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstring>
#include <mutex>
#include <vector>
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mbedtls/base64.h"
#include "audio.hpp"
#include "core/json.hpp"
#include "core/speech_end.hpp"
#include "core/voice_answer.hpp"
#include "core/voice_multipart.hpp"
#include "core/wake_stream.hpp"
#include "core/wake_local.hpp"
#include "core/voice_challenge.hpp"
#include "core/board_s3.hpp"

namespace armor::voice_task {
namespace {
constexpr char kTag[] = "armor-voice";
constexpr std::size_t kMaxReplyBytes = 320 * 1024;   // the service sends at most 200 KB of audio, which is about 267 KB as base64, and the words

std::mutex g_lock;
voice::Session g_session;
voice::BinaryTurnPolicy g_binary;   // under g_lock: whether the binary request is tried (the setting) and whether the server refused it lately
config::Settings& g_settings = *new config::Settings();   // in the heap, so in the external RAM where there is one (never used by DMA or an interrupt)
std::string g_reply, g_failure;
voice::ChallengeShown g_challenge;   // under g_lock: the number of the spoken challenge while it is to be shown (core/voice_challenge.hpp)
std::atomic<bool> g_stop_recording{false};
armor::wake::Gate g_gate;   // under g_lock: when the next piece of sound may go to the wake word detector (core/wake_stream.hpp)
// The detector of the wake word on the panel (core/wake_local.hpp). None is linked yet: the model trained by the owner and the TFLite Micro runtime are not in this firmware, so with voice.wake_local on
// the panel keeps asking the service. When one exists it is set here once, before start(), and the local listening takes over without any other change.
armor::wake_local::Detector* g_local_detector = nullptr;
armor::wake_local::Listener* g_local_listener = nullptr;   // made on first use, in the heap; no sound is kept in it beyond one frame of 80 ms
std::int16_t* g_wake_buffer = nullptr;   // one piece of the microphone in external RAM, only while the wake word is on
TaskHandle_t g_task = nullptr;

std::uint32_t now_ms() { return static_cast<std::uint32_t>(esp_timer_get_time() / 1000); }

struct Reply {
  int status = 0;
  std::string body;
  bool overflow = false;   // the answer was longer than the panel keeps: it is refused whole, never read with a piece missing
  std::string content_type;
};

esp_err_t on_event(esp_http_client_event_t* event) {
  Reply* reply = static_cast<Reply*>(event->user_data);
  if (event->event_id == HTTP_EVENT_ON_HEADER && reply != nullptr && event->header_key != nullptr && event->header_value != nullptr) {
    std::string key = event->header_key;
    for (char& c : key) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (key == "content-type") reply->content_type = event->header_value;
  } else if (event->event_id == HTTP_EVENT_ON_DATA && reply != nullptr && event->data != nullptr && !reply->overflow) {
    if (reply->body.size() + static_cast<std::size_t>(event->data_len) > kMaxReplyBytes) { reply->overflow = true; reply->body.clear(); }
    else reply->body.append(static_cast<const char*>(event->data), static_cast<std::size_t>(event->data_len));
  }
  return ESP_OK;
}

std::string turn_url(const config::Settings& s) { return s.voice.url + (s.voice.url.back() == '/' ? "v1/turn" : "/v1/turn"); }

void fill_common(esp_http_client_config_t& config, const std::string& url, Reply* reply, const config::Settings& s) {
  config.url = url.c_str();
  config.method = HTTP_METHOD_POST;
  config.timeout_ms = 12000;
  config.event_handler = on_event;
  config.user_data = reply;
  if (s.voice.url.rfind("https://", 0) == 0) config.crt_bundle_attach = esp_crt_bundle_attach;
}

// The older request: the whole body is the audio, the answer is JSON with the spoken reply as base64.
void send_raw(const std::int16_t* samples, std::size_t count, const config::Settings& s, Reply& reply) {
  const std::string url = turn_url(s);
  esp_http_client_config_t config{};
  fill_common(config, url, &reply, s);
  esp_http_client_handle_t client = esp_http_client_init(&config);
  if (client == nullptr) return;
  esp_http_client_set_header(client, "Content-Type", "audio/L16;rate=16000");
  esp_http_client_set_header(client, "X-Armor-Language", s.language.c_str());
  { const std::string panel = armor::voice::panel_header_value(s.node_id); if (!panel.empty()) esp_http_client_set_header(client, "X-Armor-Panel", panel.c_str()); }   // which panel spoke; the client keeps its own copy
  if (!s.voice.token.empty()) esp_http_client_set_header(client, "X-Armor-Voice-Token", s.voice.token.c_str());   // the service answers nobody without it
  esp_http_client_set_post_field(client, reinterpret_cast<const char*>(samples), static_cast<int>(count * sizeof(std::int16_t)));
  const esp_err_t result = esp_http_client_perform(client);
  reply.status = result == ESP_OK ? esp_http_client_get_status_code(client) : 0;
  esp_http_client_cleanup(client);
}

bool write_all(esp_http_client_handle_t client, const char* data, std::size_t size) {
  while (size > 0) {
    const int written = esp_http_client_write(client, data, static_cast<int>(std::min<std::size_t>(size, 4096)));
    if (written <= 0) return false;
    data += written;
    size -= static_cast<std::size_t>(written);
  }
  return true;
}

// The binary request (core/voice_multipart.hpp): a meta part and the audio as raw bytes, streamed from the recording without a second copy; the spoken answer is asked for as a part
// of a multipart/mixed answer. Status 0 when the server could not be reached.
void send_binary(const std::int16_t* samples, std::size_t count, const config::Settings& s, Reply& reply) {
  const std::uint8_t* audio = reinterpret_cast<const std::uint8_t*>(samples);
  const std::size_t audio_bytes = count * sizeof(std::int16_t);
  voice::RequestFraming framing;
  // a boundary the recording does not hold (a chance of about one in 2^96, checked all the same)
  bool built = false;
  for (int attempt = 0; attempt < 4 && !built; ++attempt) {
    const std::string boundary = voice::make_boundary(esp_random(), esp_random(), esp_random());
    if (voice::audio_holds(audio, audio_bytes, "--" + boundary)) continue;
    built = voice::build_request_framing(boundary, s.language, voice::ReplyAudio::kBinary, framing);
  }
  if (!built) return;
  const std::string url = turn_url(s);
  esp_http_client_config_t config{};
  fill_common(config, url, &reply, s);
  esp_http_client_handle_t client = esp_http_client_init(&config);
  if (client == nullptr) return;
  esp_http_client_set_header(client, "Content-Type", framing.content_type.c_str());
  esp_http_client_set_header(client, "X-Armor-Language", s.language.c_str());   // a server that does not read the meta part still knows the language
  { const std::string panel = armor::voice::panel_header_value(s.node_id); if (!panel.empty()) esp_http_client_set_header(client, "X-Armor-Panel", panel.c_str()); }   // which panel spoke; the client keeps its own copy
  if (!s.voice.token.empty()) esp_http_client_set_header(client, "X-Armor-Voice-Token", s.voice.token.c_str());
  const int total = static_cast<int>(framing.head.size() + audio_bytes + framing.tail.size());
  bool sent = esp_http_client_open(client, total) == ESP_OK;
  sent = sent && write_all(client, framing.head.data(), framing.head.size()) && write_all(client, reinterpret_cast<const char*>(audio), audio_bytes) && write_all(client, framing.tail.data(), framing.tail.size());
  if (sent && esp_http_client_fetch_headers(client) >= 0) {
    reply.status = esp_http_client_get_status_code(client);
    char chunk[2048];
    for (;;) {
      const int got = esp_http_client_read(client, chunk, sizeof chunk);
      if (got < 0) { reply.status = 0; break; }
      if (got == 0) break;
      if (reply.body.size() + static_cast<std::size_t>(got) > kMaxReplyBytes) { reply.overflow = true; reply.body.clear(); break; }
      reply.body.append(chunk, static_cast<std::size_t>(got));
    }
  }
  esp_http_client_close(client);
  esp_http_client_cleanup(client);
}

// Reads the JSON answer (the older form, or a server that answered JSON to the binary request) into the words and the spoken reply.
bool take_json_answer(const Reply& reply, std::string& heard, std::string& reply_text, std::string& challenge, std::vector<std::int16_t>& reply_audio, std::string& failure) {
  armor::voice::Answer answer;
  if (!armor::voice::parse_answer(reply.body, answer)) { failure = "bad_answer"; return false; }   // the audio is taken out by hand: the JSON reader refuses documents over 64 KB
  heard = answer.heard;
  reply_text = answer.reply;
  challenge = answer.challenge;
  const std::string& audio = answer.audio_base64;
  if (!audio.empty()) {
    std::vector<unsigned char> bytes(audio.size());
    std::size_t written = 0;
    if (mbedtls_base64_decode(bytes.data(), bytes.size(), &written, reinterpret_cast<const unsigned char*>(audio.data()), audio.size()) != 0) { failure = "bad_audio"; return false; }
    reply_audio.resize(written / 2);
    std::memcpy(reply_audio.data(), bytes.data(), reply_audio.size() * 2);
  }
  return true;
}

// Reads the multipart/mixed answer: the words in one part and the spoken reply, raw, in the other.
bool take_binary_answer(const Reply& reply, std::string& heard, std::string& reply_text, std::string& challenge, std::vector<std::int16_t>& reply_audio, std::string& failure) {
  armor::voice::BinaryAnswer answer;
  armor::voice::Refusal why;
  if (!armor::voice::parse_reply(reply.content_type, reply.body, armor::voice::kMaxReplyAudioBytes, answer, why)) { failure = why.status == 413 ? "reply_too_long" : "bad_answer"; return false; }
  heard = answer.heard;
  reply_text = answer.reply;
  challenge = answer.challenge;
  reply_audio.resize(answer.audio.size() / 2);
  if (!answer.audio.empty()) std::memcpy(reply_audio.data(), answer.audio.data(), reply_audio.size() * 2);
  return true;
}

bool is_multipart_mixed(const std::string& content_type) {
  std::string lower = content_type.substr(0, 15);
  for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return lower == "multipart/mixed";
}

// Sends the audio, gets the reply. False with a short code in `failure` when the service did not answer well. The binary request is tried first (unless the setting turned it off or the
// server refused it lately); a 415, 400 or 422 sends the same recording the older way at once, so the person does not speak twice.
bool ask_service(const std::int16_t* samples, std::size_t count, const config::Settings& s, std::string& heard, std::string& reply_text, std::string& challenge, std::vector<std::int16_t>& reply_audio, std::string& failure) {
  bool try_binary;
  { std::lock_guard<std::mutex> guard(g_lock); try_binary = g_binary.should_try(now_ms()); }
  Reply reply;
  bool binary_used = false;
  if (try_binary) {
    send_binary(samples, count, s, reply);
    binary_used = true;
    if (armor::voice::BinaryTurnPolicy::refuses_binary(reply.status)) {
      ESP_LOGW(kTag, "the server does not take the binary request: sending the recording the older way");
      { std::lock_guard<std::mutex> guard(g_lock); g_binary.on_refused(now_ms()); }
      reply = Reply();
      binary_used = false;
    }
  }
  if (!binary_used) send_raw(samples, count, s, reply);
  if (reply.status == 0) { failure = "no_answer"; return false; }
  if (reply.status != 200) { failure = "service_error"; return false; }
  if (reply.overflow) { failure = "reply_too_long"; return false; }
  if (binary_used) { std::lock_guard<std::mutex> guard(g_lock); g_binary.on_accepted(); }
  const bool ok = binary_used && is_multipart_mixed(reply.content_type) ? take_binary_answer(reply, heard, reply_text, challenge, reply_audio, failure) : take_json_answer(reply, heard, reply_text, challenge, reply_audio, failure);
  if (!ok) return false;
  if (reply_text.empty() && reply_audio.empty()) { failure = "empty_reply"; return false; }
  return true;
}

std::string wake_url(const config::Settings& s) { return s.voice.url + (s.voice.url.back() == '/' ? "v1/wake" : "/v1/wake"); }

// One round of the wake word: listen for one piece of sound (a second), ask the voice service whether the word ended in it and, if it did, start a turn as a touch on the microphone would.
// Nothing is kept on the panel; a service that is off, away or slow is asked less and less often (core/wake_stream.hpp). The service has its own switch (ARMOR_WAKE_WORD) and answers 403 while it is off.
void wake_round() {
  constexpr std::size_t kSamples = armor::wake::kRate * armor::wake::kDefaultMs / 1000;
  if (g_wake_buffer == nullptr) g_wake_buffer = static_cast<std::int16_t*>(heap_caps_malloc(kSamples * sizeof(std::int16_t), MALLOC_CAP_SPIRAM));
  if (g_wake_buffer == nullptr) return;
  const std::size_t heard = audio::record(g_wake_buffer, kSamples, [] {
    std::lock_guard<std::mutex> guard(g_lock);
    return g_session.state() == voice::State::kIdle;   // a touch, an alarm or a turn started some other way ends the listening at once
  });
  if (heard < kSamples) return;
  // Only the few strings the request needs are copied (not the whole settings: this task's stack is small, see tests/check_task_safety.py).
  std::string url, token, language, panel;
  {
    std::lock_guard<std::mutex> guard(g_lock);
    url = wake_url(g_settings);
    token = g_settings.voice.token;
    language = g_settings.language;
    panel = armor::voice::panel_header_value(g_settings.node_id);
  }
  Reply reply;
  esp_http_client_config_t config{};
  config.url = url.c_str();
  config.method = HTTP_METHOD_POST;
  config.timeout_ms = 4000;
  config.event_handler = on_event;
  config.user_data = &reply;
  if (url.rfind("https://", 0) == 0) config.crt_bundle_attach = esp_crt_bundle_attach;
  esp_http_client_handle_t client = esp_http_client_init(&config);
  bool ok = false, woke = false;
  if (client != nullptr) {
    esp_http_client_set_header(client, "Content-Type", "audio/L16;rate=16000");
    esp_http_client_set_header(client, "X-Armor-Language", language.c_str());
    if (!panel.empty()) esp_http_client_set_header(client, "X-Armor-Panel", panel.c_str());
    if (!token.empty()) esp_http_client_set_header(client, "X-Armor-Voice-Token", token.c_str());
    esp_http_client_set_post_field(client, reinterpret_cast<const char*>(g_wake_buffer), static_cast<int>(kSamples * sizeof(std::int16_t)));
    const esp_err_t result = esp_http_client_perform(client);
    ok = result == ESP_OK && esp_http_client_get_status_code(client) == 200 && !reply.overflow && armor::wake::parse_answer(reply.body, woke);
    esp_http_client_cleanup(client);
  }
  std::lock_guard<std::mutex> guard(g_lock);
  g_gate.result(ok, ok && woke, now_ms());
  if (ok && woke && g_session.state() == voice::State::kIdle) g_session.on_event(voice::Event::kWake, now_ms());
}

// One round of the wake word heard on the panel: listen for 320 ms, give the sound to the local detector and, if it completes a wake, start a turn as a touch would. Nothing is sent anywhere.
void local_wake_round() {
  constexpr std::size_t kSamples = armor::wake_local::kFrameSamples * 4;
  if (g_local_detector == nullptr) return;
  if (g_local_listener == nullptr) g_local_listener = new armor::wake_local::Listener(g_local_detector, armor::wake_local::Trigger());
  if (g_wake_buffer == nullptr) g_wake_buffer = static_cast<std::int16_t*>(heap_caps_malloc(armor::wake::kRate * armor::wake::kDefaultMs / 1000 * sizeof(std::int16_t), MALLOC_CAP_SPIRAM));
  if (g_wake_buffer == nullptr) return;
  const std::size_t heard = audio::record(g_wake_buffer, kSamples, [] {
    std::lock_guard<std::mutex> guard(g_lock);
    return g_session.state() == voice::State::kIdle;
  });
  if (heard < kSamples) return;
  const bool woke = g_local_listener->feed(g_wake_buffer, kSamples, now_ms());
  std::lock_guard<std::mutex> guard(g_lock);
  if (woke) g_gate.result(true, true, now_ms());   // the panel is left alone for a while after a wake
  if (woke && g_session.state() == voice::State::kIdle) g_session.on_event(voice::Event::kWake, now_ms());
}

// One whole turn, run by the task: record, send, speak. The session decides the order; a touch (cancel) ends it at any step.
void run_turn() {
  config::Settings s;
  {
    std::lock_guard<std::mutex> guard(g_lock);
    s = g_settings;
  }
  const std::size_t capacity = static_cast<std::size_t>(s.voice.listen_s) * board::kAudioSampleRate;
  std::int16_t* buffer = static_cast<std::int16_t*>(heap_caps_malloc(capacity * sizeof(std::int16_t), MALLOC_CAP_SPIRAM));
  if (buffer == nullptr) { std::lock_guard<std::mutex> guard(g_lock); g_session.on_event(voice::Event::kFailure, now_ms(), "memory"); return; }
  g_stop_recording = false;
  const std::uint32_t urgent_before = audio::urgent_count();
  // The end of the request is found from the level of the sound (core/speech_end.hpp) when the settings ask for it (voice.end_of_speech); else the recording runs to the time or to a second touch.
  armor::hmi::SpeechEnd speech_end(s.voice.end_of_speech, board::kAudioSampleRate);
  bool no_speech_heard = false;
  const std::size_t heard_samples = audio::record(buffer, capacity, [] {
    std::lock_guard<std::mutex> guard(g_lock);
    return g_session.still(voice::State::kListening, now_ms()) && !g_stop_recording;   // the time limit of listening is applied here too: this task cannot call tick() while it records
  }, [&](const std::int16_t* frame, std::size_t count) {
    if (!s.voice.end_of_speech.enabled) return true;
    const armor::hmi::SpeechVerdict verdict = speech_end.feed(frame, count);
    if (verdict == armor::hmi::SpeechVerdict::kNoSpeech) no_speech_heard = true;
    return verdict == armor::hmi::SpeechVerdict::kContinue;
  });
  {
    std::lock_guard<std::mutex> guard(g_lock);
    if (!g_session.finish_listening(now_ms())) { heap_caps_free(buffer); return; }   // cancelled while it listened
    // the siren of an alarm cut the recording: the conversation ends and the speaker is the alarm's
    if (audio::urgent_count() != urgent_before) { g_session.on_event(voice::Event::kTouch, now_ms()); heap_caps_free(buffer); return; }
  }
  std::string heard, reply_text, challenge, failure;
  std::vector<std::int16_t> reply_audio;
  const bool nothing_to_send = no_speech_heard || heard_samples <= static_cast<std::size_t>(board::kAudioSampleRate / 4);   // nobody spoke: nothing goes to the service
  const bool ok = !nothing_to_send && ask_service(buffer, heard_samples, s, heard, reply_text, challenge, reply_audio, failure);
  if (nothing_to_send) failure = "no_speech";
  heap_caps_free(buffer);
  {
    std::lock_guard<std::mutex> guard(g_lock);
    if (g_session.state() != voice::State::kThinking) return;   // cancelled while it waited
    if (!ok) { g_failure = failure; g_session.on_event(voice::Event::kFailure, now_ms(), failure); return; }
    g_reply = reply_text;
    g_challenge.set(challenge, now_ms());   // a reply without a number takes the old one away: the service has forgotten it
    g_failure.clear();
    g_session.on_event(voice::Event::kReply, now_ms());
  }
  // A touch ends the answer at once, and so does the time limit of speaking: the state machine is asked between two chunks of the sound (this task cannot call tick() while it plays).
  if (!reply_audio.empty()) audio::play(reply_audio.data(), reply_audio.size(), [] {
    std::lock_guard<std::mutex> guard(g_lock);
    return g_session.still(voice::State::kSpeaking, now_ms());
  });
  std::lock_guard<std::mutex> guard(g_lock);
  g_session.on_event(voice::Event::kSpeechDone, now_ms());
}

void voice_task(void*) {
  for (;;) {
    bool start_turn = false, listen_for_wake = false, listen_local = false;
    {
      std::lock_guard<std::mutex> guard(g_lock);
      g_session.tick(now_ms());
      const voice::State state = g_session.state();
      start_turn = state == voice::State::kListening;
      g_gate.set_speaking(state == voice::State::kSpeaking);
      g_gate.set_recording(state == voice::State::kListening || state == voice::State::kThinking);
      const armor::wake_local::Source source = armor::wake_local::choose_source(g_settings.voice.wake_local, g_local_detector, g_settings.voice.wake_word);
      listen_local = source == armor::wake_local::Source::kLocal;
      listen_for_wake = state == voice::State::kIdle && source != armor::wake_local::Source::kNone && g_gate.may_send(now_ms());
    }
    if (start_turn) run_turn();
    else if (listen_for_wake) { if (listen_local) local_wake_round(); else wake_round(); }
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}
}  // namespace

void start(const config::Settings& settings) {
  {
    std::lock_guard<std::mutex> guard(g_lock);
    g_settings = settings;
    g_binary = voice::BinaryTurnPolicy(settings.voice.binary_turn);
    voice::Limits limits;
    limits.listen_ms = static_cast<std::uint32_t>(settings.voice.listen_s) * 1000;
    g_session = voice::Session(limits);
    g_session.set_enabled(settings.voice.enabled && audio::ready(), now_ms());
    g_gate.set_enabled(settings.voice.enabled && (settings.voice.wake_word || settings.voice.wake_local) && audio::ready());   // off unless the assistant and one way of hearing the wake word are on
  }
  if (g_task == nullptr && settings.voice.enabled) xTaskCreate(voice_task, "voice", 10240, nullptr, 3, &g_task);
}

void press() {
  std::lock_guard<std::mutex> guard(g_lock);
  switch (g_session.state()) {
    case voice::State::kIdle: g_session.on_event(voice::Event::kWake, now_ms()); break;   // the task sees the state change and records
    case voice::State::kListening: g_stop_recording = true; break;                         // a second press ends the recording
    case voice::State::kOff: break;
    default: g_session.on_event(voice::Event::kTouch, now_ms()); break;                    // thinking, speaking or failed: a touch stops it
  }
}

void cancel() {
  std::lock_guard<std::mutex> guard(g_lock);
  g_session.on_event(voice::Event::kTouch, now_ms());
}

View view() {
  std::lock_guard<std::mutex> guard(g_lock);
  View v;
  v.state = g_session.state();
  v.reply = g_reply;
  v.failure = g_failure;
  v.challenge = g_challenge.current(now_ms());
  return v;
}

}  // namespace armor::voice_task
