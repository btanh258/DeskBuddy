#pragma once
#include <stdint.h>

namespace gofa {
enum class Link { Setup, Waiting, Connected, Lost, Error };
struct Sign { uint32_t id = 0, meters = 0; };
struct Data {
  Link link = Link::Setup;
  char mac[18]{};
  int speed = -1;
  uint32_t speedAt = 0;
  bool over = false;
  bool muted = false;
  uint32_t alertAt = 0;
  uint32_t limitId = 0;
  Sign signs[2]{};
  uint32_t state = 0, maneuver = 0, meters = 0;
  char road[49]{}, next[49]{};
  int seconds = -1;
  uint32_t syncAt = 0;

  void reset(Link status) {
    Data fresh;
    for (unsigned i = 0; i < sizeof(mac); ++i) fresh.mac[i] = mac[i];
    fresh.link = status;
    *this = fresh;
  }
  int limit() const {
    return limitId == 11 ? 120 : limitId >= 3 && limitId <= 10 ? int(limitId * 10) : -1;
  }
  bool stale(uint32_t now) const {
    return link == Link::Connected && uint32_t(now - speedAt) >= 5000;
  }
  bool speeding(uint32_t now) const {
    if (link != Link::Connected || speed <= 0 || stale(now)) return false;
    // Speed packets can arrive before the app's separate warning packet.
    if (limit() > 0) return speed > limit();
    return over && uint32_t(now - alertAt) < 5000;
  }
};
bool prepare();
bool start();
void stop();
Data snapshot();
struct PacketStatus {
  unsigned flags = 0, packets = 0, speeds = 0, idleSeconds = 0, speedIdleSeconds = 0;
};
PacketStatus packetStatus();
void requestReconnect();
void pollReconnect();
} // namespace gofa
