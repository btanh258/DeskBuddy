// Desk Buddy — data layer: weather, printer, Tuya, timer, sound.
#include "data.h"
#include "config.h"
#include <esp_arduino_version.h>
#include <ArduinoJson.h>
#include <WiFiClientSecure.h>
#include <time.h>
#define LYNKTUYA_DEBUG 0
#include <LynkTuya.h>

TimerMgr g_timer;

// ---------------- WMO weather codes (Vietnamese, for the Home tile) ----------------
const char* wmoText(int c) {
  if (c == 0) return "Clear sky";
  if (c == 1) return "Mostly clear";
  if (c == 2) return "Partly cloudy";
  if (c == 3) return "Overcast";
  if (c == 45 || c == 48) return "Fog";
  if (c >= 51 && c <= 57) return "Drizzle";
  if (c >= 61 && c <= 67) return "Rain";
  if (c >= 71 && c <= 77) return "Snow";
  if (c >= 80 && c <= 82) return "Showers";
  if (c >= 85 && c <= 86) return "Snow showers";
  if (c == 95) return "Thunderstorm";
  if (c >= 96) return "Storm + hail";
  return "Unknown";
}
const char* wmoIcon(int c) {
  if (c == 0 || c == 1) return "SUN";
  if (c == 2) return "SUN/CLD";
  if (c == 3) return "CLD";
  if (c == 45 || c == 48) return "FOG";
  if ((c >= 51 && c <= 67) || (c >= 80 && c <= 82)) return "RAIN";
  if (c >= 71 && c <= 86) return "SNOW";
  if (c >= 95) return "STORM";
  return "CLD";
}

// ---------------- Weather ----------------
bool fetchWeather(WeatherData &out) {
  WiFiClientSecure client;
  client.setInsecure();  // public weather API, no secret in the request
  HTTPClient http;
  String url = String("https://api.open-meteo.com/v1/forecast?latitude=") +
    String(WEATHER_LAT, 3) + "&longitude=" + String(WEATHER_LON, 3) +
    "&current=temperature_2m,relative_humidity_2m,apparent_temperature,"
    "precipitation_probability,weather_code,wind_speed_10m"
    "&hourly=temperature_2m,weather_code,precipitation_probability,precipitation"
    "&daily=weather_code,temperature_2m_max,temperature_2m_min,"
    "precipitation_probability_max,sunrise,sunset"
    "&timezone=Asia%2FHo_Chi_Minh&forecast_days=8";
  if (!http.begin(client, url)) return false;
  http.setTimeout(8000);
  int code = http.GET();
  if (code != 200) { http.end(); return false; }
  String payload = http.getString();
  http.end();

  JsonDocument filter;
  filter["current"]["temperature_2m"] = true;
  filter["current"]["relative_humidity_2m"] = true;
  filter["current"]["apparent_temperature"] = true;
  filter["current"]["precipitation_probability"] = true;
  filter["current"]["weather_code"] = true;
  filter["current"]["wind_speed_10m"] = true;
  filter["hourly"]["temperature_2m"] = true;
  filter["hourly"]["weather_code"] = true;
  filter["hourly"]["precipitation"] = true;
  filter["daily"]["weather_code"] = true;
  filter["daily"]["temperature_2m_max"] = true;
  filter["daily"]["temperature_2m_min"] = true;
  filter["daily"]["precipitation_probability_max"] = true;
  filter["daily"]["sunrise"] = true;
  filter["daily"]["sunset"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, payload, DeserializationOption::Filter(filter))) return false;

  auto cur = doc["current"];
  out.temp = cur["temperature_2m"] | 0.0f;
  out.feels = cur["apparent_temperature"] | out.temp;
  out.humidity = cur["relative_humidity_2m"] | 0.0f;
  out.precipProb = cur["precipitation_probability"] | 0.0f;
  out.wind = cur["wind_speed_10m"] | 0.0f;
  out.code = cur["weather_code"] | 0;
  strncpy(out.cond, wmoText(out.code), sizeof(out.cond) - 1);
  strncpy(out.location, WEATHER_LOCATION, sizeof(out.location) - 1);

  // Hourly: index = current local hour (hourly starts 00:00 today)
  time_t now = time(nullptr);
  struct tm tmv; localtime_r(&now, &tmv);
  int h0 = tmv.tm_hour;
  auto hr = doc["hourly"]["temperature_2m"];
  auto hc = doc["hourly"]["weather_code"];
  auto hp = doc["hourly"]["precipitation"];
  for (int i = 0; i < 8; i++) {
    int idx = h0 + i;
    out.hourlyHour[i] = (h0 + i) % 24;
    out.hourlyTemp[i] = hr[idx] | 0.0f;
    out.hourlyCode[i] = hc[idx] | 0;
    out.hourlyPrecipMm[i] = hp[idx] | 0.0f;
  }
  // Daily: day names from today + offset
  static const char* DAYS[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  auto dc = doc["daily"]["weather_code"];
  auto dmax = doc["daily"]["temperature_2m_max"];
  auto dmin = doc["daily"]["temperature_2m_min"];
  auto dprec = doc["daily"]["precipitation_probability_max"];
  auto sunr = doc["daily"]["sunrise"];
  auto suns = doc["daily"]["sunset"];
  for (int i = 0; i < 8; i++) {
    strncpy(out.dailyDay[i], DAYS[(tmv.tm_wday + i) % 7], 3);
    out.dailyCode[i] = dc[i] | 0;
    out.dailyMax[i] = dmax[i] | 0.0f;
    out.dailyMin[i] = dmin[i] | 0.0f;
    out.dailyPrecip[i] = dprec[i] | 0;
  }
  // sunrise/sunset are "2026-11-26T05:48" — take HH:MM
  const char* sr = sunr[0] | "";
  const char* ss = suns[0] | "";
  if (strlen(sr) >= 16) { out.sunrise[0] = sr[11]; out.sunrise[1] = sr[12]; out.sunrise[2] = ':'; out.sunrise[3] = sr[14]; out.sunrise[4] = sr[15]; out.sunrise[5] = 0; }
  if (strlen(ss) >= 16) { out.sunset[0] = ss[11]; out.sunset[1] = ss[12]; out.sunset[2] = ':'; out.sunset[3] = ss[14]; out.sunset[4] = ss[15]; out.sunset[5] = 0; }
  out.ok = true;
  out.updatedMs = millis();
  // Air quality (separate Open-Meteo API, no key). Failure is tolerated:
  // the Home tile shows "--" instead of an AQI card value.
  {
    WiFiClientSecure aq;
    aq.setInsecure();
    HTTPClient h;
    String aurl = String("https://air-quality-api.open-meteo.com/v1/air-quality?latitude=") +
      String(WEATHER_LAT, 3) + "&longitude=" + String(WEATHER_LON, 3) +
      "&current=us_aqi,pm2_5";
    if (h.begin(aq, aurl)) {
      h.setTimeout(8000);
      if (h.GET() == 200) {
        JsonDocument adoc;
        if (!deserializeJson(adoc, h.getString())) {
          out.aqi = adoc["current"]["us_aqi"] | -1;
          out.pm25 = adoc["current"]["pm2_5"] | 0.0f;
          const char* t = out.aqi < 0 ? "--"
            : out.aqi <= 50 ? "Good"
            : out.aqi <= 100 ? "Moderate"
            : out.aqi <= 150 ? "Sensitive"  // v0.3.21: was "Poor (sensitive)", too wide for the 100px AQI card
            : out.aqi <= 200 ? "Unhealthy"
            : out.aqi <= 300 ? "Very unhealthy" : "Hazardous";
          strncpy(out.aqiText, t, sizeof(out.aqiText) - 1);
        }
      }
      h.end();
    }
  }
  return true;
}

// ---------------- Printer (Moonraker) ----------------
static String printerBase() {
  return String("http://") + PRINTER_HOST + ":" + String(PRINTER_PORT);
}
bool fetchPrinter(PrinterData &out) {
  HTTPClient http;
  String url = printerBase() +
    "/printer/objects/query?print_stats&virtual_sdcard&display_status"
    "&gcode_move&toolhead&extruder&heater_bed&fan&motion_report&idle_timeout";
  if (!http.begin(url)) return false;
  http.setTimeout(5000);
  int code = http.GET();
  if (code != 200) { http.end(); return false; }
  String payload = http.getString();
  http.end();
  JsonDocument doc;
  if (deserializeJson(doc, payload)) return false;
  auto st = doc["result"]["status"];
  if (st.isNull()) return false;

  auto ps = st["print_stats"];
  const char* state = ps["state"] | "unknown";
  strncpy(out.state, state, sizeof(out.state) - 1);
  const char* fn = ps["filename"] | "";
  strncpy(out.filename, fn, sizeof(out.filename) - 1);
  out.totalDuration = ps["total_duration"] | 0.0f;
  out.printDuration = ps["print_duration"] | 0.0f;
  out.filamentUsedMm = ps["filament_used"] | 0.0f;
  // info.total_layer / current_layer may be null (user's sample) — keep -1
  if (!ps["info"]["total_layer"].isNull()) out.totalLayer = ps["info"]["total_layer"];
  if (!ps["info"]["current_layer"].isNull()) out.curLayer = ps["info"]["current_layer"];
  const char* msg = ps["message"] | "";
  strncpy(out.message, msg, sizeof(out.message) - 1);

  auto ds = st["display_status"];
  out.progress = ds["progress"].isNull() ? -1.0f : (float)ds["progress"];
  auto vs = st["virtual_sdcard"];
  out.fileProgress = vs["progress"].isNull() ? -1.0f : (float)vs["progress"];
  if (out.progress < 0) out.progress = out.fileProgress;

  auto ex = st["extruder"];
  out.nozzle = ex["temperature"] | -999.0f;
  out.nozzleTarget = ex["target"] | 0.0f;
  out.nozzlePower = ex["power"] | 0.0f;
  auto bed = st["heater_bed"];
  out.bed = bed["temperature"] | -999.0f;
  out.bedTarget = bed["target"] | 0.0f;
  out.bedPower = bed["power"] | 0.0f;
  auto fan = st["fan"];
  out.fan = fan["speed"].isNull() ? -1.0f : (float)fan["speed"];
  auto gm = st["gcode_move"];
  // gcode_position is [x, y, z, e]
  out.z = gm["gcode_position"][2].isNull() ? -1.0f : (float)gm["gcode_position"][2];
  auto th = st["toolhead"];
  out.printTime = th["print_time"] | 0.0f;
  out.estTime = th["estimated_print_time"] | 0.0f;
  out.ok = true;
  out.klippyReady = true;
  out.updatedMs = millis();
  return true;
}
bool printerPost(const char* path) {
  HTTPClient http;
  if (!http.begin(printerBase() + path)) return false;
  http.setTimeout(5000);
  int code = http.POST("");
  http.end();
  return code == 200 || code == 201 || code == 204;
}

// ---------------- Tuya ----------------
static bool keyIsPlaceholder(const char* k) {
  return !k || strlen(k) != 16 || strncmp(k, "YOUR_", 5) == 0;
}
static LynkTuyaDevice<TUYA_V35>* bulbDev = nullptr;
static LynkTuyaDevice<TUYA_V35>* swDev[2] = {nullptr, nullptr};
static LynkTuyaDevice<TUYA_V35>* plugDev = nullptr;

static LynkTuyaDevice<TUYA_V35>* makeDev(const char* ip, const char* key) {
  if (keyIsPlaceholder(key)) return nullptr;
  IPAddress a; if (!a.fromString(ip)) return nullptr;
  auto* d = new LynkTuyaDevice<TUYA_V35>(a, key);
  d->setTimeout(4000);
  return d;
}
void tuyaBegin() {
  bulbDev = makeDev(TUYA_BULB_IP, TUYA_BULB_KEY);
  swDev[0] = makeDev(TUYA_TERRARIUM_IP, TUYA_TERRARIUM_KEY);
  swDev[1] = makeDev(TUYA_FISHTANK_IP, TUYA_FISHTANK_KEY);
  plugDev = makeDev(TUYA_PLUG_IP, TUYA_PLUG_KEY);
}
bool tuyaGetBulb(BulbState &s) {
  if (!bulbDev) return false;
  String j; if (!bulbDev->getStatus(j)) return false;
  JsonDocument doc; if (deserializeJson(doc, j)) return false;
  auto dps = doc["dps"];
  s.on = dps["20"] | false;
  s.mode = String((const char*)(dps["21"] | "white"));
  s.bright = dps["22"] | 0;
  s.temp = dps["23"] | 0;
  s.ok = true; return true;
}
bool tuyaSetBulb(bool on) {
  if (!bulbDev) return false;
  return bulbDev->turn(on, true, "20");  // bulb switch is DPS 20, not 1
}
bool tuyaSetBulbBright(int pct) {
  if (!bulbDev) return false;
  int v = constrain(map(pct, 0, 100, 10, 1000), 10, 1000);
  return bulbDev->setDps("22", v);
}
bool tuyaSetBulbTemp(int pct) {
  if (!bulbDev) return false;
  int v = constrain(map(pct, 0, 100, 0, 1000), 0, 1000);
  return bulbDev->setDps("23", v);
}
bool tuyaSetBulbWhite(int tempPct) {
  if (!bulbDev) return false;
  if (!bulbDev->setDps("21", "white")) return false;
  return tuyaSetBulbTemp(tempPct);
}
bool tuyaSetBulbColour(int h, int s, int v) {
  if (!bulbDev) return false;
  if (!bulbDev->setDps("21", "colour")) return false;
  char buf[64];
  snprintf(buf, sizeof(buf), "{\"h\":%d,\"s\":%d,\"v\":%d}",
           constrain(h, 0, 360), constrain(s, 0, 1000), constrain(v, 0, 1000));
  return bulbDev->setDps("24", buf);
}
bool tuyaGetSwitch(int idx, SwitchState &s) {
  if (idx < 0 || idx > 1 || !swDev[idx]) return false;
  bool on = false;
  if (!swDev[idx]->getRelayState(on, "1")) return false;
  s.on = on; s.ok = true; return true;
}
bool tuyaSetSwitch(int idx, bool on) {
  if (idx < 0 || idx > 1 || !swDev[idx]) return false;
  return swDev[idx]->turn(on, true, "1");
}
bool tuyaGetPlug(PlugState &s) {
  if (!plugDev) return false;
  String j; if (!plugDev->getStatus(j)) return false;
  JsonDocument doc; if (deserializeJson(doc, j)) return false;
  auto dps = doc["dps"];
  s.on = dps["1"] | false;
  s.kwh = (dps["17"] | 0) / 1000.0f;
  s.amps = (dps["18"] | 0) / 1000.0f;
  s.watts = (dps["19"] | 0) / 10.0f;
  s.volts = (dps["20"] | 0) / 10.0f;
  s.ok = true; return true;
}
bool tuyaSetPlug(bool on) {
  if (!plugDev) return false;
  return plugDev->turn(on, true, "1");
}

// ---------------- Timer ----------------
void TimerMgr::tick(unsigned long nowMs) {
  if (cdRunning && cdLeftSec > 0) {
    if (nowMs - cdLastTickMs >= 1000) {
      cdLastTickMs = nowMs;
      cdLeftSec--;
      if (cdLeftSec <= 0) { cdRunning = false; cdDone = true; }
    }
  }
}
void TimerMgr::cdStart(long sec) {
  cdTotalSec = sec; cdLeftSec = sec; cdRunning = true; cdDone = false;
  cdLastTickMs = millis();
}
void TimerMgr::cdStop() { cdRunning = false; cdLeftSec = 0; cdDone = false; }
long TimerMgr::swElapsedMs(unsigned long nowMs) const {
  return (long)(swAccumMs + (swRunning ? (nowMs - swStartMs) : 0));
}
bool alarmDueNow(int &slot) {
  time_t now = time(nullptr);
  struct tm tmv; if (!localtime_r(&now, &tmv)) return false;
  // Fire once per minute: only in the first 2 seconds of the minute
  if (tmv.tm_sec > 2) return false;
  for (int i = 0; i < 2; i++) {
    auto &a = g_timer.alarms[i];
    if (a.enabled && a.hour == tmv.tm_hour && a.minute == tmv.tm_min) {
      slot = i; return true;
    }
  }
  return false;
}

WorkMgr g_work;

static int todayYday() {
  time_t now = time(nullptr);
  struct tm tmv; if (!localtime_r(&now, &tmv)) return -1;
  return tmv.tm_yday;
}
static void workResetSitTimers() {
  g_work.sinceWater = g_work.sinceMove = g_work.sinceEye = 0;
  g_work.snoozeWaterAt = g_work.snoozeMoveAt = -1;
}
void workStart() {
  g_work.running = true; g_work.paused = false;
  g_work.sitSec = 0; workResetSitTimers();
}
void workStop() {
  g_work.running = false; g_work.paused = false;
  g_work.sitSec = 0; workResetSitTimers();
}
void workPauseToggle() {
  if (!g_work.running) return;
  g_work.paused = !g_work.paused;
}
void workAddGlass() {
  int yd = todayYday();
  if (g_work.waterYday != yd) { g_work.waterYday = yd; g_work.waterGlasses = 0; }
  if (g_work.waterGlasses < 99) g_work.waterGlasses++;
}
void workSnoozeWater() { g_work.snoozeWaterAt = g_work.sitSec + WORK_SNOOZE_SEC; }
void workSnoozeMove() { g_work.snoozeMoveAt = g_work.sitSec + WORK_SNOOZE_SEC; }
void workMedTaken(int slot) {
  if (slot < 0 || slot >= WORK_MED_MAX) return;
  g_work.meds[slot].taken = true;
  g_work.snoozeMedUntil = 0; g_work.medEventSlot = -1;
}
void workMedSnooze(int slot) {
  if (slot < 0 || slot >= WORK_MED_MAX) return;
  g_work.snoozeMedUntil = time(nullptr) + WORK_SNOOZE_SEC;
  g_work.medEventSlot = slot;
}
void workSetMedCount(int n) {
  g_work.medCount = constrain(n, 1, WORK_MED_MAX);
}
void workBumpMedTime(int slot) {
  if (slot < 0 || slot >= WORK_MED_MAX) return;
  auto &m = g_work.meds[slot];
  m.minute += 10;
  if (m.minute >= 60) { m.minute -= 60; m.hour = (m.hour + 1) % 24; }
  m.firedYday = -1; m.taken = false;  // re-arm if the time was moved
}
int workTick1s(bool overlayBusy) {
  time_t now = time(nullptr);
  struct tm tmv; bool clockOk = localtime_r(&now, &tmv);
  int yd = clockOk ? tmv.tm_yday : -1;
  // New day: reset water counter + med taken flags (firedYday compares by date)
  if (yd >= 0 && g_work.waterYday != yd && g_work.waterYday != -1) {
    g_work.waterYday = yd; g_work.waterGlasses = 0;
  }
  if (g_work.waterYday == -1 && yd >= 0) g_work.waterYday = yd;
  for (int i = 0; i < WORK_MED_MAX; i++) {
    if (g_work.meds[i].firedYday != yd) g_work.meds[i].taken = false;
  }
  // Sitting timers advance only while the session runs and is not paused.
  if (g_work.running && !g_work.paused) {
    g_work.sitSec++;
    g_work.sinceWater++; g_work.sinceMove++; g_work.sinceEye++;
  }
  if (overlayBusy) return 0;
  // Medication: daily, independent of the work session. Fire within a
  // 30-min window after the dose time (catches up if an overlay was busy),
  // once per day per dose; snooze re-fires 10 min later until taken.
  if (clockOk && yd >= 0) {
    for (int i = 0; i < g_work.medCount; i++) {
      auto &m = g_work.meds[i];
      if (!m.enabled || m.taken) continue;
      int nowMin = tmv.tm_hour * 60 + tmv.tm_min;
      int doseMin = m.hour * 60 + m.minute;
      bool due = (m.firedYday != yd && nowMin >= doseMin && nowMin < doseMin + 30) ||
                 (m.firedYday == yd && g_work.snoozeMedUntil > 0 && now >= g_work.snoozeMedUntil);
      if (due) {
        m.firedYday = yd; g_work.snoozeMedUntil = 0; g_work.medEventSlot = i;
        return 4;
      }
    }
  }
  if (g_work.running && !g_work.paused) {
    // Priority: move > water > eye (eye is a quiet toast, no overlay).
    if (g_work.sinceMove >= WORK_MOVE_EVERY_SEC &&
        (g_work.snoozeMoveAt < 0 || g_work.sitSec >= g_work.snoozeMoveAt)) {
      g_work.sinceMove = 0; g_work.snoozeMoveAt = -1; return 2;
    }
    if (g_work.sinceWater >= WORK_WATER_EVERY_SEC &&
        (g_work.snoozeWaterAt < 0 || g_work.sitSec >= g_work.snoozeWaterAt)) {
      g_work.sinceWater = 0; g_work.snoozeWaterAt = -1; return 1;
    }
    if (g_work.sinceEye >= WORK_EYE_EVERY_SEC) {
      g_work.sinceEye = 0; return 3;
    }
  }
  return 0;
}

// ---------------- Sound ----------------
// Arduino core 3.x removed ledcSetup/ledcAttachPin (channel API);
// core 2.x used channels. Guard both so the code builds on either.
void soundBegin() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(PIN_SPEAKER, 2000, 8);
  ledcWriteTone(PIN_SPEAKER, 0);
#else
  ledcSetup(0, 2000, 8);
  ledcAttachPin(PIN_SPEAKER, 0);
  ledcWriteTone(0, 0);
#endif
}
void beep(int freqHz, int ms) {
#ifdef DESKBUDDY_WOKWI
  // Sim (v0.3.15): bit-bang a square wave on the speaker pin. The
  // Wokwi buzzer part responds to a plain GPIO square wave; the LEDC
  // tone did not make it sound in the sim (no chirp heard in v0.3.14).
  // Real board keeps the LEDC path below (unchanged).
  pinMode(PIN_SPEAKER, OUTPUT);
  long halfUs = 500000L / freqHz;
  long end = millis() + ms;
  while (millis() < end) {
    digitalWrite(PIN_SPEAKER, HIGH);
    delayMicroseconds(halfUs);
    digitalWrite(PIN_SPEAKER, LOW);
    delayMicroseconds(halfUs);
  }
#else
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWriteTone(PIN_SPEAKER, freqHz);
  delay(ms);
  ledcWriteTone(PIN_SPEAKER, 0);
#else
  ledcWriteTone(0, freqHz);
  delay(ms);
  ledcWriteTone(0, 0);
#endif
#endif
}
void beepTouch() { beep(1800, 30); }
void beepAlarm() {
  for (int i = 0; i < 3; i++) { beep(1320, 180); delay(120); beep(1760, 180); delay(120); }
}
void beepMed() {
  // Distinct from the alarm: two low-high pairs, so medicine is
  // recognisable without looking at the screen.
  for (int i = 0; i < 2; i++) { beep(880, 200); delay(100); beep(1174, 200); delay(200); }
}
