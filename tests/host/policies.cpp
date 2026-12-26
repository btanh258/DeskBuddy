#include "notification_wake.h"
#include "aod.h"
#include "panel.h"
#include "bounded_http_client.h"
#include "poll_backoff.h"
#include "home_polling.h"
#include "data.h"
#include "device_config.h"
#include "firmware_format.h"
#include "printer_power.h"
#include "printer_phase.h"
#include "cst_touch.h"
#include "lunar_calendar.h"
#include "music_text.h"
#include "night_sleep.h"
#include "runtime.h"
#include "local_preferences.h"
#include "ui_language.h"
#include <Preferences.h>

#include <cassert>
#include <cstdlib>
#include <cstring>

namespace {
time_t now = 0;
constexpr time_t Day = 1775001600;  // 2026-04-01 00:00 UTC
}

static unsigned long ticks = 0;
static int awakeSetting = 0;
unsigned long millis() { return ticks; }
void delay(unsigned long ms) { ticks += ms; }
void uiLoadAwakeSeconds(int seconds) { awakeSetting = seconds; }
int uiAwakeSeconds() { return awakeSetting; }

struct SplitResponse {
  unsigned long nextByte = 0, idleTimeout = 20;
  bool open = true;
  unsigned count = 0;
  virtual int available() { return open && ticks >= nextByte; }
  virtual uint8_t connected() { return open; }
  virtual int read() { return -1; }
  virtual int read(uint8_t* out, size_t size) {
    if (!size || !available()) return -1;
    *out = static_cast<uint8_t>('A' + count++);
    nextByte = ticks + 5;
    return 1;
  }
  virtual size_t readBytes(char*, size_t) = 0;
  virtual size_t readBytes(uint8_t*, size_t) = 0;
  void stop() { open = false; }
  void setTimeout(unsigned long ms) { idleTimeout = ms; }
  unsigned long getTimeout() { return idleTimeout; }
};
time_t testTime(time_t* out) { if (out) *out = now; return now; }

bool testLocalTime(const time_t* value, tm* out) {
  const tm* converted = std::localtime(value);
  if (converted) *out = *converted;
  return converted != nullptr;
}

int main() {
  for (int percent = 0; percent <= 100; ++percent) {
    assert(brightnessPercent(brightnessPosition(percent)) == percent);
    assert(bulbBrightnessPercent(10 + percent * 990 / 100) == percent);
  }
  // Match LVGL's pointer rounding on the 270 px bulb, AOD and display tracks.
  for (int low : {0, 5, 10}) {
    int hits[101] = {};
    const int start = brightnessPosition(low);
    const int range = brightnessPosition(100) - start;
    int last = low;
    for (int x = 0; x <= 270; ++x) {
      const int percent = brightnessPercent(start + (x * range + 135) / 270);
      assert(percent >= last && percent <= 100);
      ++hits[percent];
      last = percent;
    }
    for (int percent = low; percent <= 100; ++percent) {
      assert(hits[percent] > 0);
      if (percent > low && percent < 100 && percent % 5 == 0) {
        assert(hits[percent] > hits[percent - 1] && hits[percent] > hits[percent + 1]);
      }
    }
  }
  assert(bulbBrightnessPercent(0) == 0 && bulbBrightnessPercent(1001) == 100);
  BoundedHttpClient<SplitResponse> response;
  response.startRequest(12);
  char body[5]{};
  assert(response.readBytes(body, 4) == 3 && !strcmp(body, "ABC"));
  assert(!response.connected() && ticks == 12);
  BoundedHttpClient<SplitResponse> idleResponse;
  idleResponse.nextByte = ticks + 30;
  idleResponse.startRequest(100);
  assert(idleResponse.readBytes(body, 2) == 0 && ticks == 32);
  // ArduinoJson requests one byte at a time through the Stream interface.
  // A gap between TLS records must not be mistaken for EOF.
  BoundedHttpClient<SplitResponse> release;
  release.startRequest(100);
  SplitResponse& stream = release;
  for (int i = 0; i < 4; ++i) assert(stream.readBytes(body + i, 1) == 1);
  assert(!strcmp(body, "ABCD") && ticks == 47);
  release.stop();
  assert(stream.readBytes(body, 1) == 0 && ticks == 47);
  ticks = 0;
  PollBackoff retries;
  for (const uint32_t expected : {2000, 4000, 8000, 16000, 32000, 60000, 60000})
    assert(retries.next(2000) == expected);
  retries.reset();
  assert(retries.next(8000) == 8000);

  HomeReadSchedule forecastSchedule, airSchedule;
  const uint32_t start = UINT32_MAX - 4000;
  assert(forecastSchedule.due(start) && airSchedule.due(start));
  forecastSchedule.complete(start, true, 900000);
  airSchedule.complete(start, true, 1800000);
  assert(forecastSchedule.due(start + 1200000) && !airSchedule.due(start + 1200000));
  for (const uint32_t delayMs : {30000, 60000, 120000, 300000, 300000}) {
    forecastSchedule.complete(start, false, 900000);
    assert(!forecastSchedule.due(start + delayMs - 1) && forecastSchedule.due(start + delayMs));
  }
  forecastSchedule.complete(start, true, 900000);
  assert(!forecastSchedule.due(start + 899999));
  forecastSchedule.complete(start, false, 900000);
  assert(forecastSchedule.due(start + 30000));
  forecastSchedule.resume();
  assert(!forecastSchedule.due(start + 9999) && forecastSchedule.due(start + 10000));
  airSchedule.resume();
  assert(!airSchedule.due(start + 1799999));
  TimerMgr timer;
  timer.cdLeftSec = 60;
  assert(!timer.blocksDeepSleep());
  timer.cdPaused = true;
  assert(!timer.blocksDeepSleep());
  timer.cdStart(60);
  assert(timer.blocksDeepSleep() && !timer.cdPaused);
  timer.tick(millis() + 60000);
  assert(timer.cdDone && timer.blocksDeepSleep());
  timer.cdStop();
  timer.swRunning = true;
  assert(timer.blocksDeepSleep());

  char song[64];
  music_text::copy(song, "ĐIÊ\u0323P KHÚC – Mu\u031b\u0301t #1");
  assert(!strcmp(song, "ĐIỆP KHÚC – Mứt #1"));
  music_text::copy(song, "A\u0323\u0306 / a\u0306\u0323 / ậ / ñ / 🎵");
  assert(!strcmp(song, "Ặ / ặ / ậ / ñ / 🎵"));
  char shortTitle[5];
  music_text::copy(shortTitle, "A\u0323\u0306!🎵");
  assert(!strcmp(shortTitle, "Ặ!"));
  music_text::copy(shortTitle, "123ệ");
  assert(!strcmp(shortTitle, "123"));

  NotificationWake wake;
  constexpr uint32_t noticeAt = UINT32_MAX - 100;
  assert(wake.canDim(noticeAt + 10000, noticeAt, 10000));  // Ordinary alarm.
  wake.start(noticeAt, 30000);
  wake.start(noticeAt + 5000, 2000);  // A brief toast cannot cut a reminder short.
  assert(!wake.canDim(noticeAt + 39999, noticeAt, 10000));
  wake.start(noticeAt + 39000, 30000);  // A new notice extends the entire window.
  assert(!wake.canDim(noticeAt + 78999, noticeAt, 10000));
  assert(!wake.canDim(noticeAt + 79000, noticeAt + 78000, 10000));
  assert(wake.canDim(noticeAt + 88000, noticeAt + 78000, 10000));
  assert(!wake.canDim(noticeAt + 88000, noticeAt, 0));  // Awake Always.
  wake.start(noticeAt + 100000, 2000);
  assert(!wake.canDim(noticeAt + 111999, noticeAt + 100000, 10000));
  assert(wake.canDim(noticeAt + 112000, noticeAt + 100000, 10000));
  wake.start(noticeAt + 120000, 30000);
  wake.start(noticeAt + 149000, 2000);  // The toast ends after the reminder's hold.
  assert(!wake.canDim(noticeAt + 160999, noticeAt + 149000, 10000));
  assert(wake.canDim(noticeAt + 161000, noticeAt + 149000, 10000));

#ifdef _WIN32
  _putenv_s("TZ", "UTC0");
  _tzset();
#else
  setenv("TZ", "UTC0", 1);
  tzset();
#endif
  constexpr time_t evening = Day + 22 * 3600;
  constexpr time_t alarm = Day + 29 * 3600;
  constexpr time_t morning = Day + 31 * 3600;
  nightSleepSettings = {true, 22 * 60, 7 * 60};
  assert(!planNightSleep(0).wakeAt);
  assert(!planNightSleep(evening - 1).wakeAt);
  assert(!planNightSleep(morning).wakeAt);
  const auto morningWake = planNightSleep(evening);
  const auto testWake = planNightSleepTest(evening);
  assert(testWake.mode == NightSleepMode::Test && testWake.wakeAt == evening + nightSleepTestSeconds && !testWake.endAt);
  assert(!inAlarmWakeWindow(testWake.wakeAt, testWake));
  assert(planNightSleepTest(0).wakeAt == nightSleepTestSeconds);
  assert(morningWake.mode == NightSleepMode::Scheduled && morningWake.wakeAt == morning && morningWake.endAt == morning);
  assert(!inAlarmWakeWindow(morning - 120, morningWake));
  assert(planNightSleep(evening + 86400).wakeAt == morning + 86400);

  // An acknowledged evening dose can have an earlier schedule tomorrow.
  now = evening;
  auto& nightDose = g_work.meds[0];
  nightDose.hour = 20;
  nightDose.enabled = nightDose.taken = true;
  nightDose.firedYday = workLocalDay();
  nightDose.nextMinute = 6 * 60;
  assert(planNightSleep(evening).wakeAt == morning - 3600 - nightAlarmLeadSeconds);
  assert(planNightSleepNow(evening).wakeAt == morning - 3600 - nightAlarmLeadSeconds);
  nightDose.taken = false;
  nightDose.snoozeUntil = evening + 600;
  assert(planNightSleep(evening).wakeAt == evening + 600 - nightAlarmLeadSeconds);
  assert(!planNightSleep(evening + 599).wakeAt);
  nightDose.snoozeUntil = 0;
  assert(!planNightSleep(evening).wakeAt);
  g_work = {};
  now = 0;

  g_timer.alarms[0] = {6, 30, true, "Alarm 1", 126090};
  g_timer.alarms[1] = {5, 0, true, "Alarm 2", 126090};
  const auto alarmWake = planNightSleep(evening);
  assert(alarmWake.wakeAt == alarm - 60 && alarmWake.endAt == morning);
  assert(inAlarmWakeWindow(alarm, alarmWake));
  assert(!inAlarmWakeWindow(morning, alarmWake));
  assert(!planNightSleep(alarmWake.wakeAt).wakeAt);
  assert(!planNightSleep(alarm).wakeAt);  // Wait until the alarm has been shown.
  bool sleepAlarmMissed = false;
  int sleepAlarmDay = -1;
  now = alarm - 1;
  assert(dueAlarm(sleepAlarmMissed, sleepAlarmDay) == -1);
  now = alarm;
  assert(dueAlarm(sleepAlarmMissed, sleepAlarmDay) == 1 && !sleepAlarmMissed);
  g_timer.alarms[1].firedDay = sleepAlarmDay;
  const auto secondWake = planNightSleep(alarm + 20);
  assert(secondWake.wakeAt == morning - 1800 - 60 && secondWake.endAt == morning);
  g_timer.alarms[0].firedDay = 126091;
  assert(planNightSleep(morning - 1780).wakeAt == morning);
  g_timer.alarms[0] = {8, 0, true, "Alarm 1", 126090};
  g_timer.alarms[1].enabled = false;
  assert(planNightSleep(evening).wakeAt == morning);
  g_timer = {};
  nightSleepSettings = {true, 13 * 60, 14 * 60 + 30};
  assert(!planNightSleep(Day + 12 * 3600).wakeAt);
  assert(planNightSleep(Day + 13 * 3600).wakeAt == Day + 14 * 3600 + 1800);
  assert(!planNightSleep(evening).wakeAt);
  nightSleepSettings.endMinute = nightSleepSettings.startMinute;
  assert(!planNightSleep(Day + 13 * 3600).wakeAt);
  nightSleepSettings = {false, 22 * 60, 7 * 60};
  assert(!planNightSleep(evening).wakeAt);

  const auto bootOnly = planNightSleepNow(0);
  assert(bootOnly.mode == NightSleepMode::Manual && !bootOnly.wakeAt && !bootOnly.endAt);
  assert(planNightSleepNow(morning - 1).wakeAt == morning);
  assert(planNightSleepNow(morning).wakeAt == morning + 86400);
  const auto daytimeWake = planNightSleepNow(evening - 2 * 3600);
  assert(daytimeWake.mode == NightSleepMode::Manual && daytimeWake.wakeAt == morning && !daytimeWake.endAt);
  nightSleepSettings.enabled = true;
  assert(!inAlarmWakeWindow(morning, daytimeWake));

  g_timer.alarms[0] = {5, 0, true, "Alarm 1", 126090};
  g_timer.alarms[1] = {8, 0, true, "Alarm 2", 126090};
  const auto manualAlarmWake = planNightSleepNow(evening);
  assert(manualAlarmWake.wakeAt == alarm - nightAlarmLeadSeconds);
  assert(!inAlarmWakeWindow(alarm, manualAlarmWake));
  assert(planNightSleepNow(alarm - nightAlarmLeadSeconds).mode == NightSleepMode::None);
  assert(planNightSleepNow(alarm).mode == NightSleepMode::None);
  g_timer.alarms[0].firedDay = 126091;
  assert(planNightSleepNow(alarm + 1).wakeAt == morning);
  g_timer = {};

  assert(nightSleepCanPauseNetwork(NightSleepMode::Manual, false, false, false));
  assert(!nightSleepCanPauseNetwork(NightSleepMode::Manual, true, false, false));
  assert(!nightSleepCanPauseNetwork(NightSleepMode::Manual, false, true, false));
  assert(!nightSleepCanPauseNetwork(NightSleepMode::Manual, false, false, true));
  assert(!nightSleepCanPauseNetwork(NightSleepMode::None, false, false, false));
  assert(!nightSleepCanPauseNetwork(NightSleepMode::Test, false, true, false));
  assert(!nightSleepCanPauseNetwork(NightSleepMode::Test, false, false, true));
  assert(nightSleepCanPauseNetwork(NightSleepMode::Test, false, false, false));
  assert(!nightSleepCanPauseNetwork(NightSleepMode::Test, true, false, false));

#ifdef _WIN32
  _putenv_s("TZ", "ICT-7");
  _tzset();
#else
  setenv("TZ", "ICT-7", 1);
  tzset();
#endif
  constexpr time_t vietnamStart = 1798732800;  // 2026-12-31 23:00 in Vietnam.
  constexpr time_t vietnamEnd = vietnamStart + 8 * 3600;
  nightSleepSettings = {true, 23 * 60, 7 * 60};
  assert(!planNightSleep(vietnamStart - 1).wakeAt);
  assert(planNightSleep(vietnamStart).wakeAt == vietnamEnd);
  assert(planNightSleep(vietnamEnd - 1).wakeAt == vietnamEnd);
  assert(!planNightSleep(vietnamEnd).wakeAt);
  g_timer.alarms[0] = {0, 0, true, "New year", 126364};
  assert(planNightSleep(vietnamStart).wakeAt == vietnamStart + 3600 - nightAlarmLeadSeconds);
  assert(planNightSleepNow(vietnamStart).wakeAt == vietnamStart + 3600 - nightAlarmLeadSeconds);
  g_timer = {};
#ifdef _WIN32
  _putenv_s("TZ", "UTC0");
  _tzset();
#else
  setenv("TZ", "UTC0", 1);
  tzset();
#endif
  nightSleepSettings = {};
  now = 0;

  std::tm civil{};
  civil.tm_year = 126;
  civil.tm_yday = 47;  // 2026-02-17, Tết.
  auto lunar = vietnameseLunarDate(civil);
  assert(lunar.day == 1 && lunar.month == 1 && !lunar.leap);
  --civil.tm_yday;
  lunar = vietnameseLunarDate(civil);
  assert(lunar.day == 29 && lunar.month == 12 && !lunar.leap);
  civil.tm_year = 125;
  civil.tm_yday = 205;  // 2025-07-25, first day of leap month 6.
  lunar = vietnameseLunarDate(civil);
  assert(lunar.day == 1 && lunar.month == 6 && lunar.leap);
  civil.tm_year = 133;
  civil.tm_yday = 355;  // 2033-12-22, first day of leap month 11.
  lunar = vietnameseLunarDate(civil);
  assert(lunar.day == 1 && lunar.month == 11 && lunar.leap);
  civil.tm_year = 200;
  assert(!vietnameseLunarDate(civil).day);

  loadUserState();

  WeatherData weather;
  assert(!weatherFresh(weather, 0) && !airQualityFresh(weather, 0));
  const uint32_t weatherSample = UINT32_MAX - 100;
  weather.ok = true;
  weather.updatedMs = weather.aqiUpdatedMs = weatherSample;
  weather.aqi = 42;
  assert(weatherFresh(weather, weatherSample + WeatherFreshMs - 1));
  assert(!weatherFresh(weather, weatherSample + WeatherFreshMs));
  assert(weatherFresh(weather, weatherSample + 60U * 60000, AmbientWeatherFreshMs));
  assert(weatherFresh(weather, weatherSample + 65U * 60000 - 1, AmbientWeatherFreshMs));
  assert(!weatherFresh(weather, weatherSample + 65U * 60000, AmbientWeatherFreshMs));
  assert(airQualityFresh(weather, weatherSample + AirQualityFreshMs - 1));
  assert(!airQualityFresh(weather, weatherSample + AirQualityFreshMs));

  assert(useNightTheme(0));
  for (int minute = 0; minute < 24 * 60; ++minute) {
    const time_t instant = Day + 60 * minute;
    const bool night = minute < 5 * 60 || minute >= 18 * 60;
    assert(nightWeatherAt(minute / 60) == night);
    assert(useNightTheme(instant) == night);
    assert(printerQuietHours(instant) == (minute < 6 * 60 || minute >= 22 * 60));
  }
  assert(nightWeatherAt(4) && !nightWeatherAt(5) && !nightWeatherAt(17) && nightWeatherAt(18));
  for (const int delay : {0, 5, 10, 30, 60}) assert(validBulbOffDelay(delay));
  for (const int delay : {-1, 1, 15, 59, 61}) assert(!validBulbOffDelay(delay));
  assert(tuyaCommandDevice(NetworkAction::BulbOffTimer, 60) == 0);
  assert(bulbTimerConfirmed(0, true, 0, 500, 0));
  assert(!bulbTimerConfirmed(0, true, 4, 500, 0));
  assert(bulbTimerConfirmed(60, true, 59, 1100, 100));
  assert(!bulbTimerConfirmed(60, false, 0, 500, 0));
  assert(!bulbTimerConfirmed(60, true, 60, 7000, 6000));
  assert(!bulbTimerConfirmed(30, true, -1, 10, 0));
  assert(!bulbTimerConfirmed(30, true, 4, 100, 0));
  assert(bulbTimerConfirmed(5, false, 0, 5100, 4000));
  assert(!bulbTimerConfirmed(5, true, 0, 5100, 4000));
  assert(printerConfirmedIdle("ready", "standby", "Idle", true, false));
  const char* detection = crealityPrintPhase(1, 15);
  assert(detection && !strcmp(detection, "Print Plate Detection"));
  assert(!strcmp(printerOperation("complete", 2, detection, false, false), detection));
  assert(!strcmp(printerOperation("standby", 2, nullptr, true, false), "Preparing"));
  assert(!strcmp(printerOperation("complete", 0, nullptr, true, false), "Busy"));
  assert(!printerOperation("complete", 0, nullptr, false, false));
  assert(!printerOperation("paused", 2, detection, true, true));
  assert(!printerOperation("error", 2, detection, true, false));
  assert(!crealityPrintPhase(2, 15) && !crealityPrintPhase(1, 100));
  assert(!strcmp(crealityPrintPhase(9, 7), "Loading filament"));
  assert(printerConfirmedIdle("ready", "complete", "Ready", true, false));
  assert(!printerConfirmedIdle("ready", "printing", "Printing", true, true));
  assert(!printerConfirmedIdle("ready", "paused", "Idle", true, false));
  assert(!printerConfirmedIdle("ready", "standby", "Ready", false, false));
  assert(!printerConfirmedIdle("ready", "standby", "", true, false));
  assert(!printerConfirmedIdle("", "standby", "Idle", true, false));
  PrinterData printer;
  constexpr uint32_t sampledAt = UINT32_MAX - 10;
  printer.updatedMs = sampledAt;
  assert(!printerSampleFresh(printer, sampledAt));
  printer.ok = true;
  assert(printerSampleFresh(printer, sampledAt + PrinterFreshMs - 1));
  assert(!printerSampleFresh(printer, sampledAt + PrinterFreshMs));
  assert(printer.totalDuration < 0 && printer.printDuration < 0);
  {
    PrinterData sample = printer;
    strcpy(sample.state, "complete");
    assert(!printerSupersedesCompletion(sample, sampledAt));
    for (bool motion : {false, true}) {
      const char* phase = printerOperation("complete", 0, nullptr, motion, !motion);
      assert(phase && !strcmp(phase, "Busy"));
      strcpy(sample.phase, phase);
      strcpy(sample.state, phase);
      sample.completionPending = true;
      assert(!printerSupersedesCompletion(sample, sampledAt));
    }
    sample.phase[0] = 0;
    strcpy(sample.state, "complete");
    sample.completionPending = false;
    assert(!printerSupersedesCompletion(sample, sampledAt));
    strcpy(sample.state, "printing");
    sample.jobActive = true;
    assert(printerSupersedesCompletion(sample, sampledAt));
    assert(!printerSupersedesCompletion(sample, sampledAt + PrinterFreshMs));
    sample.ok = false;
    assert(!printerSupersedesCompletion(sample, sampledAt));
  }
  DevicePolling baseline;
  for (const uint32_t expected : {10000U, 30000U, 120000U, BackgroundPlugIntervalMs}) {
    baseline.observedPlug(0, false, false);
    assert(baseline.needsPlugBaseline() && baseline.baselineDelay() == expected);
  }
  assert(printMeterInterval(119999) == PrintPowerIntervalMs);
  assert(printMeterInterval(120000) == 60000 && printMeterInterval(600000) == 300000);
  assert(printMeterInterval(BackgroundPlugIntervalMs) == BackgroundPlugIntervalMs);

  DevicePolling devicePolls;
  assert(devicePolls.needsPlugBaseline() && !devicePolls.mayPollPrinter(true));
  assert(devicePolls.mayPollPrinter(false));  // Installations without a paired i7.
  assert(devicePolls.dueDevice(sampledAt, false) == PrinterPlugIndex);
  assert(!devicePolls.observedPlug(sampledAt, true, true));  // Initial state is not a transition.
  assert(devicePolls.dueDevice(sampledAt + BackgroundPlugIntervalMs - 1, false) == -1);
  assert(devicePolls.dueDevice(sampledAt + BackgroundPlugIntervalMs, false) == PrinterPlugIndex);
  devicePolls.refreshForeground();
  for (int device = 0; device < 4; ++device) {
    assert(devicePolls.dueDevice(10, true) == device);
    devicePolls.finishForeground(10, device);
  }
  assert(devicePolls.dueDevice(3009, true) == -1);
  assert(devicePolls.dueDevice(3010, true) == 0);
  assert(!devicePolls.observedPlug(100, true, false));
  assert(!devicePolls.needsPlugBaseline() && !devicePolls.mayPollPrinter(true));
  assert(!devicePolls.observedPlug(200, false, false));
  assert(!devicePolls.mayPollPrinter(true));  // A timeout cannot turn a confirmed OFF into ON.
  assert(devicePolls.dueDevice(200 + BackgroundPlugIntervalMs - 1, false) == -1);
  assert(devicePolls.observedPlug(300, true, true));  // Failed read between OFF and ON.
  assert(!devicePolls.observedPlug(400, true, true));
  assert(devicePolls.mayPollPrinter(true));
  assert(!devicePolls.mayPollPrinter(true, 3, 1));  // Previous visit's ON cannot unlock this visit.
  assert(!devicePolls.mayPollPrinter(true, 3, 0));  // The new read failed.
  assert(devicePolls.mayPollPrinter(true, 3, 3) && devicePolls.mayPollPrinter(true, 4, 3));
  assert(devicePolls.dueDevice(400 + PrintPowerIntervalMs - 1, false, PrintPowerIntervalMs) == -1);
  assert(devicePolls.dueDevice(400 + PrintPowerIntervalMs, false, PrintPowerIntervalMs) == PrinterPlugIndex);
  assert(devicePolls.dueDevice(400 + PrintPowerIntervalMs, false) == -1);
  devicePolls.refreshForeground();
  assert(devicePolls.dueDevice(401, true) == 0);
  devicePolls.finishForeground(401, 0);
  assert(devicePolls.dueDevice(402, false) == -1);  // Cancel catch-up as soon as the page hides.
  devicePolls.refreshForeground();
  assert(devicePolls.dueDevice(403, true) == 0);

  PlugState plug;
  plug.sampledMs = sampledAt;
  assert(!plugSampleFresh(plug, sampledAt, PlugDisplayFreshMs));
  plug.ok = true;
  assert(plugSampleFresh(plug, sampledAt + PlugDisplayFreshMs - 1, PlugDisplayFreshMs));
  assert(!plugSampleFresh(plug, sampledAt + PlugDisplayFreshMs, PlugDisplayFreshMs));
  assert(plugSampleFresh(plug, sampledAt + PlugDisplayFreshMs, PlugIdleFreshMs));
  assert(!plugSampleFresh(plug, sampledAt + PlugIdleFreshMs, PlugIdleFreshMs));
  const auto offline = plugOffState(printer, false);
  assert(offline == PlugOffState::Offline);
  assert(!canTurnPlugOff(printer, false));
  strcpy(printer.state, "disconnected");
  assert(!canTurnPlugOff(printer, true));
  strcpy(printer.state, "complete");
  printer.powerOffSafe = true;
  printer.nozzle = printer.bed = 30;
  assert(!canTurnPlugOff(printer, true));  // No target readings yet.
  printer.nozzleTarget = printer.bedTarget = 0;
  printer.nozzle = 180; printer.bed = 60;
  assert(!canTurnPlugOff(printer, true));
  printer.nozzle = printer.bed = 40;
  assert(canTurnPlugOff(printer, true));
  printer.jobActive = true;
  assert(!canTurnPlugOff(printer, true));
  printer.jobActive = false;
  printer.issue = PrinterIssue::Unauthorized;
  assert(!canTurnPlugOff(printer, true));

  plug.on = true;
  assert(observeIdlePower(printer, plug, sampledAt) == IdlePowerObservation::NotIdle);
  printer.issue = PrinterIssue::None;
  assert(observeIdlePower(printer, plug, sampledAt) == IdlePowerObservation::Idle);
  const auto reminderAt = sampledAt + PrinterIdlePowerPrompt::IntervalMs;
  printer.updatedMs = reminderAt;
  assert(observeIdlePower(printer, plug, reminderAt) == IdlePowerObservation::Idle);
  assert(!plugSampleFresh(plug, reminderAt, PlugDisplayFreshMs));
  printer.updatedMs = sampledAt;
  printer.jobActive = true;
  plug.ok = false;
  assert(observeIdlePower(printer, plug, sampledAt) == IdlePowerObservation::NotIdle);
  printer.jobActive = false;
  assert(observeIdlePower(printer, plug, sampledAt) == IdlePowerObservation::Unavailable);
  plug.ok = true;
  plug.on = false;
  assert(observeIdlePower(printer, plug, sampledAt + PrinterFreshMs) == IdlePowerObservation::NotIdle);

  uint8_t touch[7] = {0, 0, 1, 0, 120, 0, 160};
  int x = -1, y = -1;
  assert(decodeCstTouch(touch, 320, 240, x, y) == TouchSample::Pressed && x == 160 && y == 119);
  touch[3] = 0x80;
  assert(decodeCstTouch(touch, 320, 240, x, y) == TouchSample::Pressed);
  touch[3] = 0x40;
  assert(decodeCstTouch(touch, 320, 240, x, y) == TouchSample::Released);
  touch[2] = 0;
  assert(decodeCstTouch(touch, 320, 240, x, y) == TouchSample::Released);
  touch[2] = 1; touch[3] = 0; touch[4] = 240;
  assert(decodeCstTouch(touch, 320, 240, x, y) == TouchSample::ReadError);
  assert(!plugCommandExpired(5499, 500));
  assert(plugCommandExpired(5500, 500));
  assert(!plugCommandExpired(100, UINT32_MAX - 100));

  PrinterData temperatures;
  assert(!printerCooledForPowerOff(temperatures));
  temperatures.nozzleTarget = temperatures.bedTarget = 0;
  temperatures.nozzle = temperatures.bed = 40;
  assert(printerCooledForPowerOff(temperatures));
  temperatures.bed = 41;
  assert(!printerCooledForPowerOff(temperatures));
  temperatures.bed = 30;
  temperatures.nozzleTarget = 180;
  assert(!printerCooledForPowerOff(temperatures));
  temperatures.nozzleTarget = 0;
  temperatures.nozzle = NAN;
  assert(!printerCooledForPowerOff(temperatures));

  PrinterIdlePowerPrompt darkIdle;
  PrinterData cool;
  cool.ok = cool.powerOffSafe = true;
  cool.nozzleTarget = cool.bedTarget = 0;
  cool.nozzle = cool.bed = 30;
  PlugState idlePlug;
  idlePlug.on = idlePlug.ok = true;
  for (uint32_t t = 0; t < PrinterIdlePowerPrompt::IntervalMs;) {
    cool.updatedMs = t;
    assert(!darkIdle.update(t, observeIdlePower(cool, idlePlug, t), true));
    const auto step = darkIdle.darkIdlePollInterval(cool, idlePlug, t);
    assert(step == (t < PrinterIdlePowerPrompt::IntervalMs - 30000 ? 30000 : 10000));
    if (step == 30000) {
      const auto staleAt = t + PrinterFreshMs;
      assert(!printerSampleFresh(cool, staleAt));
      assert(!darkIdle.update(staleAt, observeIdlePower(cool, idlePlug, staleAt), true));
    }
    t += step;
  }
  cool.updatedMs = PrinterIdlePowerPrompt::IntervalMs;
  assert(darkIdle.update(cool.updatedMs, observeIdlePower(cool, idlePlug, cool.updatedMs), true));
  assert(darkIdle.darkIdlePollInterval(cool, idlePlug, cool.updatedMs) == 10000);
  PrinterIdlePowerPrompt earlyIdle;
  cool.nozzle = 41;
  assert(earlyIdle.darkIdlePollInterval(cool, idlePlug, 0) == 10000);
  cool.nozzle = 30;
  idlePlug.ok = false;
  assert(earlyIdle.darkIdlePollInterval(cool, idlePlug, 0) == 10000);
  PrinterIdlePowerPrompt idlePrompt;
  const auto interval = PrinterIdlePowerPrompt::IntervalMs;
  const auto maxGap = PrinterIdlePowerPrompt::MaxObservationGapMs;
  const auto idle = IdlePowerObservation::Idle;
  const auto unavailable = IdlePowerObservation::Unavailable;
  const auto notIdle = IdlePowerObservation::NotIdle;
  const uint32_t idleStart = UINT32_MAX - 100;
  auto observeUntilDue = [&](uint32_t from) {
    for (uint32_t elapsed = 0; elapsed < interval; elapsed += maxGap / 2)
      assert(idlePrompt.update(from + elapsed, idle, true) == 0);
    assert(idlePrompt.update(from + interval - 1, idle, true) == 0);
  };
  observeUntilDue(idleStart);
  assert(idlePrompt.update(idleStart + interval, unavailable, true) == 0);
  const auto firstCycle = idlePrompt.cycle();
  const uint32_t first = idlePrompt.update(idleStart + interval + 5000, idle, true);
  assert(first && idlePrompt.update(idleStart + interval + 5001, idle, true) == first);
  const uint32_t replyAt = idleStart + interval + 60000;
  assert(idlePrompt.update(replyAt, idle, true) == first);
  assert(idlePrompt.defer(first, replyAt));
  assert(!idlePrompt.defer(first, replyAt));
  assert(idlePrompt.cycle() != firstCycle);
  observeUntilDue(replyAt);
  assert(idlePrompt.update(replyAt + interval, idle, false) == 0);
  const auto dueAt = replyAt + interval + 1;
  const uint32_t second = idlePrompt.update(dueAt, idle, true);
  assert(second && second != first && !idlePrompt.defer(first, dueAt));
  assert(idlePrompt.update(dueAt + 1, unavailable, true) == 0);
  assert(!idlePrompt.defer(second, dueAt + 1));
  const auto interruptedCycle = idlePrompt.cycle();
  const uint32_t restored = idlePrompt.update(dueAt + 5000, idle, true);
  assert(restored && restored != second);
  assert(idlePrompt.cycle() == interruptedCycle);
  assert(idlePrompt.update(dueAt + 5001, notIdle, true) == 0);
  assert(!idlePrompt.defer(restored, dueAt + 5001));
  const auto nextIdleAt = dueAt + 5002;
  observeUntilDue(nextIdleAt);
  assert(idlePrompt.update(nextIdleAt + interval, idle, true) != 0);
  assert(idlePrompt.update(nextIdleAt + interval + 1, unavailable, true) == 0);
  assert(idlePrompt.update(nextIdleAt + interval + maxGap, idle, true) == 0);

  firmware::Version oldVersion, newVersion;
  assert(oldVersion.parse("2.0.1") && newVersion.parse("v2.0.2"));
  assert(newVersion.newerThan(oldVersion) && !(newVersion == oldVersion));
  assert(!newVersion.parse("v2.0.2-beta"));
  assert(!newVersion.parse("v1000000.0.0"));
  constexpr size_t otaSlot = 0x1e0000, otaPackage = 1836678;
  assert(firmware::downloadSize(otaPackage, otaPackage, otaSlot) == otaPackage);
  assert(firmware::downloadSize(otaPackage, -1, otaSlot) == otaPackage);
  assert(firmware::downloadSize(0, otaPackage, otaSlot) == otaPackage);
  assert(firmware::downloadSize(0, -1, otaSlot) == 0);
  assert(firmware::downloadSize(otaPackage, otaPackage + 1, otaSlot) == 0);
  assert(firmware::downloadSize(otaPackage, -1, 0) == 0);
  assert(firmware::downloadSize(otaSlot + firmware::TrailerSize + 1, -1, otaSlot) == 0);
  assert(firmware::matchesResumeRange("bytes 1024-2047/2048", 1024, 2048, 1024));
  assert(firmware::matchesResumeRange("bytes 1024-2047/2048", 1024, 2048, -1));
  assert(!firmware::matchesResumeRange("bytes 1023-2047/2048", 1024, 2048, -1));
  assert(!firmware::matchesResumeRange("bytes 1024-1535/2048", 1024, 2048, 512));
  assert(!firmware::matchesResumeRange("bytes 1024-2047/4096", 1024, 2048, -1));
  assert(!firmware::matchesResumeRange("bytes 1024-2047/2048", 1024, 2048, 1023));
  assert(!firmware::matchesResumeRange("", 1024, 2048, -1));
  assert(!firmware::matchesResumeRange("bytes 0-2047/2048", 0, 2048, 2048));

  auto& dose = g_work.meds[0];
  dose.enabled = true;
  assert(!clockReady() && workTick1s(false) == 0);
  now = Day + 8 * 3600 + 45 * 60;
  assert(clockReady() && workTick1s(false) == 4 && g_work.medEventMissed);
  auto& secondDose = g_work.meds[1];
  secondDose.hour = 8;
  secondDose.minute = 40;
  secondDose.enabled = true;
  const int medicineDay = workLocalDay();
  assert(workTick1s(false, {medicineDay, 1}) == 4 && g_work.medEventSlot == 1);
  assert(workTick1s(false, {medicineDay, 3}) == 0);
  secondDose.enabled = false;
  assert(workMedDismiss(0, medicineDay));
  assert(!dose.taken && workTick1s(false) == 0);

  now = Day + 86400 + 8 * 3600;
  assert(workTick1s(false) == 4 && !g_work.medEventMissed);
  assert(workMedSnooze(0, workLocalDay()));
  assert(!workMedTaken(0, workLocalDay()));  // The previous dialog cannot act during snooze.
  now += 599;
  assert(workTick1s(false) == 0);
  ++now;
  assert(workTick1s(false) == 4 && !g_work.medEventMissed);
  assert(workMedTaken(0, workLocalDay()));
  assert(dose.taken && workTick1s(false) == 0);
  workSetMedTime(0, 9 * 60);
  now += 3600;
  assert(dose.hour == 8 && dose.nextMinute == 9 * 60 && dose.taken && workTick1s(false) == 0);
  now = Day + 2 * 86400 + 9 * 3600;
  assert(workTick1s(false) == 4 && dose.hour == 9 && dose.nextMinute == -1);
  assert(workMedTaken(0, workLocalDay()));

  dose.hour = 23;
  dose.minute = 55;
  now = Day + 2 * 86400 + 23 * 3600 + 55 * 60;
  dose.firedYday = -1;
  dose.taken = false;
  assert(workTick1s(false) == 4);
  const int unhandledDay = workLocalDay();
  now += 5 * 60;
  assert(workTick1s(false) == 4 && g_work.medEventDay == unhandledDay && !g_work.medEventMissed);
  now += 25 * 60;
  assert(workTick1s(false) == 4 && g_work.medEventMissed && dose.carried.size() == 1);
  assert(workMedDismiss(0, unhandledDay) && dose.carried.empty());
  assert(workTick1s(false) == 0);

  now = Day + 3 * 86400 + 23 * 3600 + 55 * 60;
  dose.hour = 23;
  dose.minute = 55;
  assert(workTick1s(false) == 4 && !g_work.medEventMissed);
  const auto carriedSlotZero = [](int slot, int) { return slot == 0; };
  const int previousMedicineDay = workLocalDay();
  assert(workMedSnooze(0, previousMedicineDay));
  assert(planNightSleep(now).wakeAt == now + 600 - nightAlarmLeadSeconds);
  now += 600;
  assert(workTick1s(false) == 4 && !g_work.medEventMissed && g_work.medEventDay == previousMedicineDay);
  assert(workTick1s(false, {workLocalDay(), 0, carriedSlotZero}) == 0);
  assert(workMedSnooze(0, previousMedicineDay));
  Preferences::records.clear();
  // Reboot with both the snoozed occurrence and the daily schedule intact.
  auto snapshot = g_work;
  loadUserState();
  g_work = snapshot;
  persistUserState(true);
  g_work = {};
  loadUserState();
  assert(dose.carried.size() == 1 && dose.carried.front().until == now + 600 && dose.carried.front().day == previousMedicineDay);
  dose.hour = 0;
  dose.minute = 15;  // Both occurrences of slot 0 now fall at 00:15.
  assert(planNightSleep(now).wakeAt == now + 600 - nightAlarmLeadSeconds);
  now += 600;
  assert(workTick1s(false) == 4 && !g_work.medEventMissed && g_work.medEventDay == previousMedicineDay);
  assert(workTick1s(false, {workLocalDay(), 0, carriedSlotZero}) == 4 && g_work.medEventDay == workLocalDay());
  assert(workTick1s(false, {workLocalDay(), 1, carriedSlotZero}) == 0);
  assert(workMedTaken(0, previousMedicineDay) && !dose.taken);
  dose.hour = 23;
  dose.minute = 55;
  dose.firedYday = -1;
  now = Day + 4 * 86400 + 23 * 3600 + 55 * 60;
  assert(workTick1s(false, {previousMedicineDay, 1}) == 4);
  assert(dose.firedYday == workLocalDay());
  assert(!workMedSnooze(0, previousMedicineDay));
  assert(!workMedDismiss(0, previousMedicineDay));
  assert(!workMedTaken(0, previousMedicineDay));
  assert(!dose.taken && dose.snoozeUntil == 0);
  assert(workMedTaken(0, workLocalDay()));

  now = Day + 4 * 86400 + 9 * 3600;
  g_timer.alarms[0].hour = 8;
  g_timer.alarms[0].enabled = true;
  bool missed = false;
  int day = -1;
  assert(dueAlarm(missed, day) == 0 && missed);
  g_timer.alarms[0].firedDay = day;
  assert(dueAlarm(missed, day) == -1);

  deviceConfigBegin();
  assert(deviceConfigReady() && !integrationConfig().printerEnabled && !*deviceConfig().printerHost);
  auto legacy = deviceConfig();
  auto legacyPurifier = purifierConfig();
  strcpy(legacy.printerHost, "printer.local");
  strcpy(legacyPurifier.address, "192.168.1.10");
  strcpy(legacyPurifier.token, "00000000000000000000000000000000");
  Preferences storage;
  storage.putBytes("v1", &legacy, sizeof(legacy));
  storage.putBytes("purifier-v1", &legacyPurifier, sizeof(legacyPurifier));

  deviceConfigBegin(true);
  assert(deviceConfigReadyForBoot() && !deviceConfigReady());
  assert(integrationConfig().printerEnabled && integrationConfig().purifierEnabled);
  assert(!saveDeviceConfig(legacy, legacyPurifier, integrationConfig()));
  assert(!storage.isKey("v2"));
  Preferences::writable = false;
  assert(!deviceConfigFinishTrialBoot() && !deviceConfigReady() && !storage.isKey("v2"));
  Preferences::writable = true;

  deviceConfigBegin(true);
  assert(deviceConfigFinishTrialBoot() && deviceConfigReady() && storage.isKey("v2"));
  deviceConfigBegin();
  assert(deviceConfigReady() && integrationConfig().printerEnabled && integrationConfig().purifierEnabled);
  assert(storage.isKey("v2") && storage.isKey("v1"));

  auto edited = integrationConfig();
  auto editedPurifier = purifierConfig();
  strcpy(edited.weatherTimezone, "America/New_York");
  edited.purifierEnabled = false;
  editedPurifier.address[0] = editedPurifier.token[0] = '\0';
  Preferences::writable = false;
  assert(!saveDeviceConfig(legacy, editedPurifier, edited));
  deviceConfigBegin();
  assert(deviceConfigReady() && integrationConfig().purifierEnabled);
  Preferences::writable = true;
  assert(saveDeviceConfig(legacy, editedPurifier, edited));
  deviceConfigBegin();
  assert(deviceConfigReady() && !integrationConfig().purifierEnabled && !*purifierConfig().token);
  assert(strcmp(integrationConfig().weatherTimezone, "America/New_York") == 0);

  Preferences::records.clear();
  loadUserState();
  assert(!g_work.meds[0].enabled && !g_work.meds[1].enabled);
  assert(!pollMusic(HomeView::Hidden) && !pollClimate(HomeView::Hidden, false));
  assert(touchReadPeriod(10, true) == 20 && touchReadPeriod(10, false) == 15);
  assert(touchReadPeriod(0, false) == 20 && touchReadPeriod(100, true) == 20);
  assert(pollMusic(HomeView::AmbientPlaying) && !pollClimate(HomeView::AmbientPlaying, false));
  assert(!pollClimate(HomeView::AmbientPlaying, true));
  assert(nestIdle(HomeView::AmbientMusic, false));
  {
    AmbientNestSchedule idle;
    uint32_t stamp = UINT32_MAX - 1000;
    assert(!idle.waiting(stamp));
    for (unsigned minutes : {2, 5, 30, 60, 60}) {
      const auto next = idle.defer(stamp, true);
      assert(next == stamp + minutes * 60000U);
      assert(idle.waiting(stamp) && idle.waiting(next - 1) && !idle.waiting(next));
      assert(idle.deadline() == next);
      stamp = next;
    }
    idle.reset();
    assert(!idle.waiting(stamp));
    assert(idle.defer(stamp, true) == stamp + 120000);
    stamp += 120000;
    assert(idle.defer(stamp, false) == stamp + 120000);
    stamp += 120000;
    assert(idle.defer(stamp, true) == stamp + 300000);
    idle.reset();
    assert(idle.defer(stamp, false) == stamp + 120000);
    assert(idle.defer(stamp + 120000, true) == stamp + 240000);
  }
  assert(nestIdle(HomeView::AmbientPlaying, false) && !nestIdle(HomeView::AmbientMusic, true));
  assert(!nestIdle(HomeView::Music, false));
  {
    HomeReadSchedule weather;
    constexpr uint32_t start = UINT32_MAX - 99;
    assert(weather.due(0, HomeView::Ambient));
    weather.complete(start, true, 900000);
    assert(weather.due(start + 900000, HomeView::Forecast));
    assert(!weather.due(start + 900000, HomeView::Ambient));
    assert(!weather.due(start + 1799999, HomeView::AmbientMusic));
    assert(weather.due(start + 1800000, HomeView::Ambient));
    uint32_t stamp = start;
    for (unsigned minutes : {30, 45, 60, 60}) {
      const auto next = stamp + minutes * 60000;
      assert(!weather.due(next - 1, HomeView::AmbientMusic));
      assert(weather.due(next, HomeView::Ambient));
      assert(weather.due(stamp + 900000, HomeView::Forecast));
      weather.complete(next, true, 900000, HomeView::AmbientMusic);
      stamp = next;
    }
    weather.resume();  // A Wi-Fi reconnect must preserve a successful read.
    assert(!weather.due(stamp + 1800000, HomeView::Ambient));
    weather.wake();  // Any foreground tab restarts AOD at 30 minutes.
    assert(weather.due(stamp + 1800000, HomeView::Ambient));
    weather.complete(0, false, 900000);
    assert(!weather.due(29999, HomeView::Ambient) && weather.due(30000, HomeView::Ambient));
    weather.complete(30000, true, 900000, HomeView::Ambient);
    assert(weather.due(1830000, HomeView::Ambient));
    HomeReadSchedule cold;
    cold.complete(0, true, 900000, HomeView::AmbientMusic);
    assert(!cold.due(1799999, HomeView::Ambient) && cold.due(1800000, HomeView::Ambient));
  }
  assert(pollMusic(HomeView::AmbientMusic) && !pollMusic(HomeView::Ambient));
  assert(pollClimate(HomeView::Ambient, false) && !pollClimate(HomeView::Ambient, true));
  assert(pollClimate(HomeView::AmbientMusic, false) && !pollClimate(HomeView::AmbientMusic, true));
  assert(pollClimate(HomeView::Forecast, true) && !pollClimate(HomeView::Music, false));
  assert(displayBrightness == 90 && uiAwakeSeconds() == 30);
  {
    auto& prefs = aod::settings;
    assert(!prefs.duration && prefs.brightness == 10 && prefs.content == 15);
    assert(prefs.choose(true,true,true,true) == aod::Countdown);
    assert(prefs.choose(false,true,true,true) == aod::Print);
    assert(prefs.choose(false,false,true,true) == aod::Work);
    assert(prefs.choose(false,false,false,true) == aod::Music);
    prefs = {2, 17, aod::contentBit(aod::Work)};
    assert(prefs.choose(true,true,true,true) == aod::Work);
    assert(prefs.choose(true,true,false,true) == aod::Clock);
    assert(!prefs.expired(299999, false) && prefs.expired(300000, false));
    assert(prefs.expired(15000, true));
    persistUserState();
    prefs = {};
    loadUserState();
    assert(prefs.duration == 2 && prefs.brightness == 17 && prefs.content == 2);
    prefs.duration = 4;
    assert(!prefs.expired(UINT32_MAX, false));
    prefs = {123, 0, -1};
    prefs.validate();
    assert(!prefs.duration && prefs.brightness == 10 && prefs.content == 15);
    persistUserState();
  }
  loadUserState();
  assert(uiAwakeSeconds() == 30);
  uiLoadAwakeSeconds(0);
  persistUserState();
  loadUserState();
  assert(uiAwakeSeconds() == 0);
  for (int percent : {10, 37, 100}) {
    displayBrightness = percent;
    persistUserState();
    displayBrightness = DefaultDisplayBrightness;
    loadUserState();
    assert(displayBrightness == percent);
  }
  g_work.meds[0].enabled = true;
  now = Day + 8 * 3600;
  for (int i = 0; i < 4; ++i) {
    assert(workTick1s(false) == 4 && !g_work.medEventMissed);
    assert(workMedSnooze(0, workLocalDay()));
    now += 600;
  }
  now += 30 * 60;
  assert(workTick1s(false) == 4 && g_work.medEventMissed);
  assert(workMedDismiss(0, workLocalDay()));
  g_work = {};
  workStart();
  ticks += 3599000;
  workAddGlass();
  ticks += 1000;
  workTick1s(false);
  assert(g_work.sinceWater == 1 && g_work.sitSec == 3600);
  workBeginBreak(300);
  ticks += 299000;
  workTick1s(false);
  assert(workBreakActive() && g_work.sitSec == 3600 && g_work.sinceWater == 1);
  ticks += 2400;
  workTick1s(false);
  assert(!workBreakActive() && g_work.sitSec == 3601 && g_work.sinceWater == 2);
  workBeginBreak(20);
  ticks += 20600;
  workTick1s(false);
  assert(g_work.sitSec == 3602 && g_work.sinceWater == 3);
  workPauseToggle();
  workBeginBreak(20); ticks += 22000; workTick1s(false);
  assert(g_work.paused && g_work.sitSec == 3602);
  workStop();
  g_work = {};
  g_work.medCount = 3;
  g_work.meds[0].enabled = true;
  workSetMedTime(0, 7 * 60 + 15);
  workStart();
  g_work.sitSec = 24;
  persistUserState();
  assert(storage.isKey("work_v1") && !storage.isKey("wk_sit"));
  g_work = {};
  loadUserState();
  assert(g_work.running && g_work.sitSec == 24 && g_work.medCount == 3);
  workSnoozeWater();
  workSnoozeMove();
  workSnoozeEye();
  g_work = {};
  loadUserState();
  assert(g_work.snoozeWaterAt == 624 && g_work.snoozeMoveAt == 624 && g_work.snoozeEyeAt == 624);
  assert(g_work.meds[0].enabled && g_work.meds[0].minute == 15 && !g_work.meds[1].enabled);
  now = Day + 7 * 3600 + 15 * 60;
  assert(workTick1s(false) == 4);
  assert(workMedTaken(0, workLocalDay()));
  workSetMedTime(0, 6 * 60);
  persistUserState();
  g_work = {};
  loadUserState();
  assert(g_work.meds[0].hour == 7 && g_work.meds[0].nextMinute == 360 && workTick1s(false) == 0);
  now = Day + 86400 + 6 * 3600;
  assert(workTick1s(false) == 4 && g_work.meds[0].hour == 6);
  workStop();
  Preferences::writable = false;
  persistUserState();
  Preferences::writable = true;
  persistUserState();
  loadUserState();
  assert(!g_work.running && g_work.sitSec == 0);

  Preferences::records.clear();
  storage.putInt("wk_sit", 33);
  storage.putBool("wk_run", true);
  storage.putInt("md0h", 10);
  storage.putBool("md1e", false);
  loadUserState();
  assert(g_work.sitSec == 33 && g_work.running && uiAwakeSeconds() == 0);
  assert(g_work.meds[0].enabled && g_work.meds[0].hour == 10 && !g_work.meds[1].enabled);

  now = Day;
  assert(storage.putInt("wk_wyd", workLocalDay()));
  assert(storage.putInt("wk_wtr", 3));
  loadUserState();
  assert(g_work.waterGlasses == 3 && g_work.pendingWaterGlasses == 0);
  now = 0;
  workAddGlass();
  persistUserState();
  g_work = {};
  loadUserState();
  assert(g_work.waterGlasses == 3 && g_work.pendingWaterGlasses == 1);
  now = Day + 86400 + 3600;
  workTick1s(false);
  assert(g_work.waterGlasses == 1 && g_work.pendingWaterGlasses == 0);
  persistUserState();
  g_work = {};
  loadUserState();
  workTick1s(false);
  assert(g_work.waterGlasses == 1 && g_work.pendingWaterGlasses == 0);
  now = 0;
  workAddGlass();
  now = Day + 86400 + 7200;
  workTick1s(false);
  assert(g_work.waterGlasses == 2 && g_work.pendingWaterGlasses == 0);

  const uint8_t damaged = 0;
  storage.putBytes("v2", &damaged, 1);
  deviceConfigBegin();
  assert(!deviceConfigReady() && storage.getBytesLength("v2") == 1);
  for (ThemeMode mode : {ThemeMode::Day, ThemeMode::Night, ThemeMode::Auto}) {
    displayTheme = mode;
    persistUserState();
    displayTheme = ThemeMode::Auto;
    loadUserState();
    assert(displayTheme == mode);
    assert(useNightTheme(Day + 10 * 3600) == (mode == ThemeMode::Night));
    assert(useNightTheme(Day + 23 * 3600) == (mode != ThemeMode::Day));
  }
  for (UiLanguage language : {UiLanguage::Vietnamese, UiLanguage::English}) {
    uiLanguage = language;
    persistUserState();
    uiLanguage = vietnamese() ? UiLanguage::English : UiLanguage::Vietnamese;
    loadUserState();
    assert(uiLanguage == language);
  }
  storage.putInt("ui_language", 99);
  loadUserState();
  assert(uiLanguage == UiLanguage::English);

  assert(forecastModel.load() == ForecastModel::IconGlobal);
  WeatherData cached;
  cached.ok = true;
  for (const auto model : {ForecastModel::Auto, ForecastModel::GfsGlobal, ForecastModel::IconGlobal}) {
    forecastModel.store(model);
    assert(weatherFresh(cached, 0) == (model == cached.model));
    persistUserState();
    forecastModel.store(ForecastModel::Auto);
    loadUserState();
    assert(forecastModel.load() == model);
  }
  storage.putInt("forecast_model", 99);
  loadUserState();
  assert(forecastModel.load() == ForecastModel::IconGlobal);

  assert(nightSleepSettings.enabled && nightSleepSettings.startMinute == 23 * 60 &&
         nightSleepSettings.endMinute == 7 * 60);
  nightSleepSettings = {false, 22 * 60, 6 * 60 + 30};
  persistUserState();
  nightSleepSettings = {};
  loadUserState();
  assert(!nightSleepSettings.enabled && nightSleepSettings.startMinute == 22 * 60 &&
         nightSleepSettings.endMinute == 6 * 60 + 30);

  // A third day can fire while both older occurrences remain actionable across reboot.
  g_work = {};
  g_work.medCount = 1;
  auto& daily = g_work.meds[0];
  daily.enabled = true;
  daily.hour = 23;
  daily.minute = 55;
  now = Day + 23 * 3600 + 55 * 60;
  int days[3];
  for (int i = 0; i < 3; ++i, now += 86400) {
    days[i] = workLocalDay();
    assert(workTick1s(false, {days[i], 0, carriedSlotZero}) == 4 && g_work.medEventDay == days[i]);
    assert(workMedSnooze(0, days[i]));
  }
  persistUserState(true);
  g_work = {};
  loadUserState();
  assert(daily.carried.size() == 2 && daily.firedYday == days[2]);
  assert(workMedTaken(0, days[1]) && workMedDismiss(0, days[0]));
  assert(daily.carried.empty() && daily.snoozeUntil && !daily.taken);

  PrinterIdlePowerPrompt retryPrompt;
  uint32_t offered = 0;
  for (uint32_t at = 0; at <= PrinterIdlePowerPrompt::IntervalMs; at += 60000)
    offered = retryPrompt.update(at, IdlePowerObservation::Idle, true);
  assert(offered);
  const auto cycleBeforeRetry = retryPrompt.cycle();
  retryPrompt.retry(offered);
  const auto retryId = retryPrompt.update(PrinterIdlePowerPrompt::IntervalMs + 1, IdlePowerObservation::Idle, true);
  assert(retryId && retryId != offered && retryPrompt.cycle() == cycleBeforeRetry);

  DevicePolling disconnectedSwitch;
  disconnectedSwitch.refreshForeground();
  for (int i = 0; i < 4; ++i) {
    assert(disconnectedSwitch.dueDevice(100, true) == i);
    disconnectedSwitch.recordResult(i, 100, i != 1);
    disconnectedSwitch.finishForeground(100, i);
  }
  assert(disconnectedSwitch.dueDevice(3100, true) == 0);
  disconnectedSwitch.finishForeground(3100, 0);
  assert(disconnectedSwitch.dueDevice(6100, true) == 2);
  disconnectedSwitch.refreshForeground();
  disconnectedSwitch.finishForeground(6100, 0);
  assert(disconnectedSwitch.dueDevice(6100, true) == 1);

  now = Day + 8 * 3600;
  g_work = {};
  auto& editedDose = g_work.meds[0];
  editedDose.hour = 8; editedDose.enabled = true;
  assert(workTick1s(false) == 4 && workMedSnooze(0, workLocalDay()));
  workSetMedTime(0, 9 * 60);
  assert(editedDose.snoozeUntil == now + 600 && editedDose.hour == 8 && editedDose.nextMinute == 540);
  now += 600;
  assert(workTick1s(false) == 4 && workMedTaken(0, workLocalDay()));
  now = Day + 86400 + 8 * 3600;
  assert(workTick1s(false) == 0 && editedDose.hour == 9);
  now += 3600;
  assert(workTick1s(false) == 4);
}
