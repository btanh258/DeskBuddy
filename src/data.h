// Desk Buddy — shared data models: weather, printer, Tuya, timer, sound.
// No secrets here; values come from include/config.h (private, gitignored).
#pragma once
#include <Arduino.h>
#include <WiFiClient.h>
#include <HTTPClient.h>

// ---------- Weather (Open-Meteo, no key) ----------
struct WeatherData {
  bool ok = false;
  float temp = 0, feels = 0, humidity = 0, precipProb = 0, wind = 0;
  int code = 0;
  char cond[28] = "--";
  char location[32] = "Tan Phu, Dong Nai";
  // Next 8 hours, starting at the current hour
  float hourlyTemp[8] = {0};
  int hourlyHour[8] = {0};
  int hourlyCode[8] = {0};
  // 8 days incl. today
  char dailyDay[8][4] = {"", "", "", "", "", "", "", ""};
  float dailyMax[8] = {0}, dailyMin[8] = {0};
  int dailyCode[8] = {0};
  int dailyPrecip[8] = {0};
  char sunrise[6] = "--:--", sunset[6] = "--:--";
  unsigned long updatedMs = 0;
};
const char* wmoText(int code);
const char* wmoIcon(int code);  // short ASCII glyph, LVGL-safe (no emoji font)
bool fetchWeather(WeatherData &out);

// ---------- Printer (Moonraker, LAN) ----------
// Expanded query (one GET, all objects that exist on SPARKX i7):
//   print_stats, virtual_sdcard, display_status, gcode_move, toolhead,
//   extruder, heater_bed, fan, motion_report, idle_timeout
// Fields that a given file/config does not provide stay at their
// "unknown" sentinel and the UI shows "--" instead of a wrong number.
// print_stats.info.total_layer / current_layer are null in the user's
// sample (Support_Google...gcode) — UI must tolerate null.
struct PrinterData {
  bool ok = false;
  bool klippyReady = false;
  char state[16] = "unknown";      // printing | paused | complete | cancelled | standby
  char filename[72] = "--";
  float progress = -1;             // display_status.progress, 0..1, -1 = unknown
  float fileProgress = -1;         // virtual_sdcard.progress
  float nozzle = -999, nozzleTarget = 0, nozzlePower = 0;
  float bed = -999, bedTarget = 0, bedPower = 0;
  float fan = -1;                  // 0..1
  float z = -1;
  float printTime = 0, estTime = 0;  // toolhead.print_time / estimated_print_time (s)
  float totalDuration = 0, printDuration = 0;  // print_stats (s)
  float filamentUsedMm = 0;        // print_stats.filament_used (mm)
  int curLayer = -1, totalLayer = -1;
  char message[40] = "";
  unsigned long updatedMs = 0;
};
bool fetchPrinter(PrinterData &out);
bool printerPost(const char* path);  // POST /printer/print/pause|resume|cancel

// ---------- Tuya LAN v3.5 (LynkTuyaLocal) ----------
// DPS map — see config.h.example / docs/TUYA.md. Bulb DPS 20 is the
// switch (not DPS 1 like the switches/plug). Plug power DPS are scaled:
//   17 add_ele /1000 = kWh, 18 cur_current = mA, 19 cur_power /10 = W,
//   20 cur_voltage /10 = V  (snapshot: 965 -> 96.5 W, 2309 -> 230.9 V).
struct BulbState { bool on=false; int bright=0; int temp=0; String mode="white"; bool ok=false; };
struct SwitchState { bool on=false; bool ok=false; };
struct PlugState { bool on=false; float watts=0, volts=0, amps=0, kwh=0; bool ok=false; };
void tuyaBegin();
bool tuyaGetBulb(BulbState &s);
bool tuyaSetBulb(bool on);
bool tuyaSetBulbBright(int pct);       // 0..100 -> DPS 22, 10..1000
bool tuyaSetBulbTemp(int pct);         // 0..100 warm..cool -> DPS 23, 0..1000
bool tuyaSetBulbWhite(int tempPct);  // DPS 21=white + DPS 23 temp
bool tuyaSetBulbColour(int h, int s, int v);  // DPS 21=colour, 24={"h":..,"s":..,"v":..}
bool tuyaGetSwitch(int idx, SwitchState &s);  // 0=Terrarium, 1=Fish Tank
bool tuyaSetSwitch(int idx, bool on);
bool tuyaGetPlug(PlugState &s);
bool tuyaSetPlug(bool on);

// ---------- Timer: countdown + alarms + stopwatch ----------
struct TimerMgr {
  // countdown
  long cdTotalSec = 0, cdLeftSec = 0;
  bool cdRunning = false, cdDone = false;
  unsigned long cdLastTickMs = 0;
  // stopwatch
  bool swRunning = false;
  unsigned long swStartMs = 0, swAccumMs = 0;
  // alarms (2 slots, stored in NVS by main.cpp)
  struct Alarm { int hour=7, minute=0; bool enabled=false; char label[12]="Alarm"; };
  Alarm alarms[2];
  void tick(unsigned long nowMs);  // call every loop; sets cdDone on expiry
  void cdStart(long sec);
  void cdStop();
  long swElapsedMs(unsigned long nowMs) const;
};
extern TimerMgr g_timer;
bool alarmDueNow(int &slot);  // true once when an enabled alarm hits its minute

// ---------- Sound: CYD speaker, GPIO 26 ----------
void soundBegin();
void beep(int freqHz, int ms);
void beepTouch();
void beepAlarm();   // 3-note pattern for countdown / alarm / print-done
