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
std::atomic<unsigned> volumeStep{1};
const Pattern* active = nullptr;
const Pattern* pending = nullptr;
const Pattern* repeating = nullptr;
uint32_t generation = 0, repeatFromMs = 0;

bool commandWaiting(TickType_t wait) {
  Playback next;
  return xQueuePeek(commands, &next, wait) == pdTRUE;
}

#ifndef DESKBUDDY_WOKWI
dac_continuous_handle_t dac = nullptr;

bool beginDac() {
  if (speakerPin != 25 && speakerPin != 26) return false;
  dac_continuous_config_t cfg{};
  cfg.chan_mask = speakerPin == 26 ? DAC_CHANNEL_MASK_CH1 : DAC_CHANNEL_MASK_CH0;
  cfg.desc_num = 6;
  cfg.buf_size = 256;  // 128 samples per DMA descriptor on ESP32
  cfg.freq_hz = SampleRate;
  cfg.clk_src = DAC_DIGI_CLK_SRC_DEFAULT;
  cfg.chan_mode = DAC_CHANNEL_MODE_SIMUL;
  if (dac_continuous_new_channels(&cfg, &dac) != ESP_OK) return false;
  if (dac_continuous_enable(dac) == ESP_OK) {
    // Ease the amplifier up to the PCM midpoint once to avoid a step at the first tap.
    uint8_t bias[256];
    for (unsigned i = 0; i < sizeof(bias); ++i) bias[i] = (i + 1) / 2;
    if (dac_continuous_write(dac, bias, sizeof(bias), nullptr, 30) == ESP_OK) return true;
    dac_continuous_disable(dac);
  }
  dac_continuous_del_channels(dac);
  dac = nullptr;
  return false;
}

// A timeout can still have copied part of the PCM block into DMA.
bool writeDacSamples(uint8_t* data, size_t count) {
  unsigned stalls = 0;
  while (count) {
    if (commandWaiting(0)) return false;
    size_t loaded = 0;
    const auto err = dac_continuous_write(dac, data, count, &loaded, 30);
    if (err != ESP_OK && err != ESP_ERR_TIMEOUT) return false;
    data += loaded;
    count -= loaded;
    if (loaded) stalls = 0;
    else if (++stalls == 3) return false;
  }
  return true;
}

bool playDac(const Pattern& pattern) {
  const uint32_t start = millis();
  uint32_t duration = 0;
  uint8_t buffer[128];
  for (unsigned i = 0; i < pattern.count; ++i) {
    const Note note = pattern.notes[i];
    duration += note.ms;
    const unsigned step = volumeStep.load();
    const unsigned gain = step ? pattern.gain + (127 - pattern.gain) * (step - 1) / 3 : 0;
    Voice voice(note, gain);
    for (uint32_t pos = 0; pos < voice.samples;) {
      const size_t count = std::min<size_t>(sizeof(buffer), voice.samples - pos);
      for (size_t j = 0; j < count; ++j) buffer[j] = voice.next();
      if (!writeDacSamples(buffer, count)) return false;
      pos += count;
    }
  }
  // DMA may still be draining the last few milliseconds after the final write.
  const uint32_t elapsed = millis() - start;
  return elapsed >= duration || !commandWaiting(pdMS_TO_TICKS(duration - elapsed));
}
#endif

bool playPattern(const Pattern& pattern) {
  if (commandWaiting(0)) return false;
#ifndef DESKBUDDY_WOKWI
  if (dac) return playDac(pattern);
#endif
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
    if (dac) {
      // Return to the speaker's idle bias even when a note was interrupted.
      uint8_t silence[4] = {128, 128, 128, 128};
      dac_continuous_write(dac, silence, sizeof(silence), nullptr, 30);
    }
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

void soundBegin() {
  Preferences settings;
  if (settings.begin("desk-audio", true)) {
    const auto saved = settings.getUChar("volume", settings.getBool("enabled", true) ? 1 : 0);
    volumeStep = saved <= 4 ? saved : 1;
    settings.end();
  }
  speakerPin = deviceConfig().speakerPin;
  commands = xQueueCreate(1, sizeof(Playback));
  if (!commands) return;
#ifndef DESKBUDDY_WOKWI
  if (!beginDac())
#endif
  {
    if (!ledcAttach(speakerPin, 2000, 10)) {
      vQueueDelete(commands);
      commands = nullptr;
      return;
    }
    ledcWrite(speakerPin, 0);
  }
  if (xTaskCreate(audioTask, "desk-audio", 3072, nullptr, 2, nullptr) != pdPASS) {
#ifndef DESKBUDDY_WOKWI
    if (dac) {
      dac_continuous_disable(dac);
      dac_continuous_del_channels(dac);
      dac = nullptr;
    } else
#endif
    ledcDetach(speakerPin);
    vQueueDelete(commands);
    commands = nullptr;
  }
}

unsigned soundVolume() { return volumeStep.load() * 25; }
bool soundEnabled() { return volumeStep.load() != 0; }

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
