#pragma once
#include <cstdint>

enum class HomeView : uint8_t { Hidden, Forecast, Music };

// Keep independent ages and failure delays across tab changes and Wi-Fi reconnects.
struct HomeReadSchedule {
  uint32_t completedAt = 0, interval = 0;
  unsigned failures = 0;

  bool due(uint32_t now) const { return now - completedAt >= interval; }

  void complete(uint32_t now, bool success, uint32_t normalInterval) {
    constexpr uint32_t retry[] = {30000, 60000, 120000, 300000};
    completedAt = now;
    if (success) {
      interval = normalInterval;
      failures = 0;
    } else {
      interval = retry[failures];
      if (failures < 3) ++failures;
    }
  }
};
