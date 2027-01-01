// ARMOR-NODE-HMI - the sound: the four microphones (ES7210) and the speaker (ES8389 and its amplifier) on one I2S port, at 16 kHz and 16 bits.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>

#include "core/audio_queue.hpp"

namespace armor::audio {

enum class Tone { kNotice, kAlarm, kConfirm, kSiren };

// Starts the I2S port and both codecs. False when a codec does not answer (the panel then works without sound).
bool start();
bool ready();

void set_volume(int percent);

// The least volume an alarm sound (a siren, an alarm tone) is played at (the general volume decides when it is higher), and how the siren repeats while a critical alarm has nobody's attention
// (core/audio_queue.hpp).
void set_alarm_options(int alarm_min_volume, const hmi::RepeatPolicy& repeat);

// How many critical alarms nobody has acknowledged the latest summary holds: while there are some, the siren repeats as the policy says. Called by whoever reads the summary.
void set_critical_unacknowledged(int count);

// Records one mono channel (the first microphone) into `out`, until `max_samples` or until `keep_going` says to stop; the number of samples recorded.
// `on_frame`, when given, sees every frame of 20 ms as it is recorded (the samples are already in `out`) and says whether to go on: the end of the speech is found with it (core/speech_end.hpp).
std::size_t record(std::int16_t* out, std::size_t max_samples, const std::function<bool()>& keep_going, const std::function<bool(const std::int16_t*, std::size_t)>& on_frame = nullptr);

// Plays mono 16-bit samples at 16 kHz (a spoken answer) and returns when they have been handed to the codec, or sooner when an alarm sound is waiting: the voice gives way to a siren. The
// amplifier is on only while this runs.
// `keep_going`, when given, is asked between two chunks of 32 ms and the playing stops when it says no (a touch, the time limit of a spoken answer).
void play(const std::int16_t* samples, std::size_t count, const std::function<bool()>& keep_going = nullptr);

// A short tone made on the spot (no file): a notice, the rising pattern of an alarm, a two-note confirmation, a siren. It returns at once: the sound goes into a queue that one task plays,
// the most important first (a siren before an alarm tone, an alarm tone before the voice, the voice before the notices).
void beep(Tone tone);
// One more for every alarm sound (siren, alarm, alarm clip) asked for: a recording or a spoken answer under way has been cut by one when this number has changed.
std::uint32_t urgent_count();

// Plays the audio the server made for an alarm (an alarm said out loud, or a sound of its own) as an alarm sound: at least at the volume the settings give to alarms, and not given way to the voice.
// It returns when the samples have been handed to the codec, so call it from a task of its own. False when the sound is not ready.
bool play_clip(const std::int16_t* samples, std::size_t count);

// The microphone test of the screen: each call keeps the microphone read for some seconds more and gives the last level, 0 to 100; -1 while there is none. Nothing is recorded, kept or sent.
int microphone_level();
void stop_microphone_test();

}  // namespace armor::audio
