// Simulate a 3.2 s overspeed episode using the live scheduler and PCM renderer.
#include "gofa_tones.h"
#include "gofa_alert.h"
#include "gofa_wire.h"
#include "gofa_session.h"
#include "gofa_profile.h"
#include <cassert>
#include <cstdio>

int main() {
  using namespace gofa;
  char mac[18], uuid[37];
  const uint8_t address[] = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF};
  assert(identity(address, "00002a60-0000-1000-8000", mac, uuid));
  assert(!strcmp(mac, "AA:BB:CC:DD:EE:FF") && !strcmp(uuid, "00002a60-0000-1000-8000-AABBCCDDEEFF"));
  assert(!identity(address, "XXXXXXXX-XXXX-XXXX-XXXX", mac, uuid));
  Session s;
  assert(!s.allowRestart());
  assert(s.request() && s.allowRestart() && s.switching());
  s.leave();
  assert(!s.switching() && s.idle());
  assert(s.request() && s.allowRestart());
  s.refuse();
  assert(s.refused());
  s.leave();
  assert(s.request() && !s.request());
  s.leave();
  assert(!s.claim() && s.request());
  s.refuse();
  assert(s.refused());
  s.leave();
  assert(s.request() && s.claim() && s.active());
  s.leave();
  assert(!s.request());
  s.restored(false);
  assert(s.idle());

  Data d;
  Overspeed scheduler;
  d.reset(Link::Connected);
  d.speedAt = UINT32_MAX - 1000;
  assert(!d.stale(3998) && d.stale(3999));
  assert(scheduler.update(d, 3999) == Action::Stop);
  assert(decode(d, 0x3031, nullptr, 0, 4100));
  assert(d.speed == 0 && !d.stale(4100) && !d.speeding(4100));
  d.reset(Link::Connected);
  d.limitId = 6;
  const uint8_t over[] = {8, 1, 16, 2}, mute[] = {8, 1, 16, 3}, speed[] = {8, 61};
  assert(decode(d, 0x3033, over, sizeof over, 0));
  assert(scheduler.update(d, 0) == Action::Stop);
  d.speed = 60;
  assert(scheduler.update(d, 0) == Action::Stop);
  assert(decode(d, 0x3031, speed, sizeof speed, 0));
  assert(decode(d, 0x3033, mute, sizeof mute, 0));
  assert(scheduler.update(d, 0) == Action::Stop);
  assert(alertVolume(0) == 0 && alertVolume(1) == 4 && alertVolume(4) == 4);
  FILE* out = fopen(".pio/host/B-full.raw", "wb");
  assert(out);
  unsigned repeats = 0;
  for (unsigned t = 0; t < 3200; t += 20) {
    if (t % 1000 == 0) {
      assert(decode(d, 0x3031, speed, sizeof speed, t));
      assert(decode(d, 0x3033, over, sizeof over, t));
    }
    const auto action = scheduler.update(d, t);
    if (t % 400) {
      assert(action == Action::Hold);
      continue;
    }
    assert(action == Action::Play);
    ++repeats;
    desk_audio::ClipReader reader(overspeedCue);
    assert(reader.samples() == 6360);
    for (size_t i = 0; i < reader.samples(); ++i)
      fputc(reader.next(desk_audio::volumeGain[alertVolume(1)]), out);
    for (size_t i = reader.samples(); i < desk_audio::SampleRate * Overspeed::intervalMs / 1000; ++i)
      fputc(128, out);
  }
  fclose(out);
  assert(repeats == 8);
  d.speed = 60;
  assert(scheduler.update(d, 3200) == Action::Stop);
  d.speed = 61;
  d.over = false;
  assert(scheduler.update(d, 3220) == Action::Play);
  d.speed = 59;
  assert(scheduler.update(d, 3240) == Action::Stop);
  d.speed = 61;
  d.limitId = 0;
  assert(scheduler.update(d, 3260) == Action::Stop);
  d.over = true;
  assert(scheduler.update(d, 3280) == Action::Play);
  d.speedAt = 11000;
  assert(scheduler.update(d, 11000) == Action::Stop);
  d.speedAt = 6000;
  d.alertAt = 11000;
  assert(scheduler.update(d, 11000) == Action::Stop);
  d.link = Link::Lost;
  assert(scheduler.update(d, 11000) == Action::Stop);
  d.link = Link::Connected;
  d.alertAt = d.speedAt = UINT32_MAX - 1000;
  assert(scheduler.update(d, d.speedAt) == Action::Play);
  d.alertAt = d.speedAt = UINT32_MAX - 200;
  assert(scheduler.update(d, d.speedAt) == Action::Play);
  assert(scheduler.update(d, 198) == Action::Hold);
  assert(scheduler.update(d, 199) == Action::Play);
  puts("GOFA session, volume, mute, repeat, freshness, timer wrap passed");
}
