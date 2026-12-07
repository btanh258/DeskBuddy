#pragma once

#include <stdint.h>

enum class MusicAction : uint8_t { Status, Play, Pause, Previous, Next, Quieter, Louder };

struct MusicState {
  uint32_t session = 0, sampledAt = 0;
  bool playing = false, canPause = false, previous = false, next = false;
  int volume = -1;
  char title[112] = "", artist[80] = "";

  bool fresh(uint32_t now) const { return session && now - sampledAt < 18000; }
};

struct MusicRequest {
  MusicAction action = MusicAction::Status;
  uint32_t session = 0, queuedAt = 0;
};

// Called only on the shared network worker. Returns false for failed control requests.
bool readNestMusic(const MusicRequest& request, MusicState& state);
