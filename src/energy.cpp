#include "data.h"

#include <Preferences.h>
#include <cmath>

namespace {

constexpr uint32_t maxGapMs = 45000;
constexpr uint32_t checkpointMs = 60000;

struct DailyEstimate {
  int32_t day = -1;
  double wattSeconds = 0.0;
  bool observed = false;
};

struct PowerSample {
  uint32_t millis = 0;
  time_t epoch = 0;
  float watts = 0;
};

Preferences preferences;
DailyEstimate estimate;
PowerSample previous;
uint32_t lastCheckpoint = 0;
bool storageReady = false;
bool dirty = false;

int32_t localDay(time_t now, struct tm& calendar) {
  if (now < 1577836800 || !localtime_r(&now, &calendar)) return -1;
  return (calendar.tm_year + 1900) * 1000 + calendar.tm_yday;
}

void selectDay(int32_t today) {
  if (today <= estimate.day) return;
  estimate = DailyEstimate{today, 0.0, false};
  dirty = true;
}

void checkpoint(uint32_t nowMs) {
  if (!storageReady || !dirty || nowMs - lastCheckpoint < checkpointMs) return;
  lastCheckpoint = nowMs;
  if (preferences.putBytes("day", &estimate, sizeof(estimate)) == sizeof(estimate)) {
    dirty = false;
  }
}

float currentKwh(int32_t today) {
  return today == estimate.day && estimate.observed ?
      static_cast<float>(estimate.wattSeconds / 3600000.0) : -1.0f;
}

}  // namespace

void dailyEnergyBegin() {
  storageReady = preferences.begin("desk-load", false);
  DailyEstimate saved;
  if (storageReady && preferences.getBytesLength("day") == sizeof(saved) &&
      preferences.getBytes("day", &saved, sizeof(saved)) == sizeof(saved) &&
      saved.day >= 2020000 && std::isfinite(saved.wattSeconds) &&
      saved.wattSeconds >= 0.0 && saved.wattSeconds <= 20'000.0 * 90000) {
    estimate = saved;
  }
}

void dailyEnergySample(PlugState& sample) {
  const uint32_t nowMs = millis();
  const time_t epoch = time(nullptr);
  struct tm calendar{};
  const int32_t today = localDay(epoch, calendar);
  if (today > 0) selectDay(today);
  const bool measured = sample.ok && sample.watts >= 0 &&
                        sample.watts <= 20000 && today == estimate.day && today > 0;
  if (!measured) {
    previous = {};
  } else {
    const uint32_t elapsedMs = nowMs - previous.millis;
    const time_t wallSeconds = epoch - previous.epoch;
    if (previous.epoch > 0 && elapsedMs > 0 && elapsedMs <= maxGapMs &&
        std::abs(static_cast<double>(wallSeconds) - elapsedMs / 1000.0) <= 2.0) {
      // At midnight keep only the part of this interval belonging to the new day.
      const int secondsSinceMidnight = calendar.tm_hour * 3600 +
                                       calendar.tm_min * 60 + calendar.tm_sec;
      const double seconds = elapsedMs / 1000.0;
      const double todaySeconds = seconds < secondsSinceMidnight ? seconds : secondsSinceMidnight;
      const double fraction = todaySeconds / seconds;
      const double startWatts = sample.watts + (previous.watts - sample.watts) * fraction;
      const double energy = (startWatts + sample.watts) * 0.5 * todaySeconds;
      if (!estimate.observed || energy > 0.0) dirty = true;
      estimate.wattSeconds += energy;
      estimate.observed = true;
    }
    previous = {nowMs, epoch, sample.watts};
  }
  sample.todayKwh = currentKwh(today);
  checkpoint(nowMs);
}

bool dailyEnergyRefresh(PlugState& sample) {
  struct tm calendar{};
  const int32_t today = localDay(time(nullptr), calendar);
  if (today > 0) selectDay(today);
  const float current = currentKwh(today);
  if (sample.todayKwh == current) return false;
  sample.todayKwh = current;
  return true;
}
