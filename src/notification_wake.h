#pragma once

#include <cstdint>

class NotificationWake {
 public:
  void start(uint32_t now) {
    startedAt = now;
    holding = true;
  }

  bool canDim(uint32_t now, uint32_t lastTouch, uint32_t awakeMs) {
    if (!awakeMs) return false;
    if (holding) {
      constexpr uint32_t holdMs = 30000;
      if (now - startedAt < holdMs + awakeMs) return false;
      holding = false;
    }
    return now - lastTouch >= awakeMs;
  }

 private:
  uint32_t startedAt = 0;
  bool holding = false;
};
