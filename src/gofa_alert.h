#pragma once
#include "gofa.h"

namespace gofa {
enum class Action { Stop, Hold, Play };

class Overspeed {
  bool played = false;
  uint32_t lastPlay = 0;

 public:
  static constexpr uint32_t intervalMs = 400;
  Action update(const Data& d, uint32_t now) {
    if (d.muted || !d.speeding(now)) {
      *this = {};
      return Action::Stop;
    }
    // Repeated BLE writes must not restart the current double beep.
    if (played && uint32_t(now - lastPlay) < intervalMs) return Action::Hold;
    played = true;
    lastPlay = now;
    return Action::Play;
  }
};

void updateAudio(const Data& data, uint32_t now);
}  // namespace gofa
