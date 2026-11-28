#include "data.h"
#include "device_config.h"
#include <Preferences.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

namespace {

struct Note {
  uint16_t frequency;
  uint16_t durationMs;
  uint16_t duty = 0;  // zero uses the standard tone duty
};
struct Pattern {
  const Note* notes;
  uint8_t count;
  uint8_t priority;
};

constexpr Note alarmNotes[] = {
    {1320, 180}, {0, 120}, {1760, 180}, {0, 120},
    {1320, 180}, {0, 120}, {1760, 180}, {0, 120},
    {1320, 180}, {0, 120}, {1760, 180},
};
constexpr Note medNotes[] = {
    {880, 200}, {0, 100}, {1174, 200}, {0, 200},
    {880, 200}, {0, 100}, {1174, 200},
};
constexpr Note eyeNotes[] = {{1440, 90}, {0, 50}, {1920, 110}};
// Shared by the light switch and every short control acknowledgement.
constexpr Note tapNotes[] = {{1800, 15, 184}};
constexpr Pattern tapPattern{tapNotes, sizeof(tapNotes) / sizeof(Note), 1};
constexpr Note printCompleteNotes[] = {
    {1320, 300}, {0, 1050}, {1520, 300}, {0, 1050}, {1760, 300},
};
constexpr Pattern printCompletePattern{printCompleteNotes, sizeof(printCompleteNotes) / sizeof(Note), 2};
constexpr Pattern eyePattern{eyeNotes, sizeof(eyeNotes) / sizeof(Note), 2};
constexpr Pattern alarmPattern{alarmNotes, sizeof(alarmNotes) / sizeof(Note), 3};
constexpr Pattern medicinePattern{medNotes, sizeof(medNotes) / sizeof(Note), 4};

bool outputReady = false, soundOn = true;
bool alarmLooping = false;
Pattern active{};
Pattern pending{};
size_t noteIndex = 0;
unsigned long noteStartedMs = 0;
esp_timer_handle_t tapTimer = nullptr;
SemaphoreHandle_t tapMutex = nullptr;
int64_t tapStopUs = 0;

void finishTap(void*) {
  xSemaphoreTake(tapMutex, portMAX_DELAY);
  if (tapStopUs && esp_timer_get_time() >= tapStopUs) {
    ledcWrite(deviceConfig().speakerPin, 0);
    tapStopUs = 0;
  }
  xSemaphoreGive(tapMutex);
}

void armTapTimer() {
  if (!tapTimer) return;
  constexpr uint64_t durationUs = tapNotes[0].durationMs * 1000;
  xSemaphoreTake(tapMutex, portMAX_DELAY);
  tapStopUs = esp_timer_get_time() + durationUs;
  if (esp_timer_start_once(tapTimer, durationUs) != ESP_OK) tapStopUs = 0;
  xSemaphoreGive(tapMutex);
}

void cancelTapTimer() {
  if (!tapTimer) return;
  xSemaphoreTake(tapMutex, portMAX_DELAY);
  if (tapStopUs) {
    tapStopUs = 0;
    esp_timer_stop(tapTimer);
  }
  xSemaphoreGive(tapMutex);
}

bool tapTimerArmed() {
  if (!tapTimer) return false;
  xSemaphoreTake(tapMutex, portMAX_DELAY);
  const bool armed = tapStopUs != 0;
  xSemaphoreGive(tapMutex);
  return armed;
}

void applyNote() {
  const auto& note = active.notes[noteIndex];
  ledcWriteTone(deviceConfig().speakerPin, note.frequency);
  if (note.duty) ledcWrite(deviceConfig().speakerPin, note.duty);
  noteStartedMs = millis();
}

void startPattern(Pattern pattern) {
  cancelTapTimer();
  active = pattern;
  noteIndex = 0;
  applyNote();
  if (active.notes == tapNotes) armTapTimer();
}

void requestPattern(Pattern pattern) {
  if (!outputReady || !soundOn) return;
  if (!active.count) {
    startPattern(pattern);
  } else if (pattern.priority > active.priority) {
    if (active.priority > 1 && pending.priority < active.priority) pending = active;
    startPattern(pattern);
  } else if (pattern.priority > 1 && pending.priority <= pattern.priority) {
    pending = pattern;
  }
}

}  // namespace

void soundBegin() {
  Preferences settings;
  if (settings.begin("desk-audio", true)) {
    soundOn = settings.getBool("enabled", true);
    settings.end();
  }
  outputReady = ledcAttach(deviceConfig().speakerPin, 2000, 8);
  if (!outputReady) return;
  ledcWriteTone(deviceConfig().speakerPin, 0);
  if (!tapTimer) {
    if (!tapMutex) tapMutex = xSemaphoreCreateMutex();
    if (tapMutex) {
      esp_timer_create_args_t timer{};
      timer.callback = finishTap;
      timer.name = "desk-tap";
      esp_timer_create(&timer, &tapTimer);
    }
  }
}

bool soundEnabled() { return soundOn; }

void soundSetEnabled(bool enabled) {
  if (soundOn == enabled) return;
  soundOn = enabled;
  if (!enabled) {
    alarmLooping = false;
    cancelTapTimer();
    active = {};
    pending = {};
    if (outputReady) ledcWriteTone(deviceConfig().speakerPin, 0);
  }
  Preferences settings;
  if (settings.begin("desk-audio", false)) {
    settings.putBool("enabled", enabled);
    settings.end();
  }
}

void soundTick() {
  if (!active.count || millis() - noteStartedMs < active.notes[noteIndex].durationMs) {
    return;
  }
  // The ESP timer ends the tap even when LVGL is in a long display flush.
  if (active.notes == tapNotes && tapTimerArmed()) return;
  if (++noteIndex < active.count) {
    applyNote();
    return;
  }
  if (pending.count) {
    auto next = pending;
    pending = {};
    startPattern(next);
    return;
  }
  if (alarmLooping) {
    startPattern(alarmPattern);
    return;
  }
  active = {};
  ledcWriteTone(deviceConfig().speakerPin, 0);
}

void beepAlarm() { requestPattern(alarmPattern); }

void alarmLoopStart() {
  if (!outputReady || !soundOn || alarmLooping) return;
  alarmLooping = true;
  requestPattern(alarmPattern);
}

void alarmLoopStop() {
  if (!alarmLooping) return;
  alarmLooping = false;
  cancelTapTimer();
  active = {};
  pending = {};
  if (outputReady) ledcWriteTone(deviceConfig().speakerPin, 0);
}

void beepPrintComplete() { requestPattern(printCompletePattern); }

void beepMed() { requestPattern(medicinePattern); }

void beepEye() { requestPattern(eyePattern); }
void beepTouch() {
  // Keep an active reminder or completion chime intelligible.
  if (outputReady && soundOn && !active.count) startPattern(tapPattern);
}
