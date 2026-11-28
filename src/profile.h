#pragma once

#ifdef DESKBUDDY_PROFILE
#include <stdint.h>

uint64_t profileClock();
void profileUiTick(uint32_t elapsedUs);
void profileInput();
void profileFlush();
void profileFrame(uint32_t elapsedMs, uint32_t pixels);
void profileCommand(uint32_t waitedMs, uint32_t elapsedUs);
void profileNetworkPoll(const char* operation, uint32_t elapsedUs);
void profileUiReport();
void profileNetworkReport();
void profileInternetReport();
#endif
