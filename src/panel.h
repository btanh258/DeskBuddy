#pragma once

#include <stdint.h>

constexpr uint32_t TouchReadScreenOnMs = 15;
constexpr uint32_t TouchReadScreenOffMs = 20;

void panelBegin();
constexpr uint32_t touchReadPeriod(int percent, bool ambient) {
  return percent > 0 && !ambient ? TouchReadScreenOnMs : TouchReadScreenOffMs;
}
void panelBacklight(int percent, bool ambient = false);  // 0 turns the backlight off
bool panelFlipped();
void panelSetFlipped(bool enabled);
