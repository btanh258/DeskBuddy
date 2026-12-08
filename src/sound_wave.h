#pragma once

#include <stddef.h>
#include <stdint.h>
#include "sound_assets.h"

namespace desk_audio {
constexpr unsigned SampleRate = 24000;

struct Note {
  uint16_t hz;
  uint16_t ms;
};

// The simulator and boards without a working DAC use these tone sequences.
constexpr Note tap[] = {{740, 32}};
constexpr Note routine[] = {{784, 100}, {0, 55}, {659, 180}};
constexpr Note medicine[] = {
    {659, 120}, {0, 65}, {880, 160}, {0, 280}, {659, 120}, {0, 65}, {880, 160}};
constexpr Note printDone[] = {{523, 95}, {0, 35}, {659, 105}, {0, 35}, {784, 200}};
constexpr Note alarm[] = {
    {659, 120}, {0, 65}, {784, 120}, {0, 65}, {988, 160}, {0, 70}, {784, 145}};
constexpr Note printError[] = {{880, 155}, {0, 95}, {622, 210}, {0, 180}, {622, 145}};

constexpr Note popup[] = {{880, 80}};

struct Pattern {
  const Note* notes;
  size_t count;
  int gain;
  unsigned priority;
  bool printer;
  const uint8_t* audio;
  size_t audioBytes;
};

template<size_t N, size_t B>
constexpr Pattern cue(const Note (&notes)[N], const uint8_t (&audio)[B],
                      int gain, unsigned priority, bool printer = false) {
  return {notes, N, gain, priority, printer, audio, B};
}

constexpr auto tapCue = cue(tap, tapAudio, 27, 1);
constexpr auto routineCue = cue(routine, routineAudio, 38, 2);
constexpr auto medicineCue = cue(medicine, medicineAudio, 45, 4);
constexpr auto printDoneCue = cue(printDone, printDoneAudio, 44, 2, true);
constexpr auto alarmCue = cue(alarm, alarmAudio, 45, 3);
constexpr auto printErrorCue = cue(printError, printErrorAudio, 50, 3, true);
constexpr auto popupCue = cue(popup, popupAudio, 38, 2);
constexpr auto printerPopupCue = cue(popup, popupAudio, 38, 2, true);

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

class ClipReader {
 public:
  explicit ClipReader(const Pattern& p) : pattern_(p), raw_(p.audio == tapAudio) {}
  size_t samples() const { return raw_ ? pattern_.audioBytes : pattern_.audioBytes * 4; }
  uint8_t next(int gain) {
    if (raw_) return 128 + (int(pattern_.audio[pos_++]) - 128) * gain / 127;
    // Two 12 kHz IMA samples per byte. Interpolate each to two DAC samples.
    if ((pos_ & 1) == 0) {
      const unsigned byte = pattern_.audio[pos_ / 4];
      previous_ = current_;
      current_ = decoder_.next((pos_ & 2) ? byte & 15 : byte >> 4);
    }
    const int value = (pos_++ & 1) ? current_ : (previous_ + current_) / 2;
    return 128 + value * gain / 32768;
  }
 private:
  const Pattern& pattern_;
  bool raw_;
  size_t pos_ = 0;
  int previous_ = 0, current_ = 0;
  ImaDecoder decoder_;
};

}  // namespace desk_audio
