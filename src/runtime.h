#pragma once

#include <stdint.h>

enum class NetworkAction {
  BulbPower,
  BulbOffTimer,
  BulbBrightness,
  BulbTemperature,
  BulbWhite,
  BulbColour,
  SwitchPower,
  PlugPower,  // a = requested power state
  PrinterIdlePowerReply,
  PrinterPowerOn,
  PurifierPower,
  PrinterPause,
  PrinterResume,
  PrinterCancel,
  GithubCheckUpdate,
  GithubInstallUpdate,
  EnableWebUpdate,
  CloseWebUpdate,
  WifiSetup,
  WifiCancelSetup,
  NestMusic
};

inline constexpr int BulbOffDelays[] = {5, 10, 30, 60};

inline bool validBulbOffDelay(int seconds) {
  if (seconds == 0) return true;
  for (const int delay : BulbOffDelays) if (seconds == delay) return true;
  return false;
}

// The bulb can start its timer anywhere between sending the write and its reply.
inline bool bulbTimerConfirmed(int target, bool on, int remaining,
                               uint32_t sinceSendMs, uint32_t sinceReplyAtReadStartMs) {
  if (target == 0) return remaining == 0;
  if (!on) return remaining == 0 && sinceSendMs >= static_cast<uint32_t>(target) * 1000;
  if (remaining <= 0 || remaining > target) return false;
  const int counted = target - remaining;
  return counted <= static_cast<int>(sinceSendMs / 1000) + 1 &&
         counted + 1 >= static_cast<int>(sinceReplyAtReadStartMs / 1000);
}

inline int tuyaCommandDevice(NetworkAction action, int index) {
  switch (action) {
    case NetworkAction::BulbPower: case NetworkAction::BulbBrightness:
    case NetworkAction::BulbTemperature: case NetworkAction::BulbWhite:
    case NetworkAction::BulbColour: case NetworkAction::BulbOffTimer: return 0;
    case NetworkAction::SwitchPower: return index >= 0 && index < 2 ? index + 1 : -1;
    case NetworkAction::PlugPower: return 3;
    default: return -1;
  }
}

// Call from the UI loop. False means that the command queue is full or unavailable.
bool networkRequest(NetworkAction action, int a = 0, int b = 0, int c = 0);

bool networkRequestForPrint(NetworkAction action, uint32_t session);
bool networkPowerOnPrinter(uint32_t visit);
bool networkReplyToIdlePower(bool turnOff, uint32_t prompt);
