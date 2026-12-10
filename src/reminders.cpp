#include "data.h"
#include "local_preferences.h"
#include "night_sleep.h"

#include <algorithm>
#include <limits.h>

TimerMgr g_timer;
WorkMgr g_work;

bool clockReady() { return time(nullptr) >= ClockValidSince; }

namespace {

bool readClock(struct tm& calendar, time_t& now) {
  now = time(nullptr);
  return now >= ClockValidSince && localtime_r(&now, &calendar);
}

int dayKey(const struct tm& calendar) {
  return calendar.tm_year * 1000 + calendar.tm_yday;
}

time_t localTimeAt(struct tm day, int hour, int minute, int dayOffset = 0) {
  day.tm_mday += dayOffset;
  day.tm_hour = hour;
  day.tm_min = minute;
  day.tm_sec = 0;
  day.tm_isdst = -1;
  return mktime(&day);
}

// The sleep window ends within one local day, so today and tomorrow suffice.
time_t nextMedicineWake(time_t now, const tm& local, time_t end) {
  if (end <= now) return 0;
  time_t wake = end;
  for (int offset = 0; offset <= 1; ++offset) {
    tm day = local;
    day.tm_mday += offset;
    day.tm_hour = 12;
    day.tm_isdst = -1;
    if (mktime(&day) == -1) continue;
    const int key = dayKey(day);
    for (int i = 0; i < g_work.medCount; ++i) {
      const auto& dose = g_work.meds[i];
      if (!dose.enabled) continue;
      for (const auto& old : dose.carried) {
        if (old.until <= now) return 0;
        wake = std::min(wake, static_cast<time_t>(old.until) - nightAlarmLeadSeconds);
      }
      if (dose.firedYday > key || dose.dismissedDay == key) continue;
      const bool fired = dose.firedYday == key;
      if (fired && dose.taken) continue;
      if (fired && !dose.snoozeUntil) return 0;
      const int minute = !fired && dose.nextMinute >= 0 ? dose.nextMinute : dose.hour * 60 + dose.minute;
      auto at = localTimeAt(day, minute / 60, minute % 60);
      if (dose.snoozeUntil && dose.firedYday <= key) {
        if (dose.snoozeUntil <= now) return 0;
        wake = std::min(wake, dose.snoozeUntil - nightAlarmLeadSeconds);
        if (fired) continue;
      }
      if (at <= now) return 0;  // Let the pending reminder be displayed.
      wake = std::min(wake, at - nightAlarmLeadSeconds);
    }
  }
  return wake > now ? wake : 0;
}

time_t wakeBeforeAlarm(time_t now, const struct tm& local, time_t wake) {
  for (const auto& alarm : g_timer.alarms) {
    if (!alarm.enabled) continue;
    auto at = localTimeAt(local, alarm.hour, alarm.minute);
    if (at <= now || alarm.firedDay >= dayKey(local)) {
      if (at <= now && alarm.firedDay < dayKey(local)) return 0;  // Today's alarm is still due.
      at = localTimeAt(local, alarm.hour, alarm.minute, 1);
    }
    if (at <= now) return 0;
    wake = std::min(wake, at - nightAlarmLeadSeconds);
  }
  return nextMedicineWake(now, local, wake);
}

void upgradeDay(int& key, const struct tm& calendar) {
  // Earlier firmware saved only the day of year in the same NVS keys.
  if (key >= 0 && key < 366) {
    key = key == calendar.tm_yday ? dayKey(calendar) : -1;
  }
}

void syncWaterDate(const struct tm& calendar) {
  const int previousKey = g_work.waterYday;
  upgradeDay(g_work.waterYday, calendar);
  const int today = dayKey(calendar);
  if (previousKey >= 0 && g_work.waterYday != today) g_work.waterGlasses = 0;
  g_work.waterYday = today;
  g_work.waterGlasses = std::min(WORK_WATER_MAX, g_work.waterGlasses + g_work.pendingWaterGlasses);
  g_work.pendingWaterGlasses = 0;
}

unsigned long lastWorkTick = 0;
bool workClockStarted = false;
uint32_t breakRemainingMs = 0, workRemainderMs = 0;

void resetWorkClock() {
  lastWorkTick = millis();
  workClockStarted = true;
}

void resetSitting() {
  breakRemainingMs = workRemainderMs = 0;
  g_work.sitSec = 0;
  g_work.sinceMove = 0;
  g_work.sinceWater = 0;
  g_work.sinceEye = 0;
  g_work.snoozeMoveAt = -1;
  g_work.snoozeWaterAt = -1;
  g_work.snoozeEyeAt = -1;
  resetWorkClock();
}

void advanceSitting() {
  const unsigned long now = millis();
  if (!workClockStarted) {
    lastWorkTick = now;
    workClockStarted = true;
  }
  const uint32_t elapsed = now - lastWorkTick;
  lastWorkTick = now;
  const auto resting = std::min(elapsed, breakRemainingMs);
  breakRemainingMs -= resting;
  if (!g_work.running || g_work.paused) return;
  const uint64_t working = static_cast<uint64_t>(elapsed - resting) + workRemainderMs;
  const long seconds = working / 1000;
  workRemainderMs = working % 1000;
  g_work.sitSec += seconds;
  g_work.sinceMove += seconds;
  g_work.sinceWater += seconds;
  g_work.sinceEye += seconds;
}

bool sittingReminderDue(long elapsed, long interval, long& snoozeAt) {
  if (snoozeAt >= 0) {
    if (g_work.sitSec < snoozeAt) return false;
    snoozeAt = -1;
    return true;
  }
  return elapsed >= interval;
}

// Retain the original occurrence before the daily fields are reused.
void carryPreviousDose(MedDose& dose, int today) {
  const int day = dose.firedYday;
  if (day < 0 || day >= today) return;
  if (dose.enabled && !dose.taken && dose.dismissedDay != day && dose.carriedOn(day) == dose.carried.end()) {
    tm date{};
    date.tm_year = day / 1000;
    date.tm_mday = day % 1000 + 1;
    const time_t due = dose.snoozeUntil ? dose.snoozeUntil : localTimeAt(date, dose.hour, dose.minute);
    dose.carried.push_back({due, day, dose.hour * 60 + dose.minute});
  }
  dose.snoozeUntil = 0;
  dose.firedYday = -1;
}

int medicationTick(bool overlayBusy, PendingMedicine pendingDoses) {
  struct tm calendar{};
  time_t now;
  if (!readClock(calendar, now)) return 0;

  syncWaterDate(calendar);
  const int today = dayKey(calendar);
  const int minute = calendar.tm_hour * 60 + calendar.tm_min;
  int pending = -1;
  const CarriedDose* carried = nullptr;
  for (int i = 0; i < WORK_MED_MAX; ++i) {
    auto& dose = g_work.meds[i];
    upgradeDay(dose.firedYday, calendar);
    if (dose.firedYday > today) continue;
    carryPreviousDose(dose, today);
    if (i < g_work.medCount && dose.enabled && pending < 0) {
      for (const auto& old : dose.carried) {
        const bool shown = pendingDoses.carriedVisible && pendingDoses.carriedVisible(i, old.day);
        if (now >= old.until && !shown) {
          pending = i;
          carried = &old;
          break;
        }
      }
    }
    if (dose.firedYday != today) {
      if (dose.nextMinute >= 0) {
        dose.hour = dose.nextMinute / 60;
        dose.minute = dose.nextMinute % 60;
        dose.nextMinute = -1;
      }
      dose.taken = false;
      dose.snoozeUntil = 0;
    }
    if ((pendingDoses.day == today && (pendingDoses.slots & (1U << i))) ||
        (overlayBusy && i == g_work.medEventSlot && dose.firedYday == today)) continue;
    if (i >= g_work.medCount || !dose.enabled || dose.taken || dose.dismissedDay == today) continue;

    if (dose.snoozeUntil) {
      if (pending < 0 && now >= dose.snoozeUntil) pending = i;
      continue;
    }

    const int scheduled = dose.hour * 60 + dose.minute;
    if (dose.firedYday != today && minute >= scheduled) {
      dose.firedYday = today;
    }
    if (pending < 0 && dose.firedYday == today) pending = i;
  }

  if (overlayBusy || pending < 0) return 0;
  g_work.medEventSlot = pending;
  const auto& dose = g_work.meds[pending];
  g_work.medEventDay = carried ? carried->day : dose.firedYday;
  const auto dueAt = carried ? carried->until : dose.snoozeUntil;
  g_work.medEventMissed = dueAt ? now - dueAt >= 30 * 60 : minute - (dose.hour * 60 + dose.minute) >= 30;
  return 4;
}

MedDose* activeDose(int slot, int day, time_t& now) {
  struct tm calendar{};
  if (slot < 0 || slot >= g_work.medCount || slot >= WORK_MED_MAX || !readClock(calendar, now) ||
      day > dayKey(calendar)) return nullptr;
  auto& dose = g_work.meds[slot];
  const auto old = dose.carriedOn(day);
  if (old != dose.carried.end()) return dose.enabled && now >= old->until ? &dose : nullptr;
  if (day != dayKey(calendar) && !dose.snoozeUntil) return nullptr;
  return dose.enabled && dose.firedYday == day && !dose.taken && dose.dismissedDay != day &&
         now >= dose.snoozeUntil ? &dose : nullptr;
}

}  // namespace

int workLocalDay() {
  struct tm calendar{};
  time_t now;
  return readClock(calendar, now) ? dayKey(calendar) : -1;
}

NightSleepPlan planNightSleep(time_t now) {
  const auto& settings = nightSleepSettings;
  if (!settings.enabled || settings.startMinute == settings.endMinute) return {};
  struct tm local{};
  if (now < ClockValidSince || !localtime_r(&now, &local)) return {};
  const int minute = local.tm_hour * 60 + local.tm_min;
  const bool overnight = settings.startMinute > settings.endMinute;
  const bool afterStart = minute >= settings.startMinute;
  const bool beforeEnd = minute < settings.endMinute;
  if (!(overnight ? afterStart || beforeEnd : afterStart && beforeEnd)) return {};
  const auto end = localTimeAt(local, settings.endMinute / 60, settings.endMinute % 60,
                               overnight && afterStart ? 1 : 0);
  if (end <= now) return {};

  const auto wake = wakeBeforeAlarm(now, local, end);
  return wake ? NightSleepPlan{wake, end, NightSleepMode::Scheduled, wake < end} : NightSleepPlan{};
}

NightSleepPlan planNightSleepNow(time_t now) {
  struct tm local{};
  if (now < ClockValidSince || !localtime_r(&now, &local)) return {0, 0, NightSleepMode::Manual};
  const int endMinute = nightSleepSettings.endMinute;
  auto end = localTimeAt(local, endMinute / 60, endMinute % 60);
  if (end <= now) end = localTimeAt(local, endMinute / 60, endMinute % 60, 1);
  const auto wake = wakeBeforeAlarm(now, local, end);
  return wake ? NightSleepPlan{wake, 0, NightSleepMode::Manual, wake < end} : NightSleepPlan{};
}

bool inAlarmWakeWindow(time_t now, const NightSleepPlan& previous) {
  return previous.mode == NightSleepMode::Scheduled && previous.wakeAt >= ClockValidSince &&
         now >= previous.wakeAt && now < previous.endAt;
}

bool printerQuietHours(time_t now) {
  struct tm calendar{};
  return now < ClockValidSince || !localtime_r(&now, &calendar) ||
         calendar.tm_hour >= 22 || calendar.tm_hour < 6;
}

void TimerMgr::tick(unsigned long nowMs) {
  if (!cdRunning) return;
  const unsigned long seconds = (nowMs - cdLastTickMs) / 1000;
  cdLastTickMs += seconds * 1000;
  if (seconds < static_cast<unsigned long>(cdLeftSec)) {
    cdLeftSec -= static_cast<long>(seconds);
    return;
  }
  cdLeftSec = 0;
  cdRunning = false;
  cdDone = true;
}

void TimerMgr::cdStart(long seconds) {
  cdPaused = false;
  cdTotalSec = seconds > 0 ? seconds : 0;
  cdLeftSec = cdTotalSec;
  cdRunning = cdLeftSec > 0;
  cdDone = false;
  cdLastTickMs = millis();
}

void TimerMgr::cdStop() {
  cdPaused = false;
  cdRunning = false;
  cdLeftSec = 0;
  cdDone = false;
}

long TimerMgr::swElapsedMs(unsigned long nowMs) const {
  const uint64_t elapsed = static_cast<uint64_t>(swAccumMs) + (swRunning ? nowMs - swStartMs : 0);
  return elapsed > LONG_MAX ? LONG_MAX : static_cast<long>(elapsed);
}

int dueAlarm(bool& missed, int& day) {
  struct tm calendar{};
  time_t now;
  if (!readClock(calendar, now)) return -1;

  day = dayKey(calendar);
  const int minute = calendar.tm_hour * 60 + calendar.tm_min;
  for (int i = 0; i < 2; ++i) {
    const auto& alarm = g_timer.alarms[i];
    const int scheduled = alarm.hour * 60 + alarm.minute;
    if (alarm.enabled && alarm.firedDay < day && scheduled <= minute) {
      missed = scheduled < minute;
      return i;
    }
  }
  return -1;
}

void alarmScheduleChanged(int slot, bool timeChanged) {
  auto& alarm = g_timer.alarms[slot];
  struct tm calendar{};
  time_t now;
  if (!readClock(calendar, now)) {
    if (timeChanged) alarm.firedDay = -1;
    return;
  }
  if (alarm.hour * 60 + alarm.minute >= calendar.tm_hour * 60 + calendar.tm_min) {
    if (timeChanged) alarm.firedDay = -1;
  } else if (alarm.enabled || timeChanged) {
    alarm.firedDay = max(alarm.firedDay, dayKey(calendar));
  }
}

int workTick1s(bool overlayBusy, PendingMedicine pendingDoses) {
  advanceSitting();
  const int medicationReminder = medicationTick(overlayBusy, pendingDoses);
  if (medicationReminder) return medicationReminder;
  if (overlayBusy || !g_work.running || g_work.paused || breakRemainingMs) return 0;

  if (sittingReminderDue(g_work.sinceMove, WORK_MOVE_EVERY_SEC, g_work.snoozeMoveAt)) {
    g_work.sinceMove = 0;
    return 2;
  }
  if (sittingReminderDue(g_work.sinceWater, WORK_WATER_EVERY_SEC, g_work.snoozeWaterAt)) {
    g_work.sinceWater = 0;
    return 1;
  }
  if (sittingReminderDue(g_work.sinceEye, WORK_EYE_EVERY_SEC, g_work.snoozeEyeAt)) {
    g_work.sinceEye = 0;
    return 3;
  }
  return 0;
}

bool workBreakActive() { return breakRemainingMs != 0; }

void workSetRemainingBreak(uint32_t ms) {
  advanceSitting();
  breakRemainingMs = ms;
}

void workBeginBreak(uint32_t seconds) {
  advanceSitting();
  breakRemainingMs = std::max(breakRemainingMs, static_cast<uint32_t>(seconds * 1000));
}

void workStart() {
  g_work.running = true;
  g_work.paused = false;
  resetSitting();
}

void workStop() {
  g_work.running = false;
  g_work.paused = false;
  resetSitting();
}

void workPauseToggle() {
  if (!g_work.running) return;
  advanceSitting();
  g_work.paused = !g_work.paused;
  resetWorkClock();
}

void workAddGlass() {
  if (g_work.running) {
    advanceSitting();
    g_work.sinceWater = 0;
    g_work.snoozeWaterAt = -1;
  }
  struct tm calendar{};
  time_t now;
  const bool dayKnown = readClock(calendar, now);
  if (dayKnown) syncWaterDate(calendar);
  int& count = dayKnown ? g_work.waterGlasses : g_work.pendingWaterGlasses;
  if (count < WORK_WATER_MAX) ++count;
}

static void snoozeWorkReminder(long& deadline) {
  deadline = g_work.sitSec + WORK_SNOOZE_SEC;
  persistUserState(true);
}

void workSnoozeWater() { snoozeWorkReminder(g_work.snoozeWaterAt); }
void workSnoozeMove() { snoozeWorkReminder(g_work.snoozeMoveAt); }
void workSnoozeEye() { snoozeWorkReminder(g_work.snoozeEyeAt); }

bool workMedTaken(int slot, int day) {
  time_t now;
  auto* dose = activeDose(slot, day, now);
  if (!dose) return false;
  auto old = dose->carriedOn(day);
  if (old != dose->carried.end()) dose->carried.erase(old);
  else {
    dose->taken = true;
    dose->snoozeUntil = 0;
  }
  g_work.medEventSlot = -1;
  return true;
}

bool workMedDismiss(int slot, int day) {
  time_t now;
  auto* dose = activeDose(slot, day, now);
  if (!dose) return false;
  auto old = dose->carriedOn(day);
  if (old != dose->carried.end()) dose->carried.erase(old);
  else {
    dose->dismissedDay = day;
    dose->snoozeUntil = 0;
  }
  g_work.medEventSlot = -1;
  return true;
}

bool workMedSnooze(int slot, int day) {
  time_t now;
  auto* dose = activeDose(slot, day, now);
  if (!dose) return false;
  const auto old = dose->carriedOn(day);
  if (old != dose->carried.end()) old->until = now + WORK_SNOOZE_SEC;
  else dose->snoozeUntil = now + WORK_SNOOZE_SEC;
  g_work.medEventSlot = -1;
  return true;
}

void workSetMedCount(int count) { g_work.medCount = constrain(count, 1, WORK_MED_MAX); }

void workSetMedTime(int slot, int minuteOfDay) {
  if (slot < 0 || slot >= WORK_MED_MAX || minuteOfDay < 0 || minuteOfDay >= 1440) return;
  auto& dose = g_work.meds[slot];
  const int current = dose.hour * 60 + dose.minute;
  if (minuteOfDay == current) {
    dose.nextMinute = -1;
    return;
  }
  struct tm calendar{};
  time_t now;
  const bool validClock = readClock(calendar, now);
  if (validClock) carryPreviousDose(dose, dayKey(calendar));
  const bool keepToday = dose.snoozeUntil || dose.taken || (dose.firedYday >= 0 && dose.dismissedDay == dose.firedYday);
  if (keepToday && (!validClock || dose.firedYday >= dayKey(calendar))) {
    dose.nextMinute = minuteOfDay;
    return;
  }
  dose.nextMinute = -1;
  dose.hour = minuteOfDay / 60;
  dose.minute = minuteOfDay % 60;
  dose.snoozeUntil = 0;
  // Completed and dismissed doses retain their calendar-day acknowledgement.
  if (!dose.taken && dose.dismissedDay != dose.firedYday) dose.firedYday = -1;
}
