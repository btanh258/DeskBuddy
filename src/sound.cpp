#include "data.h"
#include "device_config.h"
#include "sound_wave.h"
#ifdef DESKBUDDY_GOFA
#include "gofa_alert.h"
#include "gofa_tones.h"
#endif
#include <Preferences.h>
#include <driver/rmt_tx.h>
#include <algorithm>
#include <atomic>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#ifndef DESKBUDDY_WOKWI
#include <driver/dac_continuous.h>
#endif

namespace {
using namespace desk_audio;

struct Playback {
  const Pattern* pattern;
  uint32_t generation;
  bool preview;
};

QueueHandle_t commands = nullptr;
std::atomic<uint32_t> finished{0};
uint32_t repeatFromMs = 0;
uint8_t speakerPin;
rmt_channel_handle_t pwmChannel = nullptr;
rmt_encoder_handle_t pwmEncoder = nullptr;
constexpr unsigned pwmClockHz = 8000000;
std::atomic<unsigned> volumeStep{1};
SoundSample preview = SoundSample::Count;
const Pattern* active = nullptr;
const Pattern* pending = nullptr;
const Pattern* repeating = nullptr;
std::atomic<uint32_t> generation{0};

bool commandWaiting(TickType_t wait) {
  Playback next;
  return xQueuePeek(commands, &next, wait) == pdTRUE;
}

struct PwmStream {
  const Playback& command;
  ClipReader clip;
  const size_t length;
  size_t position = 0;
  unsigned clockRemainder = 0;
  int gain;
};

// One high/low pulse per PCM sample. The fractional ticks keep the 24 kHz
// sample clock exact over time with the ESP32's 8 MHz RMT clock.
size_t encodePwm(const void* data, size_t, size_t, size_t space,
                 rmt_symbol_word_t* symbols, bool* done, void*) {
  auto& stream = **static_cast<PwmStream* const*>(data);
  const auto& cmd = stream.command;
  if (cmd.generation != generation.load()) {
    *done = true;
    return 0;
  }
  for (size_t i = 0; i < space; ++i) {
    const unsigned sample = stream.clip.next(stream.gain);
    unsigned ticks = pwmClockHz / SampleRate;
    stream.clockRemainder += pwmClockHz % SampleRate;
    if (stream.clockRemainder >= SampleRate) {
      ++ticks;
      stream.clockRemainder -= SampleRate;
    }
    const unsigned high = std::max(1u, ticks * sample / 256);
    rmt_symbol_word_t pulse{};
    pulse.level0 = 1;
    pulse.duration0 = high;
    pulse.duration1 = ticks - high;
    symbols[i].val = pulse.val;
    if (++stream.position == stream.length) {
      *done = true;
      return i + 1;
    }
  }
  return space;
}

void releasePwm() {
  if (pwmChannel) rmt_del_channel(pwmChannel);
  if (pwmEncoder) rmt_del_encoder(pwmEncoder);
  pwmChannel = nullptr;
  pwmEncoder = nullptr;
}

bool beginPwm() {
  rmt_tx_channel_config_t tx{};
  tx.gpio_num = static_cast<gpio_num_t>(speakerPin);
  tx.clk_src = RMT_CLK_SRC_APB;
  tx.resolution_hz = pwmClockHz;
  tx.mem_block_symbols = 128;
  tx.trans_queue_depth = 1;
  rmt_simple_encoder_config_t encoder{};
  encoder.callback = encodePwm;
  encoder.min_chunk_size = 1;
  if (rmt_new_simple_encoder(&encoder, &pwmEncoder) == ESP_OK &&
      rmt_new_tx_channel(&tx, &pwmChannel) == ESP_OK &&
      rmt_enable(pwmChannel) == ESP_OK) return true;
  releasePwm();
  return false;
}

bool playPwm(const Playback& cmd, int gain) {
  ClipReader clip(*cmd.pattern);
  PwmStream stream{cmd, clip, clip.samples(), 0, 0, gain};
  auto* payload = &stream;
  const rmt_transmit_config_t tx{};
  if (rmt_transmit(pwmChannel, pwmEncoder, &payload, sizeof(payload), &tx) != ESP_OK) return false;
  // The encoder checks the generation on each refill, so a mute or a higher
  // priority cue also completes this wait. The payload stays alive until then.
  return rmt_tx_wait_all_done(pwmChannel, -1) == ESP_OK;
}

#ifndef DESKBUDDY_WOKWI
constexpr size_t dacSamplesPerBuffer = 128;
constexpr int dacWriteTimeoutMs = 40;
constexpr uint8_t pcmMidpoint = 128;
dac_continuous_handle_t dac = nullptr;
bool dacBiased = false;

void endDac() {
  dac_continuous_disable(dac);
  dac_continuous_del_channels(dac);
  dac = nullptr;
  dacBiased = false;
  pinMode(speakerPin, OUTPUT);
  digitalWrite(speakerPin, LOW);
}

bool setDacBias(bool playing) {
  if (playing == dacBiased) return true;
  // Keep the DAC enabled. Ramp the DC level without switching the pin
  // between DAC and GPIO, and park at code zero when playback is idle.
  uint8_t ramp[SampleRate * 32 / 1000];
  for (size_t i = 0; i < sizeof(ramp); ++i) {
    const float t = float(i) / (sizeof(ramp) - 1);
    const auto level = static_cast<uint8_t>(pcmMidpoint * t * t * (3.0f - 2.0f * t));
    ramp[i] = playing ? level : pcmMidpoint - level;
  }
  size_t written = 0;
  if (dac_continuous_write(dac, ramp, sizeof(ramp), &written, dacWriteTimeoutMs) != ESP_OK ||
      written != sizeof(ramp)) return false;
  dacBiased = playing;
  return true;
}

bool beginDac() {
  if (speakerPin != 25 && speakerPin != 26) return false;
  dac_continuous_config_t config{};
  config.chan_mask = speakerPin == 26 ? DAC_CHANNEL_MASK_CH1 : DAC_CHANNEL_MASK_CH0;
  config.desc_num = 6;
  config.buf_size = dacSamplesPerBuffer * sizeof(uint16_t);
  config.freq_hz = SampleRate;
  config.clk_src = DAC_DIGI_CLK_SRC_DEFAULT;
  config.chan_mode = DAC_CHANNEL_MODE_SIMUL;
  if (dac_continuous_new_channels(&config, &dac) != ESP_OK) return false;
  if (dac_continuous_enable(dac) != ESP_OK) {
    dac_continuous_del_channels(dac);
    dac = nullptr;
    return false;
  }
  uint8_t silence[dacSamplesPerBuffer]{};
  size_t written = 0;
  if (dac_continuous_write(dac, silence, sizeof(silence), &written, dacWriteTimeoutMs) == ESP_OK &&
      written == sizeof(silence)) return true;
  endDac();
  return false;
}

enum class DacPlayback { Played, Interrupted, Failed };

DacPlayback writeDacSamples(uint8_t* data, size_t count) {
  unsigned stalled = 0;
  while (count) {
    if (commandWaiting(0)) return DacPlayback::Interrupted;
    size_t written = 0;
    const auto err = dac_continuous_write(dac, data, count, &written, dacWriteTimeoutMs);
    if (err != ESP_OK && err != ESP_ERR_TIMEOUT) return DacPlayback::Failed;
    if (written) stalled = 0;
    else if (++stalled == 2) return DacPlayback::Failed;
    data += written;
    count -= written;
  }
  return DacPlayback::Played;
}

DacPlayback playDac(const Pattern& pattern, int gain) {
  uint8_t buffer[4 * dacSamplesPerBuffer];
  ClipReader clip(pattern);
  for (size_t remaining = clip.samples(); remaining > 0;) {
    const size_t count = std::min(remaining, sizeof(buffer));
    for (size_t i = 0; i < count; ++i) buffer[i] = clip.next(gain);
    const auto result = writeDacSamples(buffer, count);
    if (result != DacPlayback::Played) return result;
    remaining -= count;
  }
  return DacPlayback::Played;
}

bool switchToPwm() {
  endDac();
  const bool ready = beginPwm();
  Serial.println(ready ? "DAC audio stopped; using PWM." : "DAC audio stopped; PWM also failed.");
  return ready;
}
#endif

bool playPattern(const Playback& cmd, int gain) {
  if (commandWaiting(0)) return false;
#ifndef DESKBUDDY_WOKWI
  if (dac && !setDacBias(true) && !switchToPwm()) return false;
  if (dac) {
    const auto result = playDac(*cmd.pattern, gain);
    if (result == DacPlayback::Played) return true;
    if (result == DacPlayback::Interrupted) {
      uint8_t silence[dacSamplesPerBuffer];
      std::fill_n(silence, sizeof(silence), pcmMidpoint);
      if (dac_continuous_write(dac, silence, sizeof(silence), nullptr, dacWriteTimeoutMs) != ESP_OK)
        switchToPwm();
      return false;
    }
    if (!switchToPwm() || commandWaiting(0)) return false;
  }
#endif
  return pwmChannel && playPwm(cmd, gain);
}

void audioTask(void*) {
  Playback command;
  bool warm = false;
  uint32_t lastOutputMs = 0;
  constexpr uint32_t coldAfterMs = 4 * 60 * 1000;
  for (;;) {
    if (xQueueReceive(commands, &command, portMAX_DELAY) != pdTRUE) continue;
    if (command.pattern) {
      auto step = volumeStep.load();
#ifdef DESKBUDDY_GOFA
      if (command.pattern == &gofa::overspeedCue) step = gofa::alertVolume(step);
#endif
      const int gain = volumeGain[step];
      bool ready = true;
      if (command.pattern->notes && !command.preview &&
#ifdef DESKBUDDY_GOFA
          command.pattern != &gofa::overspeedCue &&
#endif
          (!warm || millis() - lastOutputMs >= coldAfterMs)) {
        Note wake = command.pattern->notes[0];
        wake.samples = 300 * (SampleRate / 1000);
        const Pattern leadIn{&wake, 1, 0};
        ready = playPattern({&leadIn, command.generation, false}, std::min(gain, 6));
      }
      warm = ready && (playPattern(command, gain) || commandWaiting(0));
      lastOutputMs = millis();
    }
#ifndef DESKBUDDY_WOKWI
    if (dac && !commandWaiting(0) && !setDacBias(false)) switchToPwm();
#endif
    finished.store(command.generation);
  }
}

// Scheduling is owned by the UI task. The worker only sees the newest playback
// command, so an obsolete note cannot restart after a mute or a dismissal.
void play(const Pattern* pattern, bool isPreview = false) {
  preview = SoundSample::Count;
  active = pattern;
  const Playback command{pattern, ++generation, isPreview};
  xQueueOverwrite(commands, &command);
}

void request(const Pattern& pattern) {
  if (!commands || !soundEnabled()) return;
  if (preview != SoundSample::Count) {
    if (&pattern != &tapCue) play(&pattern);
    return;
  }
  if (!active || active == &menuOpenCue || pattern.priority > active->priority) {
    if (active && active->priority > 1 && (!pending || pending->priority < active->priority)) pending = active;
    play(&pattern);
  } else if (pattern.priority > 1 && (!pending || pending->priority <= pattern.priority)) {
    pending = &pattern;
  }
}

void startLoop(const Pattern& pattern) {
  if (!commands || !soundEnabled() || repeating) return;
  repeating = &pattern;
  request(pattern);
}

}  // namespace

#ifdef DESKBUDDY_GOFA
void gofa::updateAudio(const Data& data, uint32_t now) {
  static Overspeed alert;
  const auto action = alert.update(data, now);
  const auto* cue = &overspeedCue;
  if (action == Action::Stop && active == cue) play(nullptr);
  // Never enqueue a stale warning behind a reminder or interrupt an alarm.
  if (action == Action::Play && commands && soundEnabled() && !repeating && !pending &&
      (!active || active == &tapCue || active == &menuOpenCue)) play(cue);
}
#endif

bool soundBegin() {
  Preferences settings;
  if (settings.begin("desk-audio", true)) {
    const auto saved = settings.getUChar("volume", settings.getBool("enabled", true) ? 1 : 0);
    volumeStep = saved <= 4 ? saved : 1;
    settings.end();
  }
  speakerPin = deviceConfig().speakerPin;
  commands = xQueueCreate(1, sizeof(Playback));
  if (!commands) return false;
  bool useDac = false;
#ifndef DESKBUDDY_WOKWI
  useDac = beginDac();
#endif
  if (!useDac && !beginPwm()) {
    vQueueDelete(commands);
    commands = nullptr;
    return false;
  }
  // The DAC interrupt must be freed on the core that allocated it when falling back to PWM.
  if (xTaskCreatePinnedToCore(audioTask, "desk-audio", 4096, nullptr, 2, nullptr, xPortGetCoreID()) != pdPASS) {
#ifndef DESKBUDDY_WOKWI
    if (useDac) endDac();
#endif
    if (pwmChannel) {
      rmt_disable(pwmChannel);
      releasePwm();
    }
    vQueueDelete(commands);
    commands = nullptr;
    return false;
  }
  Serial.println(useDac ? "Audio output: PCM DAC" : "Audio output: PCM over PWM");
  return true;
}

unsigned soundVolume() { return volumeStep.load() * 25; }
bool soundEnabled() { return volumeStep.load() != 0; }

bool soundReminderRepeating() { return repeating != nullptr; }

void soundStopReminder() {
  pending = nullptr;
  repeating = nullptr;
  if (active && active != &tapCue) play(nullptr);
}

void soundCycleVolume() {
  const unsigned next = (volumeStep.load() + 1) % 5;
  volumeStep = next;
  if (!next) {
    pending = nullptr;
    repeating = nullptr;
    if (commands) play(nullptr);
  }
  Preferences settings;
  if (settings.begin("desk-audio", false)) {
    settings.putUChar("volume", next);
    settings.end();
  }
}

void soundTick() {
  if (!commands || !soundEnabled()) return;
  if (active && finished.load() == generation) {
    if (active == repeating) repeatFromMs = millis();
    active = nullptr;
    preview = SoundSample::Count;
  }
  if (active) return;
  if (pending) {
    play(pending);
    pending = nullptr;
  } else if (repeating && millis() - repeatFromMs >= repeating->repeatGapMs) {
    play(repeating);
  }
}

void soundMutePrinter() {
  if (repeating && repeating->printer) repeating = nullptr;
  if (pending && pending->printer) pending = nullptr;
  if (active && active->printer && preview == SoundSample::Count) {
    play(pending);
    pending = nullptr;
  }
}

SoundSample soundPreviewPlaying() {
  return finished.load() == generation.load() ? SoundSample::Count : preview;
}

void soundStopPreview() {
  if (preview != SoundSample::Count) play(nullptr);
}

void soundPreview(SoundSample sample) {
  static constexpr const Pattern* samples[] = {
    &tapCue, &routineCue, &medicineCue, &alarmCue, &printDoneCue, &printErrorCue, &popupCue
  };
  static_assert(sizeof(samples) / sizeof(*samples) == static_cast<unsigned>(SoundSample::Count));
  const auto index = static_cast<unsigned>(sample);
  if (index >= static_cast<unsigned>(SoundSample::Count) || !commands || !soundEnabled()) return;
  if (repeating || pending || (active && active != &tapCue && active != &menuOpenCue && preview == SoundSample::Count &&
                              finished.load() != generation.load())) return;
  play(samples[index], true);
  preview = sample;
}

void beepMenuOpen() {
  if (commands && soundEnabled() && (!active || active == &tapCue || active == &menuOpenCue))
    play(&menuOpenCue);
}
void beepPopup(bool printer) { request(printer ? printerPopupCue : popupCue); }
void beepTouch() { request(tapCue); }
void workReminderLoopStart() { startLoop(routineCue); }
void medicineReminderStart(bool missed) {
  if (missed) request(medicineCue);
  else startLoop(medicineCue);
}
void beepPrintComplete() { request(printDoneCue); }
void alarmLoopStart() { startLoop(alarmCue); }
void printerErrorLoopStart() { startLoop(printErrorCue); }
