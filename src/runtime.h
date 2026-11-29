#pragma once

#include <stdint.h>

enum class NetworkAction {
  BulbPower,
  BulbBrightness,
  BulbTemperature,
  BulbWhite,
  BulbColour,
  SwitchPower,
  PlugPower,  // a = power on; b = user confirmed power off with the printer offline
  PurifierPower,
  PrinterPause,
  PrinterResume,
  PrinterCancel,
  GithubCheckUpdate,
  GithubInstallUpdate,
  EnableWebUpdate,
  WifiSetup
};

// Call from the UI loop. False means that the command queue is full or unavailable.
bool networkRequest(NetworkAction action, int a = 0, int b = 0, int c = 0);

bool networkRequestForPrint(NetworkAction action, uint32_t session);
