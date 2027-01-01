// ARMOR-NODE-HMI - the sound: one I2S port in full duplex and one ES8311 codec (speaker and one microphone) driven through Espressif's esp_codec_dev, with the NS4150 amplifier
// switched on a pin of its own only while there is something to play. Not verified on a board.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include "audio.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <vector>
#include "driver/i2s_std.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "board_io.hpp"
#include "core/audio_queue.hpp"
#include "core/board_s3.hpp"
#include "core/mic_frames.hpp"

namespace armor::audio {
namespace {
constexpr char kTag[] = "armor-audio";
constexpr std::uint32_t kRate = board::kAudioSampleRate;
constexpr float kPi = 3.14159265f;

std::mutex g_lock;
i2s_chan_handle_t g_tx = nullptr, g_rx = nullptr;
const audio_codec_data_if_t* g_data_if = nullptr;
esp_codec_dev_handle_t g_speaker = nullptr, g_microphone = nullptr;
bool g_ready = false;
bool g_speaker_open = false, g_microphone_open = false;
int g_volume = 60;
int g_alarm_min_volume = 0;
int g_applied_volume = -1;   // the volume the codec has now (under g_lock)

// The sounds waiting for the audio task, and the siren's repeats. Under g_queue_lock (never taken while holding g_lock, except to look at the queue); the task is told by a notification.
std::mutex g_queue_lock;
hmi::SoundQueue g_queue;
hmi::SirenRepeater g_repeater;
std::atomic<std::uint32_t> g_urgent{0};   // one more for every alarm sound asked for: whoever holds the line for something else lets go of it
int g_critical_unacknowledged = 0;
TaskHandle_t g_audio_task = nullptr;

// Starting the codec (and writing its log) takes about 6 KB of stack, and whoever plays first starts it: the task that plays, and the ones of the voice and of the alarm clips, have this much.
constexpr int kStackBytes = 10240;
constexpr std::int64_t kMeterMs = 3000;   // how long one ask keeps the microphone read
std::atomic<int> g_level{-1};
std::atomic<std::int64_t> g_meter_until{0};

std::uint64_t now_ms() { return static_cast<std::uint64_t>(esp_timer_get_time()) / 1000ULL; }

bool open_i2s() {
  i2s_chan_config_t channels = I2S_CHANNEL_DEFAULT_CONFIG(static_cast<i2s_port_t>(board::kI2sPort), I2S_ROLE_MASTER);
  channels.auto_clear = true;
  if (i2s_new_channel(&channels, &g_tx, &g_rx) != ESP_OK) return false;

  i2s_std_config_t tx{};
  tx.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(kRate);
  tx.slot_cfg = I2S_STD_PHILIP_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
  tx.gpio_cfg.mclk = static_cast<gpio_num_t>(P4_PIN_I2S_MCLK);
  tx.gpio_cfg.bclk = static_cast<gpio_num_t>(P4_PIN_I2S_BCLK);
  tx.gpio_cfg.ws = static_cast<gpio_num_t>(P4_PIN_I2S_WS);
  tx.gpio_cfg.dout = static_cast<gpio_num_t>(P4_PIN_I2S_DOUT);
  tx.gpio_cfg.din = I2S_GPIO_UNUSED;
  if (i2s_channel_init_std_mode(g_tx, &tx) != ESP_OK || i2s_channel_enable(g_tx) != ESP_OK) return false;

  i2s_std_config_t rx = tx;
  rx.gpio_cfg.dout = I2S_GPIO_UNUSED;
  rx.gpio_cfg.din = static_cast<gpio_num_t>(P4_PIN_I2S_DIN);
  if (i2s_channel_init_std_mode(g_rx, &rx) != ESP_OK || i2s_channel_enable(g_rx) != ESP_OK) return false;

  audio_codec_i2s_cfg_t i2s_config{};
  i2s_config.port = static_cast<i2s_port_t>(board::kI2sPort);
  i2s_config.rx_handle = g_rx;
  i2s_config.tx_handle = g_tx;
  g_data_if = audio_codec_new_i2s_data(&i2s_config);
  return g_data_if != nullptr;
}

// One codec for both directions: the same device plays and records.
esp_codec_dev_handle_t make_codec() {
  audio_codec_i2c_cfg_t i2c_config{};
  i2c_config.port = I2C_NUM_0;
  i2c_config.addr = ES8311_CODEC_DEFAULT_ADDR;
  i2c_config.bus_handle = boardio::bus();
  const audio_codec_ctrl_if_t* control = audio_codec_new_i2c_ctrl(&i2c_config);
  if (control == nullptr) return nullptr;
  es8311_codec_cfg_t codec{};
  codec.ctrl_if = control;
  codec.gpio_if = audio_codec_new_gpio();
  codec.codec_mode = ESP_CODEC_DEV_WORK_MODE_BOTH;
  codec.pa_pin = GPIO_NUM_NC;       // the amplifier is switched by boardio::set_amplifier
  codec.pa_reverted = false;
  codec.master_mode = false;
  codec.use_mclk = true;
  codec.digital_mic = false;
  codec.invert_mclk = false;
  codec.invert_sclk = false;
  codec.hw_gain.pa_voltage = 5;
  codec.hw_gain.codec_dac_voltage = 3.3;
  const audio_codec_if_t* codec_if = es8311_codec_new(&codec);
  if (codec_if == nullptr) return nullptr;
  esp_codec_dev_cfg_t device{};
  device.dev_type = ESP_CODEC_DEV_TYPE_IN_OUT;
  device.codec_if = codec_if;
  device.data_if = g_data_if;
  return esp_codec_dev_new(&device);
}

bool open_speaker() {
  if (g_speaker_open) return true;
  esp_codec_dev_sample_info_t format{};
  format.sample_rate = kRate;
  format.channel = 2;
  format.bits_per_sample = 16;
  if (esp_codec_dev_open(g_speaker, &format) != ESP_CODEC_DEV_OK) return false;
  esp_codec_dev_set_out_vol(g_speaker, g_volume);
  g_applied_volume = g_volume;
  g_speaker_open = true;
  return true;
}

// The volume the codec plays at (under g_lock, speaker open): changed only when it is not the one it has.
void apply_volume(int percent) {
  if (!g_speaker_open || percent == g_applied_volume) return;
  esp_codec_dev_set_out_vol(g_speaker, percent);
  g_applied_volume = percent;
}

bool open_microphone() {
  if (g_microphone_open) return true;
  if (!open_speaker()) return false;   // the one device is opened once, for both directions
  esp_codec_dev_set_in_gain(g_microphone, 30.0f);
  g_microphone_open = true;
  return true;
}
}  // namespace

namespace {
// A sine of `ms` milliseconds with a short ramp at each end (no click), appended to `out`.
void note(std::vector<std::int16_t>& out, float hz, int ms, float level) {
  const std::size_t n = static_cast<std::size_t>(kRate) * static_cast<std::size_t>(ms) / 1000, ramp = std::min<std::size_t>(n / 4, 160);
  for (std::size_t i = 0; i < n; ++i) {
    float envelope = 1.0f;
    if (i < ramp) envelope = static_cast<float>(i) / static_cast<float>(ramp);
    else if (n - i < ramp) envelope = static_cast<float>(n - i) / static_cast<float>(ramp);
    out.push_back(static_cast<std::int16_t>(level * 32767.0f * envelope * std::sin(2.0f * kPi * hz * static_cast<float>(i) / static_cast<float>(kRate))));
  }
}

std::vector<std::int16_t> make_tone(hmi::Sound sound) {
  std::vector<std::int16_t> samples;
  switch (sound) {
    case hmi::Sound::kNotice: note(samples, 880.0f, 120, 0.5f); break;
    case hmi::Sound::kConfirm: note(samples, 660.0f, 90, 0.5f); note(samples, 990.0f, 120, 0.5f); break;
    case hmi::Sound::kAlarm:
      for (int i = 0; i < 3; ++i) { note(samples, 740.0f, 140, 0.8f); note(samples, 988.0f, 140, 0.8f); }
      break;
    case hmi::Sound::kSiren:   // a critical alarm: a wailing siren, four rises and falls
      for (int i = 0; i < 4; ++i) { for (float hz = 600.0f; hz <= 1200.0f; hz += 100.0f) note(samples, hz, 45, 0.9f); for (float hz = 1200.0f; hz >= 600.0f; hz -= 100.0f) note(samples, hz, 45, 0.9f); }
      break;
    case hmi::Sound::kVoice: break;   // a spoken answer comes as samples
  }
  return samples;
}

hmi::Sound sound_of(Tone tone) {
  switch (tone) {
    case Tone::kNotice: return hmi::Sound::kNotice;
    case Tone::kAlarm: return hmi::Sound::kAlarm;
    case Tone::kConfirm: return hmi::Sound::kConfirm;
    case Tone::kSiren: return hmi::Sound::kSiren;
  }
  return hmi::Sound::kNotice;
}

// Plays the samples with g_lock held. An alarm sound is played at least at the volume the settings give to alarms; anything less important than an alarm sound stops, between two chunks,
// when one is waiting in the queue (the siren does not wait for a spoken answer to end). The clip that says an alarm is played as an alarm sound but also stops for a siren (`stop_for_siren`).
void play_locked(const std::int16_t* samples, std::size_t count, hmi::Sound sound, bool stop_for_siren = false, const std::function<bool()>& keep_going = nullptr) {
  if (!open_speaker()) return;
  apply_volume(hmi::effective_volume(g_volume, g_alarm_min_volume, sound));
  boardio::set_amplifier(true);
  vTaskDelay(pdMS_TO_TICKS(20));
  constexpr std::size_t kChunk = 512;
  std::vector<std::int16_t> stereo(kChunk * 2);
  for (std::size_t done = 0; done < count; done += kChunk) {
    if (keep_going && !keep_going()) break;   // a touch, or the time limit of the answer
    if (stop_for_siren || !hmi::is_alarm_sound(sound)) {
      std::lock_guard<std::mutex> queue_guard(g_queue_lock);
      if (g_queue.interrupts(sound)) break;
    }
    const std::size_t n = std::min(kChunk, count - done);
    for (std::size_t i = 0; i < n; ++i) { stereo[i * 2] = samples[done + i]; stereo[i * 2 + 1] = samples[done + i]; }
    if (esp_codec_dev_write(g_speaker, stereo.data(), static_cast<int>(n * 2 * sizeof(std::int16_t))) != ESP_CODEC_DEV_OK) break;
  }
  vTaskDelay(pdMS_TO_TICKS(40));   // the last samples are still in the buffers
  boardio::set_amplifier(false);
  apply_volume(g_volume);
}

// One look at the microphone for the test on the screen: 50 ms of the line. The buffers are static (only this task reads them) because they are too big for its stack. A voice turn that holds the
// codec keeps the last level: the test never waits for it.
void meter_once() {
  std::unique_lock<std::mutex> guard(g_lock, std::try_to_lock);
  if (!guard.owns_lock()) return;
  if (g_microphone == nullptr || !open_microphone()) { g_level.store(-1); return; }
  constexpr std::size_t kFrames = 800;
  static std::int16_t frame[kFrames * mic::kSlots];
  static std::int16_t mono[kFrames];
  if (esp_codec_dev_read(g_microphone, frame, sizeof frame) != ESP_CODEC_DEV_OK) return;
  mic::extract_slot(frame, kFrames, mic::kUsedSlot, mono);
  g_level.store(mic::level_of(mono, kFrames));
}

// The one task that plays the queued sounds, the most important first, and sounds the siren again while a critical alarm has nobody's attention.
void audio_task(void*) {
  for (;;) {
    const bool metering = static_cast<std::int64_t>(now_ms()) < g_meter_until.load();
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(metering ? 20 : 500));
    for (;;) {
      hmi::Sound sound = hmi::Sound::kNotice;
      {
        std::lock_guard<std::mutex> guard(g_queue_lock);
        const std::uint64_t now = now_ms();
        if (g_repeater.due(now, g_critical_unacknowledged)) g_queue.push(hmi::Sound::kSiren, now);
        const std::optional<hmi::Sound> next = g_queue.take(now);
        if (!next) break;
        sound = *next;
      }
      const std::vector<std::int16_t> samples = make_tone(sound);
      std::lock_guard<std::mutex> guard(g_lock);
      play_locked(samples.data(), samples.size(), sound);
    }
    if (static_cast<std::int64_t>(now_ms()) < g_meter_until.load()) meter_once();
    else g_level.store(-1);
  }
}
}  // namespace

bool start() {
  if (g_ready) return true;
  if (boardio::bus() == nullptr) return false;
  if (!open_i2s()) { ESP_LOGE(kTag, "the I2S port could not be started"); return false; }
  g_speaker = make_codec();
  g_microphone = g_speaker;
  if (g_speaker == nullptr) ESP_LOGE(kTag, "the codec (ES8311) does not answer");
  g_ready = g_speaker != nullptr || g_microphone != nullptr;
  if (g_ready) ESP_LOGI(kTag, "sound is up: speaker and microphone");
  if (g_speaker != nullptr && g_audio_task == nullptr) xTaskCreate(audio_task, "audio", kStackBytes, nullptr, 3, &g_audio_task);
  return g_ready;
}

bool ready() { return g_ready; }

void set_volume(int percent) {
  std::lock_guard<std::mutex> guard(g_lock);
  g_volume = std::clamp(percent, 0, 100);
  apply_volume(g_volume);
}

void set_alarm_options(int alarm_min_volume, const hmi::RepeatPolicy& repeat) {
  {
    std::lock_guard<std::mutex> guard(g_lock);
    g_alarm_min_volume = std::clamp(alarm_min_volume, 0, 100);
  }
  std::lock_guard<std::mutex> guard(g_queue_lock);
  g_repeater.configure(repeat);
}

void set_critical_unacknowledged(int count) {
  {
    std::lock_guard<std::mutex> guard(g_queue_lock);
    g_critical_unacknowledged = count < 0 ? 0 : count;
  }
  if (g_audio_task != nullptr) xTaskNotifyGive(g_audio_task);   // so that the end of a cycle is noticed at once
}

std::size_t record(std::int16_t* out, std::size_t max_samples, const std::function<bool()>& keep_going, const std::function<bool(const std::int16_t*, std::size_t)>& on_frame) {
  if (g_microphone == nullptr || out == nullptr) return 0;
  std::lock_guard<std::mutex> guard(g_lock);
  if (!open_microphone()) return 0;
  constexpr std::size_t kFrames = 320;   // 20 ms at 16 kHz
  std::int16_t frame[kFrames * mic::kSlots];   // the two interleaved channels of the line
  std::size_t taken = 0;
  const std::uint32_t urgent_before = g_urgent.load();   // the siren of an alarm never waits for a recording
  while (taken + kFrames <= max_samples && g_urgent.load() == urgent_before && keep_going()) {
    if (esp_codec_dev_read(g_microphone, frame, sizeof frame) != ESP_CODEC_DEV_OK) break;
    mic::extract_slot(frame, kFrames, mic::kUsedSlot, out + taken);   // the first channel is the first microphone, and no sample of another one gets in (core/mic_frames.hpp)
    taken += kFrames;
    if (on_frame && !on_frame(out + taken - kFrames, kFrames)) break;
  }
  return taken;
}

void play(const std::int16_t* samples, std::size_t count, const std::function<bool()>& keep_going) {
  if (g_speaker == nullptr || samples == nullptr || count == 0) return;
  const std::uint32_t urgent_before = g_urgent.load();
  std::lock_guard<std::mutex> guard(g_lock);
  play_locked(samples, count, hmi::Sound::kVoice, false, [&] { return g_urgent.load() == urgent_before && (!keep_going || keep_going()); });
}

bool play_clip(const std::int16_t* samples, std::size_t count) {
  if (!g_ready || g_speaker == nullptr || samples == nullptr || count == 0) return false;
  g_urgent.fetch_add(1);
  std::lock_guard<std::mutex> guard(g_lock);
  play_locked(samples, count, hmi::Sound::kAlarm, true);   // a siren that arrives while the clip plays cuts it: a critical alarm never waits
  return true;
}

std::uint32_t urgent_count() { return g_urgent.load(); }

void beep(Tone tone) {
  if (g_speaker == nullptr || g_audio_task == nullptr) return;
  const hmi::Sound sound = sound_of(tone);
  if (sound == hmi::Sound::kSiren || sound == hmi::Sound::kAlarm) g_urgent.fetch_add(1);
  {
    std::lock_guard<std::mutex> guard(g_queue_lock);
    const std::uint64_t now = now_ms();
    if (sound == hmi::Sound::kSiren) g_repeater.sounded(now);   // the siren of a new alarm: the repeats count from here
    g_queue.push(sound, now);
  }
  xTaskNotifyGive(g_audio_task);
}

int microphone_level() {
  if (g_microphone == nullptr || g_audio_task == nullptr) return -1;
  g_meter_until.store(static_cast<std::int64_t>(now_ms()) + kMeterMs);
  xTaskNotifyGive(g_audio_task);
  return g_level.load();
}

void stop_microphone_test() {
  g_meter_until.store(0);
  g_level.store(-1);
}

}  // namespace armor::audio
