#pragma once
#include <atomic>

namespace gofa {
// Only the UI can request/cancel. Only the network task can take the radio.
// Closing while it is busy never authorizes a subsequent request prematurely.
class Session {
  enum class Mode { Idle, Pending, Switching, Active, Leaving, Refused };
  std::atomic<Mode> mode{Mode::Idle};

 public:
  bool idle() const { return mode.load() == Mode::Idle; }
  bool pending() const { return mode.load() == Mode::Pending; }
  bool switching() const { return mode.load() == Mode::Switching; }
  bool allowRestart() {
    auto expected = Mode::Pending;
    return mode.compare_exchange_strong(expected, Mode::Switching);
  }
  bool active() const { return mode.load() == Mode::Active; }
  bool refused() const { return mode.load() == Mode::Refused; }
  bool request() {
    auto expected = Mode::Idle;
    return mode.compare_exchange_strong(expected, Mode::Pending);
  }
  bool claim() {
    auto expected = Mode::Pending;
    return mode.compare_exchange_strong(expected, Mode::Active);
  }
  void refuse() {
    auto expected = Mode::Pending;
    if (!mode.compare_exchange_strong(expected, Mode::Refused) && expected == Mode::Switching)
      mode.compare_exchange_strong(expected, Mode::Refused);
  }
  void leave() {
    auto before = mode.load();
    while (before != Mode::Leaving && before != Mode::Idle) {
      if (mode.compare_exchange_strong(before, before == Mode::Active ? Mode::Leaving : Mode::Idle)) return;
    }
  }
  void restored(bool error) {
    auto expected = Mode::Active;
    if (error && mode.compare_exchange_strong(expected, Mode::Refused)) return;
    mode.store(Mode::Idle);
  }
};
inline Session session;
bool requestHud();
} // namespace gofa
