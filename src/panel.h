#pragma once

#include <stdint.h>

constexpr uint32_t TouchReadScreenOnMs = 15;
constexpr uint32_t TouchReadScreenOffMs = 20;

void panelBegin();
void panelBacklight(int percent);  // 0 turns the backlight off
bool panelFlipped();
void panelSetFlipped(bool enabled);
