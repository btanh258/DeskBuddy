#pragma once

#include "data.h"
#include <cstdint>
#include <cstring>

constexpr uint32_t PlugCommandLifetimeMs = 5000;

enum class PlugOffState { Blocked, Idle, Offline };

inline PlugOffState plugOffState(const PrinterData& printer, bool fresh) {
  if (printer.issue == PrinterIssue::Unauthorized || (fresh && printer.jobActive))
    return PlugOffState::Blocked;
  if (!fresh || std::strcmp(printer.state, "disconnected") == 0) return PlugOffState::Offline;
  return printer.powerOffSafe ? PlugOffState::Idle : PlugOffState::Blocked;
}

inline bool canTurnPlugOff(PlugOffState state, bool confirmedOffline) {
  return state == PlugOffState::Idle || (state == PlugOffState::Offline && confirmedOffline);
}

inline bool plugCommandExpired(uint32_t now, uint32_t queuedAt) {
  return now - queuedAt >= PlugCommandLifetimeMs;
}

inline bool printerConfirmedIdle(const char* klippy, const char* job, const char* idle,
                                 bool sdActivityKnown, bool sdActive) {
  return std::strcmp(klippy, "ready") == 0 && sdActivityKnown && !sdActive &&
         (std::strcmp(idle, "Idle") == 0 || std::strcmp(idle, "Ready") == 0) &&
         (std::strcmp(job, "standby") == 0 || std::strcmp(job, "complete") == 0 ||
          std::strcmp(job, "cancelled") == 0 || std::strcmp(job, "canceled") == 0);
}
