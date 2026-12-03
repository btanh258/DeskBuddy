#include "data.h"
#include "device_config.h"
#include <Preferences.h>
#include <algorithm>
#include <atomic>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
namespace {

struct Note {
  uint16_t hz;
  uint16_t ms;
};

struct Pattern {
  const Note* notes;
  uint8_t count;
  uint8_t gain;
  uint8_t priority;
  bool printer = false;
  uint16_t repeatGapMs = 0;
};

constexpr Note tap[] = {{740, 32}};
constexpr Note routine[] = {{784, 100}, {0, 55}, {659, 180}};
constexpr Note medicine[] = {
    {659, 120}, {0, 65}, {880, 160}, {0, 280}, {659, 120}, {0, 65}, {880, 160}};
constexpr Note printDone[] = {{523, 95}, {0, 35}, {659, 105}, {0, 35}, {784, 200}};
constexpr Note alarm[] = {
    {659, 120}, {0, 65}, {784, 120}, {0, 65}, {988, 160}, {0, 70}, {784, 145}};
constexpr Note printError[] = {{880, 155}, {0, 95}, {622, 210}, {0, 180}, {622, 145}};

constexpr Pattern tapCue{tap, sizeof(tap) / sizeof(Note), 27, 1};
constexpr Pattern routineCue{routine, sizeof(routine) / sizeof(Note), 38, 2, false, 5000};
constexpr Pattern medicineCue{medicine, sizeof(medicine) / sizeof(Note), 45, 4, false, 5000};
constexpr Pattern printDoneCue{printDone, sizeof(printDone) / sizeof(Note), 44, 2, true};
constexpr Pattern alarmCue{alarm, sizeof(alarm) / sizeof(Note), 45, 3, false, 2500};
constexpr Pattern printErrorCue{printError, sizeof(printError) / sizeof(Note), 50, 3, true, 4000};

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

bool playPattern(const Pattern& pattern) {
  if (commandWaiting(0)) return false;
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
  if (!ledcAttach(speakerPin, 2000, 10)) {
    vQueueDelete(commands);
    commands = nullptr;
    return false;
  }
  ledcWrite(speakerPin, 0);
  if (xTaskCreate(audioTask, "desk-audio", 3072, nullptr, 2, nullptr) != pdPASS) {
    ledcDetach(speakerPin);
    vQueueDelete(commands);
    commands = nullptr;
    return false;
  }
  return true;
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
