#pragma once

#include <cstdint>

constexpr uint32_t TuyaIntervalMs = 3000;
constexpr uint32_t BackgroundPlugIntervalMs = 60 * 60 * 1000;
constexpr uint32_t PrintPowerIntervalMs = 10000;
constexpr int PrinterPlugIndex = 3;

// Reduce meter traffic when a known print no longer supplies status.
inline uint32_t printMeterInterval(uint32_t sinceConfirmed) {
  if (sinceConfirmed < 120000) return PrintPowerIntervalMs;
  if (sinceConfirmed < 600000) return 60000;
  if (sinceConfirmed < BackgroundPlugIntervalMs) return 300000;
  return BackgroundPlugIntervalMs;
}

class DevicePolling {
 public:
  void refreshForeground() {
    next = 0;
    refreshLeft = 4;
  }

  void recordResult(unsigned device, uint32_t now, bool ok) {
    attemptedAt[device] = now;
    if (ok) retryDelay[device] = 0;
    else if (!retryDelay[device]) retryDelay[device] = 30000;
    else if (retryDelay[device] < 120000) retryDelay[device] *= 2;
  }

  int dueDevice(uint32_t now, bool visible, uint32_t plugInterval = BackgroundPlugIntervalMs) const {
    if (visible) {
      if (refreshLeft) return next;
      if (now - lastForeground < TuyaIntervalMs) return -1;
      for (int offset = 0; offset < 4; ++offset) {
        const int device = (next + offset) % 4;
        if (now - attemptedAt[device] >= retryDelay[device]) return device;
      }
      return -1;
    }
    return !plugAttempted || now - lastPlugAttempt >= plugInterval ? PrinterPlugIndex : -1;
  }

  void finishForeground(uint32_t now, int device) {
    next = (device + 1) % 4;
    if (refreshLeft) --refreshLeft;
    lastForeground = now;
  }

  bool mayPollPrinter(bool configured, uint32_t visit = 0, uint32_t checkedVisit = 0) const {
    const bool checkedOnEntry = !(visit & 1U) || visit == checkedVisit;
    return !configured || (relayKnown && !knownOff && checkedOnEntry);
  }
  uint32_t baselineDelay() const {
    constexpr uint32_t delays[] = {10000, 30000, 120000};
    return baselineFailures && baselineFailures <= 3 ? delays[baselineFailures - 1] : BackgroundPlugIntervalMs;
  }
  bool needsPlugBaseline() const { return !relayKnown; }

  // Keep the last confirmed relay state across an unanswered read.
  bool observedPlug(uint32_t now, bool ok, bool on) {
    plugAttempted = true;
    lastPlugAttempt = now;
    if (!ok) {
      if (!relayKnown && baselineFailures < 4) ++baselineFailures;
      return false;
    }
    baselineFailures = 0;
    const bool turnedOn = knownOff && on;
    relayKnown = true;
    knownOff = !on;
    return turnedOn;
  }

 private:
  uint32_t attemptedAt[4]{}, retryDelay[4]{};
  unsigned baselineFailures = 0;
  unsigned refreshLeft = 0;
  int next = 0;
  uint32_t lastForeground = 0, lastPlugAttempt = 0;
  bool plugAttempted = false, relayKnown = false, knownOff = false;
};
