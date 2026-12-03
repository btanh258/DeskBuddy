#pragma once

#include <stdint.h>

namespace desk_audio {

constexpr unsigned SampleRate = 32000;

// One period of the approved preview, including its three quiet odd harmonics.
constexpr int8_t waveform[256] = {
    0, 8, 16, 23, 31, 38, 45, 51, 57, 63, 68, 73, 77, 81, 85, 88,
    90, 92, 94, 95, 96, 97, 97, 98, 98, 98, 98, 98, 98, 98, 98, 99,
    99, 99, 99, 100, 100, 101, 102, 102, 103, 104, 104, 105, 105, 106, 106, 106,
    106, 106, 106, 106, 106, 106, 106, 105, 105, 104, 104, 104, 103, 103, 103, 103,
    103, 103, 103, 103, 103, 104, 104, 104, 105, 105, 106, 106, 106, 106, 106, 106,
    106, 106, 106, 106, 105, 105, 104, 104, 103, 102, 102, 101, 100, 100, 99, 99,
    99, 99, 98, 98, 98, 98, 98, 98, 98, 98, 97, 97, 96, 95, 94, 92,
    90, 88, 85, 81, 77, 73, 68, 63, 57, 51, 45, 38, 31, 23, 16, 8,
    0, -8, -16, -23, -31, -38, -45, -51, -57, -63, -68, -73, -77, -81, -85, -88,
    -90, -92, -94, -95, -96, -97, -97, -98, -98, -98, -98, -98, -98, -98, -98, -99,
    -99, -99, -99, -100, -100, -101, -102, -102, -103, -104, -104, -105, -105, -106, -106, -106,
    -106, -106, -106, -106, -106, -106, -106, -105, -105, -104, -104, -104, -103, -103, -103, -103,
    -103, -103, -103, -103, -103, -104, -104, -104, -105, -105, -106, -106, -106, -106, -106, -106,
    -106, -106, -106, -106, -105, -105, -104, -104, -103, -102, -102, -101, -100, -100, -99, -99,
    -99, -99, -98, -98, -98, -98, -98, -98, -98, -98, -97, -97, -96, -95, -94, -92,
    -90, -88, -85, -81, -77, -73, -68, -63, -57, -51, -45, -38, -31, -23, -16, -8,
};

struct Note {
  uint16_t hz;
  uint16_t ms;
};

struct Pattern {
  const Note* notes;
  uint8_t count;
  uint8_t gain;  // peak amplitude in unsigned 8-bit PCM, centered at 128
  uint8_t priority;
  bool printer = false;
  uint16_t repeatGapMs = 0;
};

constexpr Note tap[] = {{740, 32}};
constexpr Note routine[] = {{784, 100}, {0, 55}, {659, 180}};
constexpr Note medicine[] = {
    {659, 120}, {0, 65}, {880, 160}, {0, 280}, {659, 120}, {0, 65}, {880, 160}};
constexpr Note printDone[] = {{523, 95}, {0, 35}, {659, 105}, {0, 35}, {784, 200}};
constexpr Note alarm[] = {
    {659, 120}, {0, 65}, {784, 120}, {0, 65}, {988, 160}, {0, 70}, {784, 145}};
constexpr Note printError[] = {{880, 155}, {0, 95}, {622, 210}, {0, 180}, {622, 145}};

constexpr Pattern tapCue{tap, sizeof(tap) / sizeof(Note), 27, 1};
constexpr Pattern routineCue{routine, sizeof(routine) / sizeof(Note), 38, 2, false, 5000};
constexpr Pattern medicineCue{medicine, sizeof(medicine) / sizeof(Note), 45, 4, false, 5000};
constexpr Pattern printDoneCue{printDone, sizeof(printDone) / sizeof(Note), 44, 2, true};
constexpr Pattern alarmCue{alarm, sizeof(alarm) / sizeof(Note), 45, 3, false, 2500};
constexpr Pattern printErrorCue{printError, sizeof(printError) / sizeof(Note), 50, 3, true, 4000};

class Voice {
 public:
  Voice(Note note, uint8_t gain)
      : samples(note.ms * (SampleRate / 1000)), gain_(gain),
        step_((uint64_t(note.hz) << 32) / SampleRate) {}

  uint8_t next() {
    const uint32_t remaining = samples - 1 - position_;
    float envelope = 1.0f - 0.35f * position_ / samples;
    if (position_ < attack) envelope *= float(position_) / attack;
    if (remaining < release) envelope *= float(remaining) / release;
    const int amplitude = int(waveform[phase_ >> 24] * (gain_ / 127.0f) * envelope);
    phase_ += step_;
    ++position_;
    return uint8_t(128 + amplitude);
  }

  const uint32_t samples;
 private:
  static constexpr uint32_t attack = SampleRate * 5 / 1000;
  static constexpr uint32_t release = SampleRate * 19 / 1000;
  const uint8_t gain_;
  const uint32_t step_;
  uint32_t phase_ = 0, position_ = 0;
};

}  // namespace desk_audio
