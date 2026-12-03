#pragma once

#include <ctime>

struct NightSleepSettings {
  bool enabled = true;
  int startMinute = 23 * 60;
  int endMinute = 7 * 60;
};

inline NightSleepSettings nightSleepSettings;
inline constexpr time_t nightAlarmLeadSeconds = 60;

struct NightSleepPlan {
  time_t wakeAt = 0;
  time_t endAt = 0;
};

NightSleepPlan planNightSleep(time_t now);
NightSleepPlan resumeNightSleep(time_t now, const NightSleepPlan& previous);
bool inAlarmWakeWindow(time_t now, const NightSleepPlan& previous);

#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
bool restoreNightSleep();
bool resumingSleepAfterAlarm(time_t now);
bool nightAlarmImminent(time_t now);
void enterNightSleep(const NightSleepPlan& plan);
#endif
