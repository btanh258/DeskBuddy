#pragma once
#include "sound_wave.h"

namespace gofa {
using desk_audio::Note;
using desk_audio::Pattern;
constexpr Note doubleBeep[] = {{1047, 90}, {0, 85}, {1047, 90}};
constexpr Pattern overspeedCue{doubleBeep, 3, 1};
constexpr unsigned alertVolume(unsigned step) { return step ? 4 : 0; }
}  // namespace gofa
