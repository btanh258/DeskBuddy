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

inline bool plugCommandExpired(uint32_t now, uint32_t queuedAt) {
  return now - queuedAt >= PlugCommandLifetimeMs;
}

inline bool printerCooledForPowerOff(const PrinterData& printer) {
  constexpr float cooled = 40.0f;
  return printer.nozzleTarget == 0 && printer.bedTarget == 0 &&
         printer.nozzle >= 0 && printer.nozzle <= cooled &&
         printer.bed >= 0 && printer.bed <= cooled;
}

inline bool canTurnPlugOff(const PrinterData& printer, bool fresh) {
  return plugOffState(printer, fresh) == PlugOffState::Idle && printerCooledForPowerOff(printer);
}

enum class IdlePowerObservation { Unavailable, NotIdle, Idle };

inline IdlePowerObservation observeIdlePower(const PrinterData& printer, const PlugState& plug,
                                             uint32_t now) {
  const auto state = plugOffState(printer, printerSampleFresh(printer, now));
  const bool plugFresh = plugSampleFresh(plug, now, PlugIdleFreshMs);
  if (state == PlugOffState::Blocked || (plugFresh && !plug.on) ||
      printer.issue == PrinterIssue::NotConfigured)
    return IdlePowerObservation::NotIdle;
  if (state == PlugOffState::Offline || !plugFresh) return IdlePowerObservation::Unavailable;
  return IdlePowerObservation::Idle;
}

class PrinterIdlePowerPrompt {
 public:
  static constexpr uint32_t IntervalMs = 30 * 60 * 1000;
  static constexpr uint32_t MaxObservationGapMs = 2 * 60 * 1000;

  uint32_t cycle() const { return idleCycle; }

  // Called only after a successful idle reading with the display off.
  uint32_t darkIdlePollInterval(const PrinterData& printer, const PlugState& plug, uint32_t now) const {
    constexpr uint32_t slow = 30000, normal = 10000;
    const bool reminderNear = counting && now - idleSince >= IntervalMs - slow;
    if (reminderNear || !plugSampleFresh(plug, now, PlugIdleFreshMs) || !plug.on ||
        !printerCooledForPowerOff(printer)) return normal;
    return slow;
  }

  uint32_t update(uint32_t now, IdlePowerObservation observation, bool cooled) {
    if (observation == IdlePowerObservation::NotIdle ||
        (counting && now - lastConfirmedAt >= MaxObservationGapMs)) {
      counting = false;
    }
    // Withdraw the prompt while readings are unavailable, without restarting
    // the idle interval for a brief polling failure.
    if (observation != IdlePowerObservation::Idle) {
      offered = 0;
      return offered;
    }
    lastConfirmedAt = now;
    if (!counting) {
      counting = true;
      ++idleCycle;
      idleSince = now;
      offered = 0;
    }
    if (!cooled) {
      offered = 0;
    } else if (!offered && now - idleSince >= IntervalMs) {
      if (++lastOffer == 0) ++lastOffer;
      offered = lastOffer;
    }
    return offered;
  }

  void retry(uint32_t prompt) {
    if (prompt && prompt == offered) offered = 0;
  }

  bool defer(uint32_t prompt, uint32_t now) {
    if (!prompt || prompt != offered) return false;
    offered = 0;
    ++idleCycle;
    idleSince = now;
    return true;
  }

 private:
  bool counting = false;
  uint32_t idleSince = 0, lastConfirmedAt = 0;
  uint32_t lastOffer = 0, offered = 0, idleCycle = 0;
};

inline bool printerConfirmedIdle(const char* klippy, const char* job, const char* idle,
                                 bool sdActivityKnown, bool sdActive) {
  return std::strcmp(klippy, "ready") == 0 && sdActivityKnown && !sdActive &&
         (std::strcmp(idle, "Idle") == 0 || std::strcmp(idle, "Ready") == 0) &&
         (std::strcmp(job, "standby") == 0 || std::strcmp(job, "complete") == 0 ||
          std::strcmp(job, "cancelled") == 0 || std::strcmp(job, "canceled") == 0);
}
