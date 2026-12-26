// Desk Buddy â€” shared data models: weather, printer, Tuya, timer, sound.
// Device configuration is kept in the private configuration header.
#pragma once
#include <atomic>
#include <algorithm>
#include <vector>
#include "device_polling.h"
#include <Arduino.h>
#include <time.h>

// ---------- Weather (Open-Meteo, no key) ----------
enum class ForecastModel : uint8_t { Auto, IconGlobal, GfsGlobal };
inline std::atomic<ForecastModel> forecastModel{ForecastModel::IconGlobal};
inline ForecastModel parseForecastModel(int value) {
  if (value == static_cast<int>(ForecastModel::Auto)) return ForecastModel::Auto;
  if (value == static_cast<int>(ForecastModel::GfsGlobal)) return ForecastModel::GfsGlobal;
  return ForecastModel::IconGlobal;
}
constexpr uint32_t WeatherFreshMs = 45 * 60 * 1000;
constexpr uint32_t AirQualityFreshMs = 90 * 60 * 1000;
struct WeatherData {
  ForecastModel model = ForecastModel::IconGlobal;
  bool ok = false;
  float temp = 0, feels = 0, humidity = 0, precipProb = 0, wind = 0;
  int code = 0;
  char cond[28] = "--";
  char location[128] = "";
  // Next 24 hours in eight 3-hour bins, starting at the current hour.
  float hourlyTemp[8] = {NAN, NAN, NAN, NAN, NAN, NAN, NAN, NAN};
  int hourlyHour[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
  float hourlyPrecipMm[8] = {NAN, NAN, NAN, NAN, NAN, NAN, NAN, NAN};  // mm per 3-hour bin
  // Air quality (Open-Meteo air-quality API, no key): -1 = not available
  uint32_t aqiUpdatedMs = 0;
  int aqi = -1;                    // US AQI
  float pm25 = 0;
  char aqiText[24] = "--";
  // 7 days including today
  char dailyDay[7][4]{};
  int utcOffsetSeconds = 0;
  int dailyDate[7]{};  // Local calendar date, YYYYMMDD, zero for a missing day.
  float dailyMax[7]{}, dailyMin[7]{};
  int dailyCode[7] = {-1, -1, -1, -1, -1, -1, -1};
  uint32_t updatedMs = 0;
};
inline int forecastDate(const tm& local) {
  return (local.tm_year + 1900) * 10000 + (local.tm_mon + 1) * 100 + local.tm_mday;
}
inline bool weatherFresh(const WeatherData& data, uint32_t now, uint32_t lifetime = WeatherFreshMs) {
  return data.ok && data.model == forecastModel.load() && now - data.updatedMs < lifetime;
}
inline bool airQualityFresh(const WeatherData& data, uint32_t now) {
  return data.aqi >= 0 && now - data.aqiUpdatedMs < AirQualityFreshMs;
}
const char* wmoText(int code);
const char* wmoIcon(int code);  // short ASCII glyph, LVGL-safe (no emoji font)
// Numeric diagnostics travel in the worker's result queue, never in NVS.
struct ClimateReport {
  int http = 0, tls = 0, json = 0, heap = 0, block = 0;
};
bool fetchWeather(WeatherData &out, ClimateReport& report);
bool fetchAirQuality(WeatherData &out, ClimateReport& report);
void setWeatherLocation(WeatherData& out);

struct PurifierData {
  uint32_t sampledMs = 0;
  bool configured = false, sampled = false, online = false;
  char name[32] = "Purifier 4";
  int on = -1, mode = -1, pm25 = -1, humidity = -1, filter = -1;
  float temperature = NAN;
};
bool purifierConfigured();
bool fetchPurifier(PurifierData& out);
bool setPurifierPower(bool on);

// ---------- Printer (Moonraker, LAN) ----------
constexpr uint32_t PrinterFreshMs = 15000;
enum class PrinterIssue : uint8_t { None, NotConfigured, Unauthorized, PowerOff };
struct PrinterData {
  uint32_t session = 0;  // local generation; zero means no identified active job
  bool cancelReady = false;
  bool ok = false;
  bool klippyReady = false;
  bool jobActive = false;
  bool powerOffSafe = false;
  bool completionPending = false;  // File ended but the printer still reports motion.
  PrinterIssue issue = PrinterIssue::None;
  bool error = false;
  char state[24] = "unknown";
  char phase[24] = "";
  char filename[72] = "--";
  float progress = -1;             // display_status.progress, 0..1, -1 = unknown
  float fileProgress = -1;         // virtual_sdcard.progress
  float nozzle = -999, nozzleTarget = -999, nozzlePower = 0;
  float bed = -999, bedTarget = -999, bedPower = 0;
  float fan = -1;                  // 0..1
  float z = -1;
  float estTime = -1, modelGrams = -1;
  float totalDuration = -1, printDuration = -1;  // print_stats (s), negative when unavailable
  float filamentUsedMm = 0;        // print_stats.filament_used (mm)
  int curLayer = -1, totalLayer = -1;
  char message[88] = "";
  uint32_t updatedMs = 0;
};
inline bool printerSampleFresh(const PrinterData& printer, uint32_t now) {
  return printer.ok && now - printer.updatedMs < PrinterFreshMs;
}
// Post-print motion may report a phase (e.g. Busy) after the file has ended.
// Only a fresh active job supersedes a queued or visible completion notice.
inline bool printerSupersedesCompletion(const PrinterData& printer, uint32_t now) {
  return printerSampleFresh(printer, now) && printer.jobActive;
}
struct PrinterFile {
  String path;
  uint32_t size = 0;
  double eventTime = -1;
};
struct PrinterJobId {
  char id[32] = {};
  double start = 0;
};
enum class PrinterRead { Regular, BeforeSleep, BeforePowerOff };
bool fetchPrinter(PrinterData &out, PrinterFile& file, PrinterRead kind = PrinterRead::Regular);
bool printerConfigured();
bool fetchHistoryJob(const String& path, PrinterJobId& out, bool cancelled);
inline bool fetchActiveJobId(const String& path, PrinterJobId& out) {
  return fetchHistoryJob(path, out, false);
}
enum class PrinterMetadataStep { Lookup, Tail };
bool fetchPrinterMetadata(const String& path, PrinterData& out, PrinterMetadataStep step);
int printerPost(const char* path);  // HTTP status, or zero if no request could be made

// ---------- Tuya LAN v3.5 (LynkTuyaLocal) ----------
// DPS map â€” see config.h.example / docs/TUYA.md. Bulb DPS 20 is the
// switch (not DPS 1 like the switches/plug). Plug power DPS are scaled:
//   18 cur_current = mA, 19 cur_power /10 = W,
//   20 cur_voltage /10 = V  (snapshot: 965 -> 96.5 W, 2309 -> 230.9 V).
// Each 5% interval spans seven LVGL positions. Around 15% these read
// 15, 15, 16, 17, 18, 19, 20, 20. Center the knob on exact multiples of 5.
constexpr int brightnessPosition(int percent) {
  return (percent / 5) * 7 + (percent % 5 == 0 ? 0 : percent % 5 + 1);
}
constexpr int brightnessPercent(int position) {
  return (position / 7) * 5 + (position % 7 == 0 ? 0 : position % 7 - 1);
}
inline int bulbBrightnessPercent(int dps) {
  // Round the inverse of DPS 22 (10..1000) so e.g. 5% -> 59 -> 5%.
  return ((constrain(dps, 10, 1000) - 10) * 100 + 495) / 990;
}
struct BulbState {
  bool on = false;
  int bright = 0, temp = 0;
  char mode[12] = "", hsv[13] = "";
  bool ok = false;
  int countdownSeconds = -1;  // Negative when the bulb does not report a countdown.
  uint32_t sampledMs = 0;
};
struct SwitchState { bool on=false; bool ok=false; uint32_t sampledMs=0; };
constexpr uint32_t PlugDisplayFreshMs = 20000;
// The idle reminder uses only relay state. Watt/amp displays still require a 20 s sample.
constexpr uint32_t PlugIdleFreshMs = BackgroundPlugIntervalMs + 15000;
struct PlugState {
  bool on = false, ok = false;
  float watts = -1, amps = -1;   // negative when the corresponding DPS is unavailable
  uint32_t sampledMs = 0;
};
inline bool plugSampleFresh(const PlugState& plug, uint32_t now, uint32_t maxAge) {
  return plug.ok && now - plug.sampledMs < maxAge;
}
void tuyaBegin();
bool tuyaPlugConfigured();
bool tuyaGetBulb(BulbState &s);
bool tuyaSetBulb(bool on);
bool tuyaSetBulbOffTimer(int seconds);  // 0 cancels the timer.
bool tuyaSetBulbBright(int pct);       // 0..100 -> DPS 22, 10..1000
bool tuyaSetBulbTemp(int pct);         // 0..100 warm..cool -> DPS 23, 0..1000
bool tuyaSetBulbWhite(int tempPct);  // DPS 21=white + DPS 23 temp
bool tuyaSetBulbColour(int h, int s, int v);  // DPS 21=colour, 24=12-hex HSV "hhhhssssvvvv"
bool tuyaGetSwitch(int idx, SwitchState &s);  // 0=Terrarium, 1=Fish Tank
bool tuyaSetSwitch(int idx, bool on);
bool tuyaGetPlug(PlugState &s);
bool tuyaSetPlug(bool on);

// ---------- Timer: countdown + alarms + stopwatch ----------
struct TimerMgr {
  // countdown
  long cdTotalSec = 0, cdLeftSec = 0;
  bool cdRunning = false, cdDone = false, cdPaused = false;
  unsigned long cdLastTickMs = 0;
  // stopwatch
  bool swRunning = false;
  unsigned long swStartMs = 0, swAccumMs = 0;
  // alarms (2 slots, stored in NVS by main.cpp)
  struct Alarm { int hour=7, minute=0; bool enabled=false; char label[12]="Alarm"; int firedDay=-1; };
  Alarm alarms[2];
  bool blocksDeepSleep() const { return cdRunning || cdDone || swRunning; }
  void tick(unsigned long nowMs);  // call every loop; sets cdDone on expiry
  void cdStart(long sec);
  void cdStop();
  long swElapsedMs(unsigned long nowMs) const;
};
extern TimerMgr g_timer;
constexpr time_t ClockValidSince = 1700000000;
bool clockReady();
int dueAlarm(bool& missed, int& day);
void alarmScheduleChanged(int slot, bool timeChanged = false);

// ---------- Work session + medication ----------
#define WORK_MOVE_EVERY_SEC 1800   // 30 min sitting -> 5-min walk break
#define WORK_WATER_EVERY_SEC 3600  // 60 min sitting -> 1 glass (250 ml)
#define WORK_EYE_EVERY_SEC 1200    // 20 min screen -> look far 20 s
#define WORK_WATER_GOAL 8          // glasses per day
#define WORK_WATER_MAX 99
#define WORK_SNOOZE_SEC 600        // snooze a reminder for 10 min
#define WORK_MED_MAX 4             // up to 4 doses per day
struct CarriedDose {
  int64_t until = 0;
  int32_t day = -1, minute = 0;
  bool operator==(const CarriedDose& other) const {
    return until == other.until && day == other.day && minute == other.minute;
  }
};
struct MedDose {
  std::vector<CarriedDose> carried;
  auto carriedOn(int day) {
    return std::find_if(carried.begin(), carried.end(), [day](const CarriedDose& d) { return d.day == day; });
  }
  auto carriedOn(int day) const {
    return std::find_if(carried.begin(), carried.end(), [day](const CarriedDose& d) { return d.day == day; });
  }
  int hour=8, minute=0;
  bool enabled=false;
  int firedYday=-1, dismissedDay=-1;
  bool taken=false;
  int nextMinute=-1;  // New schedule waiting for the acknowledged day to end.
  time_t snoozeUntil=0;
};
struct WorkMgr {
  // work session (manual Start/Stop; sitSec survives reboot via NVS)
  bool running=false, paused=false;
  long sitSec=0;                 // seconds sat this session
  long sinceWater=0, sinceMove=0, sinceEye=0;  // seconds since last fire
  long snoozeWaterAt=-1, snoozeMoveAt=-1, snoozeEyeAt=-1;  // sitSec values; -1 = none
  int medEventSlot=-1;           // slot of the med reminder being shown
  int medEventDay=-1;
  bool medEventMissed=false;
  // water counter (per calendar day)
  int waterGlasses=0, waterYday=-1, pendingWaterGlasses=0;
  // medication: user picks count (1..4) + time per dose, on this device
  int medCount=2;
  MedDose meds[WORK_MED_MAX];
};
extern WorkMgr g_work;
struct PendingMedicine {
  int day = -1;
  uint8_t slots = 0;
  bool (*carriedVisible)(int slot, int day) = nullptr;
};
int workLocalDay();
// Called approximately once a second from the UI loop. Timers use elapsed
// monotonic time and keep counting while a reminder overlay is visible.
// Returns 0 none, 1 water, 2 move, 3 eye, 4 medication.
int workTick1s(bool overlayBusy, PendingMedicine pendingDoses = {});
bool workBreakActive();
void workBeginBreak(uint32_t seconds);
void workSetRemainingBreak(uint32_t ms);
void workStart();                 // Start session (resets sit timers)
void workStop();                  // End session (resets sit timers)
void workPauseToggle();           // Pause / resume sitting timer
void workAddGlass();              // +1 glass of water (today)
void workSnoozeWater();           // water reminder again in 10 min
void workSnoozeMove();            // move reminder again in 10 min
void workSnoozeEye();             // eye reminder again in 10 min

bool workMedTaken(int slot, int day);
bool workMedDismiss(int slot, int day);
bool workMedSnooze(int slot, int day);
void workSetMedCount(int n);      // 1..4 doses per day
void workSetMedTime(int slot, int minuteOfDay);

// ---------- Sound: CYD speaker, GPIO 26 ----------
bool soundBegin();
bool soundEnabled();
unsigned soundVolume();
void soundCycleVolume();
void soundTick();  // dispatch pending cues and re-arm repeating alerts
enum class SoundSample { Touch, Routine, Medicine, Alarm, PrintDone, PrintError, Popup, Count };
void soundPreview(SoundSample sample);
void soundStopPreview();
SoundSample soundPreviewPlaying();
void beepTouch();
void beepMenuOpen();
void beepPopup(bool printer = false);
void alarmLoopStart();  // repeat the alarm pattern until the reminder is dismissed
bool soundReminderRepeating();
void soundStopReminder();  // dismiss the current dialog's sound, including one-shot cues
void soundMutePrinter();
void printerErrorLoopStart();
bool printerQuietHours(time_t now);
enum class ThemeMode { Auto, Day, Night };
inline ThemeMode displayTheme = ThemeMode::Auto;
constexpr int DefaultDisplayBrightness = 90;
inline int displayBrightness = DefaultDisplayBrightness;
constexpr bool nightWeatherAt(int hour) { return hour < 5 || hour >= 18; }

inline bool useNightTheme(time_t now) {
  if (displayTheme != ThemeMode::Auto) return displayTheme == ThemeMode::Night;
  struct tm local{};
  return now < ClockValidSince || !localtime_r(&now, &local) || nightWeatherAt(local.tm_hour);
}

void workReminderLoopStart();  // water, movement and eye breaks
void beepPrintComplete();
void medicineReminderStart(bool missed);
