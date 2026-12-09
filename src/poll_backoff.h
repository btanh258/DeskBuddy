#pragma once

#include <algorithm>
#include <cstdint>

// Return the current retry interval and grow the next one, up to a minute.
class PollBackoff {
 public:
  uint32_t next(uint32_t initialMs) {
    const auto interval = std::max(initialMs, nextMs);
    nextMs = std::min<uint32_t>(interval * 2, 60000);
    return interval;
  }
  void reset() { nextMs = 0; }

 private:
  uint32_t nextMs = 0;
};
