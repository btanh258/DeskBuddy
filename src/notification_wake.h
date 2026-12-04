#pragma once

#include <cstdint>

class NotificationWake {
 public:
  void start(uint32_t now, uint32_t durationMs) {
    const uint32_t elapsed = now - startedAt;
    if (elapsed < holdMs && durationMs <= holdMs - elapsed) return;
    startedAt = now;
    holdMs = durationMs;
  }

  bool canDim(uint32_t now, uint32_t lastTouch, uint32_t awakeMs) {
    if (!awakeMs) return false;
    if (holdMs) {
      if (now - startedAt < holdMs + awakeMs) return false;
      holdMs = 0;
    }
    return now - lastTouch >= awakeMs;
  }

 private:
  uint32_t startedAt = 0;
  uint32_t holdMs = 0;
};
