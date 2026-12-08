#pragma once

#include <stdint.h>
#include <stddef.h>
#include "sound_assets.h"

namespace desk_audio {

constexpr unsigned SampleRate = 24000;

// Approximately 5 dB per step, capped as in v2.3.2.
constexpr int volumeGain[] = {0, 14, 25, 45, 80};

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
  uint32_t phaseStep;
  uint32_t samples;
  constexpr Note(unsigned hz, unsigned ms)
      : phaseStep((uint64_t(hz) << 32) / SampleRate), samples(ms * (SampleRate / 1000)) {}
};

enum class Clip { Notes, Tap, Popup };

struct Pattern {
  const Note* notes;
  uint8_t count;
  uint8_t priority;
  bool printer = false;
  uint16_t repeatGapMs = 0;
  Clip clip = Clip::Notes;
};

constexpr Note routine[] = {{784, 100}, {0, 55}, {659, 180}};
constexpr Note medicine[] = {
    {659, 120}, {0, 65}, {880, 160}, {0, 280}, {659, 120}, {0, 65}, {880, 160}};
constexpr Note printDone[] = {{523, 95}, {0, 35}, {659, 105}, {0, 35}, {784, 200}};
constexpr Note alarm[] = {
    {659, 120}, {0, 65}, {784, 120}, {0, 65}, {988, 160}, {0, 70}, {784, 145}};
constexpr Note printError[] = {{880, 155}, {0, 95}, {622, 210}, {0, 180}, {622, 145}};

constexpr Pattern tapCue{nullptr, 0, 1, false, 0, Clip::Tap};
constexpr Pattern menuOpenCue{nullptr, 0, 1, false, 0, Clip::Popup};
constexpr Pattern popupCue{nullptr, 0, 2, false, 0, Clip::Popup};
constexpr Pattern printerPopupCue{nullptr, 0, 2, true, 0, Clip::Popup};
constexpr Pattern routineCue{routine, sizeof(routine) / sizeof(Note), 2, false, 5000};
constexpr Pattern medicineCue{medicine, sizeof(medicine) / sizeof(Note), 4, false, 5000};
constexpr Pattern printDoneCue{printDone, sizeof(printDone) / sizeof(Note), 2, true};
constexpr Pattern alarmCue{alarm, sizeof(alarm) / sizeof(Note), 3, false, 2500};
constexpr Pattern printErrorCue{printError, sizeof(printError) / sizeof(Note), 3, true, 4000};

class ImaDecoder {
 public:
  int next(unsigned code) {
    static constexpr int16_t steps[] = {
      7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,
      60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,
      337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,
      1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,
      5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,
      16818,18500,20350,22385,24623,27086,29794,32767};
    static constexpr int8_t adjust[] = {-1,-1,-1,-1,2,4,6,8};
    const int step = steps[index_];
    int delta = step >> 3;
    if (code & 4) delta += step;
    if (code & 2) delta += step >> 1;
    if (code & 1) delta += step >> 2;
    value_ += (code & 8) ? -delta : delta;
    value_ = value_ < -32768 ? -32768 : value_ > 32767 ? 32767 : value_;
    index_ += adjust[code & 7];
    index_ = index_ < 0 ? 0 : index_ > 88 ? 88 : index_;
    return value_;
  }
 private:
  int value_ = 0, index_ = 0;
};

// Advance through one cue. Integer arithmetic also runs in the PWM refill callback.
class ClipReader {
 public:
  explicit ClipReader(const Pattern& pattern) : clip_(pattern.clip), notes_(pattern.notes) {
    if (notes_) {
      for (unsigned i = 0; i < pattern.count; ++i) length_ += notes_[i].samples;
    } else {
      length_ = clip_ == Clip::Tap ? sizeof(tapAudio) : sizeof(popupAudio) * 4;
    }
  }

  size_t samples() const { return length_; }

  uint8_t next(int gain) {
    if (clip_ == Clip::Tap) {
      const int scaled = (int(tapAudio[position_++]) - 128) * gain;
      return 128 + (scaled + (scaled < 0 ? -63 : 63)) / 127;
    }

    if (clip_ == Clip::Popup) return nextPopup(gain);

    const unsigned remaining = notes_->samples - 1 - position_;
    // Same 35% decay, 5 ms attack and 19 ms release as the v2.2.54 voice.
    int envelope = 4096 - 1434 * position_ / notes_->samples;
    constexpr unsigned attack = SampleRate * 5 / 1000;
    constexpr unsigned release = SampleRate * 19 / 1000;
    if (position_ < attack) envelope = envelope * position_ / attack;
    if (remaining < release) envelope = envelope * remaining / release;
    const int amplitude = waveform[phase_ >> 24] * gain * envelope / (127 * 4096);
    phase_ += notes_->phaseStep;
    if (++position_ == notes_->samples) {
      ++notes_;
      position_ = 0;
      phase_ = 0;
    }
    return 128 + amplitude;
  }

 private:
  uint8_t nextPopup(int gain) {
    // Two 12 kHz IMA samples per byte. Interpolate each to two DAC samples.
    if ((position_ & 1) == 0) {
      const unsigned byte = popupAudio[position_ / 4];
      previous_ = current_;
      current_ = decoder_.next((position_ & 2) ? byte & 15 : byte >> 4);
    }
    const int value = (position_++ & 1) ? current_ : (previous_ + current_) / 2;
    const int scaled = value * gain;
    return 128 + (scaled + (scaled < 0 ? -16384 : 16384)) / 32768;
  }

  ImaDecoder decoder_;
  int previous_ = 0, current_ = 0;
  Clip clip_;
  const Note* notes_;
  size_t length_ = 0;
  unsigned position_ = 0;
  uint32_t phase_ = 0;
};

}  // namespace desk_audio
