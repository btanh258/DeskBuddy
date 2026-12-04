#pragma once

#include <cstdint>
#include <ctime>

struct NightSleepSettings {
  bool enabled = true;
  int startMinute = 23 * 60;
  int endMinute = 7 * 60;
};

inline NightSleepSettings nightSleepSettings;
inline constexpr time_t nightAlarmLeadSeconds = 60;
inline constexpr time_t nightSleepTestSeconds = 60;

struct NightSleepPlan {
  time_t wakeAt = 0;
  time_t endAt = 0;
};

class PrinterSleepGuard {
 public:
  static constexpr uint32_t BusySampleLifetimeMs = 2 * 60 * 1000;

  void observe(bool busy, uint32_t now) {
    lastSampleWasBusy = busy;
    sampledAt = now;
  }

  bool blocksSleep(uint32_t now) const {
    return lastSampleWasBusy && now - sampledAt < BusySampleLifetimeMs;
  }

 private:
  uint32_t sampledAt = 0;
  bool lastSampleWasBusy = false;
};

NightSleepPlan planNightSleep(time_t now);
// The one-off test has no scheduled window to resume after waking.
inline NightSleepPlan planNightSleepTest(time_t now) { return {now + nightSleepTestSeconds, 0}; }
NightSleepPlan resumeNightSleep(time_t now, const NightSleepPlan& previous);
bool inAlarmWakeWindow(time_t now, const NightSleepPlan& previous);
void requestNightSleepTest();

#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
bool restoreNightSleep(bool& testWake);
bool resumingSleepAfterAlarm(time_t now);
void enterNightSleep(const NightSleepPlan& plan);
#endif
