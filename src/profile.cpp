#include "profile.h"

#ifdef DESKBUDDY_PROFILE
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>

namespace {
constexpr uint32_t limitsUs[] = {1000, 5000, 10000, 20000, 33000, 50000, 100000,
                                 250000, 500000, 1000000, 2500000, 5000000};

class Latency {
 public:
  void add(uint32_t us) {
    ++samples;
    if (us > peak) peak = us;
    size_t i = 0;
    while (i < limitCount && us > limitsUs[i]) ++i;
    ++buckets[i];
  }

  void print(const char* name) {
    if (!samples) return;
    const uint32_t rank = (samples * 95 + 99) / 100;
    uint32_t running = 0;
    size_t i = 0;
    for (; i < limitCount; ++i) {
      running += buckets[i];
      if (running >= rank) break;
    }
    const uint32_t upper = i < limitCount ? limitsUs[i] : peak;
    Serial.printf("[perf] %s n=%lu p95_upper_us=%lu max_us=%lu\n", name,
                  static_cast<unsigned long>(samples), static_cast<unsigned long>(upper),
                  static_cast<unsigned long>(peak));
    *this = {};
  }

 private:
  static constexpr size_t limitCount = sizeof(limitsUs) / sizeof(limitsUs[0]);
  uint32_t samples = 0, peak = 0, buckets[limitCount + 1] = {};
};

Latency uiTickTime, inputToFlush, frameTime, commandWait, commandRun;
uint32_t frames = 0, framePixelsTotal = 0, framePixelsMax = 0;
uint64_t inputAt = 0;
uint32_t lateFlushes = 0, mergedInputs = 0;
uint32_t uiReportAt = 0, netReportAt = 0;
}  // namespace

uint64_t profileClock() { return esp_timer_get_time(); }
void profileUiTick(uint32_t elapsedUs) { uiTickTime.add(elapsedUs); }
void profileInput() {
  if (inputAt) ++mergedInputs;
  else inputAt = profileClock();
}

void profileFlush() {
  if (!inputAt) return;
  const uint64_t elapsed = profileClock() - inputAt;
  if (elapsed > 500000) ++lateFlushes;
  inputToFlush.add(elapsed > UINT32_MAX ? UINT32_MAX : static_cast<uint32_t>(elapsed));
  inputAt = 0;
}

void profileFrame(uint32_t elapsedMs, uint32_t pixels) {
  frameTime.add(elapsedMs * 1000);
  ++frames;
  framePixelsTotal += pixels;
  if (pixels > framePixelsMax) framePixelsMax = pixels;
}

void profileCommand(uint32_t waitedMs, uint32_t elapsedUs) {
  commandWait.add(waitedMs * 1000);
  commandRun.add(elapsedUs);
}

void profileNetworkPoll(const char* operation, uint32_t elapsedUs) {
  if (elapsedUs < 100000) return;
  Serial.printf("[perf] %s us=%lu\n", operation, static_cast<unsigned long>(elapsedUs));
}

void profileUiReport() {
  const uint32_t now = millis();
  if (now - uiReportAt < 10000) return;
  uiReportAt = now;
  uiTickTime.print("ui_tick");
  inputToFlush.print("ui_event_to_flush");
  Serial.printf("[perf] flush_over_500ms=%u merged_inputs=%u pending_ms=%llu\n",
                lateFlushes, mergedInputs, inputAt ? (profileClock() - inputAt) / 1000 : 0ULL);
  lateFlushes = mergedInputs = 0;
  frameTime.print("display_frame");
  if (frames) {
    Serial.printf("[perf] frame_pixels_avg=%lu frame_pixels_max=%lu\n",
                  static_cast<unsigned long>(framePixelsTotal / frames),
                  static_cast<unsigned long>(framePixelsMax));
    frames = framePixelsTotal = framePixelsMax = 0;
  }
  Serial.printf("[perf] heap_free=%u heap_min=%u heap_largest=%u ui_stack_free=%u\n",
                static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_8BIT)),
                static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT)),
                static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)),
                static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
}

void profileNetworkReport() {
  const uint32_t now = millis();
  if (now - netReportAt < 10000) return;
  netReportAt = now;
  commandWait.print("command_wait");
  commandRun.print("command_run");
  Serial.printf("[perf] net_stack_free=%u\n", static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
}

void profileInternetReport() {
  Serial.printf("[perf] https_stack_free=%u\n", static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
}
#endif
