#pragma once
#include <cstdint>

enum class HomeView : uint8_t { Hidden, Forecast, Music, Ambient, AmbientMusic, AmbientPlaying };

constexpr bool ambientNest(HomeView view) {
  return view == HomeView::AmbientMusic || view == HomeView::AmbientPlaying;
}
constexpr uint32_t AmbientNestIdleMs = 120000;
constexpr uint32_t AmbientWeatherMs = 1800000;
constexpr bool nestIdle(HomeView view, bool playing) {
  return ambientNest(view) && !playing;
}

constexpr bool pollMusic(HomeView view) {
  return view == HomeView::Forecast || view == HomeView::Music || ambientNest(view);
}
constexpr bool pollClimate(HomeView view, bool air) {
  return view == HomeView::Forecast || (!air && (view == HomeView::Ambient || view == HomeView::AmbientMusic));
}

// Keep independent ages and failure delays across tab changes and Wi-Fi reconnects.
struct HomeReadSchedule {
  uint32_t completedAt = 0, interval = 0;
  unsigned failures = 0;

  bool due(uint32_t now, HomeView view = HomeView::Forecast) const {
    // Extend successful forecast samples only while on the ambient clock.
    // Returning to Home must immediately recover its normal 15-minute cadence.
    const bool ambient = view == HomeView::Ambient || view == HomeView::AmbientMusic;
    return now - completedAt >= (ambient && interval && !failures ? AmbientWeatherMs : interval);
  }

  // Retry a failed request on return to Home or Wi-Fi recovery. Never
  // discard a successful sample or poll more than once per ten seconds.
  void resume() {
    if (failures && interval > 10000) interval = 10000;
  }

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
