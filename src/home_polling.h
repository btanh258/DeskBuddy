#pragma once
#include <cstdint>

enum class HomeView : uint8_t { Hidden, Forecast, Music, Ambient, AmbientMusic, AmbientPlaying };

constexpr bool ambientNest(HomeView view) {
  return view == HomeView::AmbientMusic || view == HomeView::AmbientPlaying;
}
// Only confirmed idle/paused reads advance the interval. A failed Cast
// request is not evidence that the receiver is idle.
class AmbientNestSchedule {
 public:
  void reset() { step = 0; interval = 0; }
  bool waiting(uint32_t now) const { return now - sampled < interval; }
  uint32_t deadline() const { return sampled + interval; }

  uint32_t defer(uint32_t now, bool confirmedIdle) {
    constexpr uint8_t minutes[] = {2, 5, 30, 60};
    sampled = now;
    interval = 60000U * minutes[confirmedIdle ? step : 0];
    if (confirmedIdle && step < 3) ++step;
    return deadline();
  }

 private:
  uint32_t sampled = 0, interval = 0;
  uint8_t step = 0;
};

constexpr bool ambientClock(HomeView view) {
  return view == HomeView::Ambient || view == HomeView::AmbientMusic;
}
constexpr uint32_t AmbientWeatherMinMs = 30U * 60000;
constexpr uint32_t AmbientWeatherMaxMs = 60U * 60000;
// Allow the hourly request and short network retries to finish before hiding a sample.
constexpr uint32_t AmbientWeatherFreshMs = AmbientWeatherMaxMs + 5U * 60000;
constexpr bool nestIdle(HomeView view, bool playing) {
  return ambientNest(view) && !playing;
}

constexpr bool pollMusic(HomeView view) {
  return view == HomeView::Forecast || view == HomeView::Music || ambientNest(view);
}
constexpr bool pollClimate(HomeView view, bool air) {
  return view == HomeView::Forecast || (!air && ambientClock(view));
}

// Keep independent ages and failure delays across tab changes and Wi-Fi reconnects.
struct HomeReadSchedule {
  uint32_t completedAt = 0, interval = 0;
  unsigned failures = 0;
  uint32_t ambientInterval = AmbientWeatherMinMs;

  void wake() { ambientInterval = AmbientWeatherMinMs; }

  bool due(uint32_t now, HomeView view = HomeView::Forecast) const {
    // Extend successful forecast samples only while on the ambient clock.
    // Returning to Home must immediately recover its normal 15-minute cadence.
    const bool extend = ambientClock(view) && interval && !failures;
    return now - completedAt >= (extend ? ambientInterval : interval);
  }

  // Retry a failed request on return to Home or Wi-Fi recovery. Never
  // discard a successful sample or poll more than once per ten seconds.
  void resume() {
    if (failures && interval > 10000) interval = 10000;
  }

  void complete(uint32_t now, bool success, uint32_t normalInterval,
                HomeView requestedFrom = HomeView::Forecast) {
    constexpr uint32_t retry[] = {30000, 60000, 120000, 300000};
    completedAt = now;
    if (success) {
      // A cold start, recovery or foreground read establishes the 30-minute baseline.
      // Only successful scheduled AOD renewals advance to 45 and 60 minutes.
      if (!ambientClock(requestedFrom) || !interval || failures) wake();
      else if (ambientInterval < AmbientWeatherMaxMs) ambientInterval += 15U * 60000;
      interval = normalInterval;
      failures = 0;
    } else {
      interval = retry[failures];
      if (failures < 3) ++failures;
    }
  }
};
