#pragma once

#include <stdint.h>

enum class MusicAction : uint8_t { Status, Play, Pause, Previous, Next, Quieter, Louder };

constexpr uint32_t MusicFreshMs = 18000;
struct MusicState {
  uint32_t session = 0, sampledAt = 0;
  bool playing = false, canPause = false, previous = false, next = false;
  bool reconnecting = false;
  int volume = -1;
  char title[112] = "", artist[80] = "";

  bool fresh(uint32_t now) const { return session && !reconnecting && now - sampledAt < MusicFreshMs; }
};

struct MusicRequest {
  MusicAction action = MusicAction::Status;
  uint32_t session = 0, queuedAt = 0;
  bool refreshDiscovery = false;
};

class NestMusicStream;
bool refreshNestMusic(NestMusicStream& stream);
enum class MusicEvent { None, Updated, Reconnect };

// A successful status read can transfer its connected Cast channel to the caller.
bool readNestMusic(const MusicRequest& request, MusicState& state, NestMusicStream** stream = nullptr);
MusicEvent receiveNestMusic(NestMusicStream& stream, MusicState& state);
void closeNestMusic(NestMusicStream*& stream);
