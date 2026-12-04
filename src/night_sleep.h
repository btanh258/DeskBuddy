#pragma once

#include <ctime>

struct NightSleepSettings {
  bool enabled = true;
  int startMinute = 23 * 60;
  int endMinute = 7 * 60;
};

inline NightSleepSettings nightSleepSettings;
inline constexpr time_t nightAlarmLeadSeconds = 60;
inline constexpr time_t nightSleepTestSeconds = 60;

enum class NightSleepMode { None, Scheduled, Test, Manual };

struct NightSleepPlan {
  time_t wakeAt = 0;
  time_t endAt = 0;
  NightSleepMode mode = NightSleepMode::None;
};

NightSleepPlan planNightSleep(time_t now);
NightSleepPlan planNightSleepNow(time_t now);
// The one-off test has no scheduled window to resume after waking.
inline NightSleepPlan planNightSleepTest(time_t now) {
  return {now + nightSleepTestSeconds, 0, NightSleepMode::Test};
}
NightSleepPlan resumeNightSleep(time_t now, const NightSleepPlan& previous);
bool inAlarmWakeWindow(time_t now, const NightSleepPlan& previous);
inline bool nightSleepCanPauseNetwork(NightSleepMode mode, bool firmwareBusy, bool portalActive, bool internetBusy) {
  return mode != NightSleepMode::None && !firmwareBusy &&
         (mode == NightSleepMode::Test || (!portalActive && !internetBusy));
}
void requestNightSleepTest();
void requestNightSleepNow();

#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
bool restoreNightSleep(bool& testWake);
bool resumingSleepAfterAlarm(time_t now);
void enterNightSleep(const NightSleepPlan& plan);
#endif
