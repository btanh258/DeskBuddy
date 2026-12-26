#pragma once
#include <cstdint>

namespace aod {
enum Face : uint8_t { Clock, Print, Work, Countdown, Music };
constexpr int durations[] = {0, 1, 5, 15, -1};  // Minutes, -1 lasts until wake or deep sleep.
constexpr uint8_t contentBit(Face face) { return face == Clock ? 0 : 1U << (face - 1); }
struct Settings {
  int duration = 0, brightness = 10, content = 15;
  void validate() {
    if (duration < 0 || duration >= 5) duration = 0;
    if (brightness < 5 || brightness > 100) brightness = 10;
    if (content < 0 || content > 15) content = 15;
  }
  bool shows(Face face) const { return face == Clock || (content & contentBit(face)); }
  Face choose(bool timer, bool printing, bool working, bool playing) const {
    if (timer && shows(Countdown)) return Countdown;
    if (printing && shows(Print)) return Print;
    if (working && shows(Work)) return Work;
    return playing && shows(Music) ? Music : Clock;
  }
  bool expired(uint32_t elapsed, bool preview) const {
    if (preview) return elapsed >= 15000;
    const int minutes = durations[duration];
    return minutes >= 0 && elapsed >= uint32_t(minutes) * 60000;
  }
};
inline Settings settings;
}
