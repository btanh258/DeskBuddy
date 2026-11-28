#ifdef DESKBUDDY_WOKWI
#include <Arduino.h>
#include "ui.h"
#include "sim_buttons.h"

namespace {
// Wokwi keys 1-8 open pages and alerts. Key 9 presses the dialog's primary
// action and key 0 uses Snooze when the current dialog offers it.
const int pins[] = {16, 17, 22, 4, 18, 19, 21, 23, 5, 25};
bool held[sizeof(pins) / sizeof(pins[0])] = {};
}

void simButtonsBegin() {
  for (int pin : pins) pinMode(pin, INPUT_PULLUP);
}

void simButtonsTick() {
  for (size_t i = 0; i < sizeof(pins) / sizeof(pins[0]); ++i) {
    const bool down = digitalRead(pins[i]) == LOW;
    const bool pressed = down && !held[i];
    held[i] = down;
    if (!pressed) continue;
    if (i == 0) uiSimNextPage();
    if (i == 1) {
      beepTouch();
      g_timer.cdStart(5);
      uiShowToast("Countdown: 5 seconds");
    }
    if (i == 2) {
      // Same dialog the real eye reminder shows (1.3.5), not the old toast.
      uiShowReminder(3, -1, "Rest eyes", "Look far away for 20 seconds");
    }
    if (i == 3) {
      // Alarm 1 with its own set time (default 07:00).
      char timeStr[8];
      snprintf(timeStr, sizeof(timeStr), "%02d:%02d",
               g_timer.alarms[0].hour, g_timer.alarms[0].minute);
      uiShowReminder(6, 0, "Alarm 1", timeStr);
    }
    if (i == 4) uiShowReminder(1, -1, "Drink water", "1 glass - 250 ml");
    if (i == 5) uiShowReminder(2, -1, "Move break", "Walk 5 min - stand up, stretch");
    if (i == 6) uiShowReminder(PrintCompleteReminder, -1, "Print complete", "Test_print.gcode");
    if (i == 7) {
      uiShowReminder(7, -1, "Printer error",
                     "Heater extruder not heating at expected rate");
    }
    if (i == 8) uiSimReminderAction();
    if (i == 9) uiSimReminderSnooze();
  }
}
#endif
