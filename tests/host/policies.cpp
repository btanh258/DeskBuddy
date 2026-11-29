#include "data.h"
#include "device_config.h"
#include "firmware_format.h"
#include "printer_power.h"
#include <Preferences.h>

#include <cassert>
#include <cstring>

namespace {
time_t now = 0;
constexpr time_t Day = 1775001600;  // 2026-04-01 00:00 UTC
}

unsigned long millis() { return 0; }
time_t testTime(time_t* out) { if (out) *out = now; return now; }

bool testLocalTime(const time_t* value, tm* out) {
  const tm* converted = std::gmtime(value);
  if (converted) *out = *converted;
  return converted != nullptr;
}

int main() {
  assert(printerConfirmedIdle("ready", "standby", "Idle", true, false));
  assert(printerConfirmedIdle("ready", "complete", "Ready", true, false));
  assert(!printerConfirmedIdle("ready", "printing", "Printing", true, true));
  assert(!printerConfirmedIdle("ready", "paused", "Idle", true, false));
  assert(!printerConfirmedIdle("ready", "standby", "Ready", false, false));
  assert(!printerConfirmedIdle("ready", "standby", "", true, false));
  assert(!printerConfirmedIdle("", "standby", "Idle", true, false));
  PrinterData printer;
  const auto offline = plugOffState(printer, false);
  assert(offline == PlugOffState::Offline);
  assert(!canTurnPlugOff(offline, false));
  assert(canTurnPlugOff(offline, true));
  strcpy(printer.state, "disconnected");
  assert(plugOffState(printer, true) == PlugOffState::Offline);
  strcpy(printer.state, "standby");
  printer.powerOffSafe = true;
  assert(canTurnPlugOff(plugOffState(printer, true), false));
  printer.powerOffSafe = false;
  for (const char* state : {"printing", "paused"}) {
    strcpy(printer.state, state);
    printer.jobActive = true;
    assert(!canTurnPlugOff(plugOffState(printer, true), true));
  }
  printer.issue = PrinterIssue::Unauthorized;
  assert(!canTurnPlugOff(plugOffState(printer, false), true));
  assert(!plugCommandExpired(5499, 500));
  assert(plugCommandExpired(5500, 500));
  assert(!plugCommandExpired(100, UINT32_MAX - 100));

  firmware::Version oldVersion, newVersion;
  assert(oldVersion.parse("2.0.1") && newVersion.parse("v2.0.2"));
  assert(newVersion.newerThan(oldVersion) && !(newVersion == oldVersion));
  assert(!newVersion.parse("v2.0.2-beta"));
  assert(!newVersion.parse("v1000000.0.0"));

  auto& dose = g_work.meds[0];
  dose.enabled = true;
  assert(!clockReady() && workTick1s(false) == 0);
  now = Day + 8 * 3600 + 45 * 60;
  assert(clockReady() && workTick1s(false) == 4 && g_work.medEventMissed);
  workMedDismiss(0);
  assert(!dose.taken && workTick1s(false) == 0);

  now = Day + 86400 + 8 * 3600;
  assert(workTick1s(false) == 4 && !g_work.medEventMissed);
  workMedSnooze(0);
  now += 599;
  assert(workTick1s(false) == 0);
  ++now;
  assert(workTick1s(false) == 4 && !g_work.medEventMissed);
  workMedTaken(0);
  assert(dose.taken && workTick1s(false) == 0);

  now = Day + 2 * 86400 + 23 * 3600 + 55 * 60;
  dose.hour = 23;
  dose.minute = 55;
  assert(workTick1s(false) == 4 && !g_work.medEventMissed);
  workMedSnooze(0);
  now += 600;
  assert(workTick1s(false) == 0 && dose.snoozeUntil == 0);

  now = Day + 4 * 86400 + 9 * 3600;
  g_timer.alarms[0].hour = 8;
  g_timer.alarms[0].enabled = true;
  bool missed = false;
  int day = -1;
  assert(dueAlarm(missed, day) == 0 && missed);
  g_timer.alarms[0].firedDay = day;
  assert(dueAlarm(missed, day) == -1);

  deviceConfigBegin();
  assert(deviceConfigReady() && !integrationConfig().printerEnabled && !*deviceConfig().printerHost);
  auto legacy = deviceConfig();
  auto legacyPurifier = purifierConfig();
  strcpy(legacy.printerHost, "printer.local");
  strcpy(legacyPurifier.address, "192.168.1.10");
  strcpy(legacyPurifier.token, "00000000000000000000000000000000");
  Preferences storage;
  storage.putBytes("v1", &legacy, sizeof(legacy));
  storage.putBytes("purifier-v1", &legacyPurifier, sizeof(legacyPurifier));
  deviceConfigBegin();
  assert(deviceConfigReady() && integrationConfig().printerEnabled && integrationConfig().purifierEnabled);
  assert(storage.isKey("v2") && storage.isKey("v1"));

  auto edited = integrationConfig();
  auto editedPurifier = purifierConfig();
  strcpy(edited.weatherTimezone, "America/New_York");
  edited.purifierEnabled = false;
  editedPurifier.address[0] = editedPurifier.token[0] = '\0';
  Preferences::writable = false;
  assert(!saveDeviceConfig(legacy, editedPurifier, edited));
  deviceConfigBegin();
  assert(deviceConfigReady() && integrationConfig().purifierEnabled);
  Preferences::writable = true;
  assert(saveDeviceConfig(legacy, editedPurifier, edited));
  deviceConfigBegin();
  assert(deviceConfigReady() && !integrationConfig().purifierEnabled && !*purifierConfig().token);
  assert(strcmp(integrationConfig().weatherTimezone, "America/New_York") == 0);

  const uint8_t damaged = 0;
  storage.putBytes("v2", &damaged, 1);
  deviceConfigBegin();
  assert(!deviceConfigReady() && storage.getBytesLength("v2") == 1);
}
