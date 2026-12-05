#include "data.h"
#include "device_config.h"
#include "sound_wave.h"
#include <Preferences.h>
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
};

QueueHandle_t commands = nullptr;
std::atomic<uint32_t> finished{0};
uint8_t speakerPin;
bool pwmReady = false;
std::atomic<unsigned> volumeStep{1};
const Pattern* active = nullptr;
const Pattern* pending = nullptr;
const Pattern* repeating = nullptr;
uint32_t generation = 0, repeatFromMs = 0;

bool commandWaiting(TickType_t wait) {
  Playback next;
  return xQueuePeek(commands, &next, wait) == pdTRUE;
}

bool beginPwm() {
  pwmReady = ledcAttach(speakerPin, 2000, 10);
  if (pwmReady) ledcWrite(speakerPin, 0);
  return pwmReady;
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
  uint8_t ramp[8 * dacSamplesPerBuffer];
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

DacPlayback playDac(const Pattern& pattern) {
  const uint32_t start = millis();
  uint32_t duration = 0;
  uint8_t samples[4 * dacSamplesPerBuffer];
  size_t used = 0;
  for (unsigned i = 0; i < pattern.count; ++i) {
    const Note note = pattern.notes[i];
    duration += note.ms;
    const unsigned step = volumeStep.load();
    const unsigned gain = step ? pattern.gain + (127 - pattern.gain) * (step - 1) / 3 : 0;
    Voice voice(note, gain);
    for (uint32_t pos = 0; pos < voice.samples;) {
      const size_t count = std::min<size_t>(sizeof(samples) - used, voice.samples - pos);
      for (size_t j = 0; j < count; ++j) samples[used + j] = voice.next();
      used += count;
      pos += count;
      if (used == sizeof(samples)) {
        const auto result = writeDacSamples(samples, used);
        if (result != DacPlayback::Played) return result;
        used = 0;
      }
    }
  }
  if (used) {
    const size_t padded = ((used + dacSamplesPerBuffer - 1) / dacSamplesPerBuffer) * dacSamplesPerBuffer;
    std::fill(samples + used, samples + padded, pcmMidpoint);
    const auto result = writeDacSamples(samples, padded);
    if (result != DacPlayback::Played) return result;
  }
  const uint32_t elapsed = millis() - start;
  if (elapsed < duration && commandWaiting(pdMS_TO_TICKS(duration - elapsed))) return DacPlayback::Interrupted;
  return DacPlayback::Played;
}

bool switchToPwm() {
  endDac();
  const bool ready = beginPwm();
  Serial.println(ready ? "DAC audio stopped; using PWM." : "DAC audio stopped; PWM also failed.");
  return ready;
}
#endif

bool playPattern(const Pattern& pattern) {
  if (commandWaiting(0)) return false;
#ifndef DESKBUDDY_WOKWI
  if (dac && !setDacBias(true) && !switchToPwm()) return false;
  if (dac) {
    const auto result = playDac(pattern);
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
  if (!pwmReady) return false;
  for (unsigned i = 0; i < pattern.count; ++i) {
    const auto& note = pattern.notes[i];
    ledcWriteTone(speakerPin, note.hz);
    if (note.hz) ledcWrite(speakerPin, std::min(512u, pattern.gain * 3 * volumeStep.load()));
    if (commandWaiting(pdMS_TO_TICKS(note.ms))) {
      ledcWrite(speakerPin, 0);
      return false;
    }
  }
  ledcWrite(speakerPin, 0);
  return true;
}

// Only the audio worker accesses this state. Use a quiet lead-in on the first
// cue after idle so an amplifier waking on signal gets it before the melody.
void playCue(const Pattern& pattern) {
  constexpr uint32_t coldAfterMs = 4 * 60 * 1000;
  static bool warm = false;
  static uint32_t lastOutputMs = 0;
  if (!warm || uint32_t(millis() - lastOutputMs) >= coldAfterMs) {
    const Note wakeNote{pattern.notes[0].hz, 300};
    const Pattern leadIn{&wakeNote, 1, 6, 0};
    warm = playPattern(leadIn);
    if (!warm) return;
  }
  warm = playPattern(pattern) || commandWaiting(0);
  lastOutputMs = millis();
}

void audioTask(void*) {
  Playback command;
  for (;;) {
    if (xQueueReceive(commands, &command, portMAX_DELAY) != pdTRUE) continue;
    if (command.pattern) playCue(*command.pattern);
#ifndef DESKBUDDY_WOKWI
    if (dac && !commandWaiting(0) && !setDacBias(false)) switchToPwm();
#endif
    finished.store(command.generation);
  }
}

// Scheduling is owned by the UI task. The worker only sees the newest playback
// command, so an obsolete note cannot restart after a mute or a dismissal.
void play(const Pattern* pattern) {
  active = pattern;
  const Playback command{pattern, ++generation};
  xQueueOverwrite(commands, &command);
}

void request(const Pattern& pattern) {
  if (!commands || !soundEnabled()) return;
  if (!active || pattern.priority > active->priority) {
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
    if (pwmReady) {
      ledcDetach(speakerPin);
      pwmReady = false;
    }
    vQueueDelete(commands);
    commands = nullptr;
    return false;
  }
  Serial.println(useDac ? "Audio output: PCM DAC" : "Audio output: PWM");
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
  if (active && active->printer) {
    play(pending);
    pending = nullptr;
  }
}

void beepTouch() { request(tapCue); }
void workReminderLoopStart() { startLoop(routineCue); }
void medicineReminderStart(bool missed) {
  if (missed) request(medicineCue);
  else startLoop(medicineCue);
}
void beepPrintComplete() { request(printDoneCue); }
void alarmLoopStart() { startLoop(alarmCue); }
void printerErrorLoopStart() { startLoop(printErrorCue); }
