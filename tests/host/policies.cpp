#include "data.h"
#include "device_config.h"
#include "firmware_format.h"
#include "printer_power.h"
#include "printer_phase.h"
#include "cst_touch.h"
#include "daily_news.h"
#include "lunar_calendar.h"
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

unsigned long millis() { return 0; }
void uiLoadAwakeSeconds(int) {}
int uiAwakeSeconds() { return 0; }
time_t testTime(time_t* out) { if (out) *out = now; return now; }

bool testLocalTime(const time_t* value, tm* out) {
  const tm* converted = std::gmtime(value);
  if (converted) *out = *converted;
  return converted != nullptr;
}

int main() {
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
  assert(morningWake.wakeAt == morning && morningWake.endAt == morning);
  assert(resumeNightSleep(evening + 600, morningWake).wakeAt == morning);
  assert(!resumeNightSleep(morning, morningWake).wakeAt);
  assert(!inAlarmWakeWindow(morning - 120, morningWake));
  assert(planNightSleep(evening + 86400).wakeAt == morning + 86400);

  g_timer.alarms[0] = {6, 30, true, "Alarm 1", 126090};
  g_timer.alarms[1] = {5, 0, true, "Alarm 2", 126090};
  const auto alarmWake = planNightSleep(evening);
  assert(alarmWake.wakeAt == alarm - 60 && alarmWake.endAt == morning);
  assert(resumeNightSleep(evening + 600, alarmWake).wakeAt == alarmWake.wakeAt);
  assert(!resumeNightSleep(alarmWake.wakeAt, alarmWake).wakeAt);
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
  assert(!planNightSleep(evening).wakeAt && !resumeNightSleep(evening + 600, morningWake).wakeAt);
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

  constexpr time_t newsNow = 1796299200;  // 2026-12-03 12:00 UTC
  const NewsEdition edition{2026, 12, 3, UiLanguage::Vietnamese};
  DailyNewsList news{edition};
  NewsReadHistory readHistory;
  constexpr auto hearing = R"xml(<title>Jensen Huang điều trần</title>
      <pubDate>Thu, 03 Dec 2026 17:00:00 +0700</pubDate>
      <link>https://vnexpress.net/sample-1.html</link>
      <description><![CDATA[<a href="/"><img src="/img"></a>CEO Nvidia &amp; các nghị sĩ.]]></description>)xml";
  considerNewsItem(hearing, newsNow, news, readHistory, false);
  assert(news.count == 1 && news.articles[0].publishedAt == 1796292000);
  assert(strcmp(news.articles[0].summary, "CEO Nvidia & các nghị sĩ.") == 0);
  const auto firstId = news.articles[0].article;
  considerNewsItem(R"xml(<title>Warren Buffett qua đời</title>
      <pubDate>Wed, 02 Dec 2026 10:00:00 GMT</pubDate>
      <link>https://vnexpress.net/old.html</link>)xml", newsNow, news, readHistory, true);
  considerNewsItem(R"xml(<title>CEO Nvidia Jensen Huang trở lại</title>
      <pubDate>Thu, 03 Dec 2026 13:01:00 GMT</pubDate>
      <link>https://vnexpress.net/future.html</link>)xml", newsNow, news, readHistory, true);
  assert(news.count == 1);
  constexpr auto featuredNews = R"xml(<title>Tin nổi bật về nghiên cứu mới</title>
      <pubDate>Thu, 03 Dec 2026 08:00:00 GMT</pubDate>
      <link>https://vnexpress.net/featured.html</link>)xml";
  considerNewsItem(featuredNews, newsNow, news, readHistory, false);
  considerNewsItem(R"xml(<title>Hội đồng quản trị bổ nhiệm CEO mới</title>
      <pubDate>Thu, 03 Dec 2026 09:30:00 GMT</pubDate>
      <link>https://vnexpress.net/sample-5.html</link>)xml", newsNow, news, readHistory, false);
  considerNewsItem(R"xml(<title>Hội đồng quản trị bổ nhiệm CEO mới</title>
      <pubDate>Thu, 03 Dec 2026 09:30:00 GMT</pubDate>
      <link>https://vnexpress.net/sample-5.html?tracking=1</link>)xml", newsNow, news, readHistory, true);
  assert(news.count == 3 && strstr(news.articles[0].url, "sample-5.html"));
  const auto topId = news.articles[0].article;
  assert(news.nextUnread(readHistory, topId)->article == firstId);
  considerNewsItem(featuredNews, newsNow, news, readHistory, true);
  assert(news.count == 3);
  for (unsigned i = 0; i < 12; ++i) {
    char item[256];
    snprintf(item, sizeof(item), "<title>Science news</title>"
             "<pubDate>Thu, 03 Dec 2026 11:%02u:00 GMT</pubDate>"
             "<link>https://vnexpress.net/science-%u.html</link>", i, i);
    considerNewsItem(item, newsNow, news, readHistory, false);
  }
  assert(news.count == 10 && strstr(news.articles[2].url, "featured.html"));
  for (unsigned i = 0; i < news.count; ++i) {
    const auto* unread = news.nextUnread(readHistory);
    assert(unread == &news.articles[i]);
    readHistory.mark(edition, unread->article);
  }
  assert(readHistory.limitReached(edition) && !news.nextUnread(readHistory));
  const NewsEdition followingDay{2026, 12, 4, UiLanguage::Vietnamese};
  assert(!readHistory.contains(followingDay, topId) && !readHistory.limitReached(followingDay));
  loadUserState();
  newsReadHistory = readHistory;
  persistUserState();
  newsReadHistory = {};
  loadUserState();
  assert(newsReadHistory.limitReached(edition));
  assert(newsReadHistory.contains(edition, firstId) && newsReadHistory.contains(edition, topId));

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

  PrinterIdlePowerPrompt idlePrompt;
  const auto interval = PrinterIdlePowerPrompt::IntervalMs;
  const uint32_t idleStart = UINT32_MAX - 100;
  assert(idlePrompt.update(idleStart, true, true) == 0);
  assert(idlePrompt.update(idleStart + interval - 1, true, true) == 0);
  const uint32_t first = idlePrompt.update(idleStart + interval, true, true);
  assert(first && idlePrompt.update(idleStart + interval + 1, true, true) == first);
  const uint32_t replyAt = idleStart + interval + 60000;
  assert(idlePrompt.defer(first, replyAt));
  assert(!idlePrompt.defer(first, replyAt));
  assert(idlePrompt.update(replyAt + interval - 1, true, true) == 0);
  assert(idlePrompt.update(replyAt + interval, true, false) == 0);
  const uint32_t second = idlePrompt.update(replyAt + interval + 1, true, true);
  assert(second && second != first && !idlePrompt.defer(first, replyAt + interval + 1));
  assert(idlePrompt.update(replyAt + interval + 2, false, true) == 0);
  assert(!idlePrompt.defer(second, replyAt + interval + 2));
  assert(idlePrompt.update(replyAt + interval + 3, true, true) == 0);
  assert(idlePrompt.update(replyAt + interval * 2 + 2, true, true) == 0);
  assert(idlePrompt.update(replyAt + interval * 2 + 3, true, true) != 0);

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
  workMedDismiss(0);
  assert(!dose.taken && workTick1s(false) == 0);

  now = Day + 86400 + 8 * 3600;
  assert(workTick1s(false) == 4 && !g_work.medEventMissed);
  workMedSnooze(0);
  now += 599;
  assert(workTick1s(false) == 0);
  ++now;
  assert(workTick1s(false) == 4 && !g_work.medEventMissed);
  workMedTaken(0);
  assert(dose.taken && workTick1s(false) == 0);
  workSetMedTime(0, 9 * 60);
  now += 3600;
  assert(dose.hour == 8 && dose.nextMinute == 9 * 60 && dose.taken && workTick1s(false) == 0);
  now = Day + 2 * 86400 + 9 * 3600;
  assert(workTick1s(false) == 4 && dose.hour == 9 && dose.nextMinute == -1);
  workMedTaken(0);

  now = Day + 3 * 86400 + 23 * 3600 + 55 * 60;
  dose.hour = 23;
  dose.minute = 55;
  assert(workTick1s(false) == 4 && !g_work.medEventMissed);
  workMedSnooze(0);
  now += 600;
  assert(workTick1s(false) == 0 && dose.snoozeUntil == 0);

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
  assert(g_work.meds[0].enabled && g_work.meds[0].minute == 15 && !g_work.meds[1].enabled);
  now = Day + 7 * 3600 + 15 * 60;
  assert(workTick1s(false) == 4);
  workMedTaken(0);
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
  assert(g_work.sitSec == 33 && g_work.running);
  assert(g_work.meds[0].enabled && g_work.meds[0].hour == 10 && !g_work.meds[1].enabled);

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

  assert(nightSleepSettings.enabled && nightSleepSettings.startMinute == 23 * 60 &&
         nightSleepSettings.endMinute == 7 * 60);
  nightSleepSettings = {false, 22 * 60, 6 * 60 + 30};
  persistUserState();
  nightSleepSettings = {};
  loadUserState();
  assert(!nightSleepSettings.enabled && nightSleepSettings.startMinute == 22 * 60 &&
         nightSleepSettings.endMinute == 6 * 60 + 30);

}
