#pragma once

#include <stdint.h>

void statusLedBegin();
void statusLedUpdate(bool popupOpen, bool sleepBlocked, uint32_t now);
void statusLedSetSleeping(bool sleeping);
