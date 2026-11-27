// Desk Buddy v0.3.21 — main: WiFi, NTP, polling schedule, local + GitHub OTA.
// Hardware: JC2432W328C, ESP32-WROOM-32, 2.8" 240x320 ST7789, CST816 touch.
#if !__has_include("config.h")
#error "Copy include/config.h.example to include/config.h and fill in your values (see README)."
#endif
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <WebServer.h>
#include <Update.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <time.h>
#include "config.h"
#include "data.h"
#include "ui.h"

PrinterData g_printerCache;
static WeatherData g_weather;
static BulbState g_bulb;
static SwitchState g_sw[2];
static PlugState g_plug;
static WebServer server(80);
static Preferences prefs;
static String g_prevPrintState = "";
static unsigned long lastClock = 0, lastWeather = 0, lastPrinter = 0,
                     lastTuya = 0, lastAlarmSave = 0;
static int tuyaPollIdx = 0;

// ---------- Local web OTA: http://<ip>/  and  http://<ip>/update ----------
static void webSetup() {
  server.on("/", HTTP_GET, []() {
    String h = "<h1>DeskBuddy " + String(FW_VERSION) + "</h1><p>IP " +
      WiFi.localIP().toString() + "</p><p><a href='/update'>Firmware update</a></p>";
    server.send(200, "text/html", h);
  });
  server.on("/update", HTTP_GET, []() {
    server.send(200, "text/html",
      "<form method='POST' action='/update' enctype='multipart/form-data'>"
      "<input type='file' name='firmware'><input type='submit' value='Update'></form>");
  });
  server.on("/update", HTTP_POST, []() {
    server.send(200, "text/plain", Update.hasError() ? "Update FAILED" : "Update OK - rebooting");
    delay(500); ESP.restart();
  }, []() {
    HTTPUpload& up = server.upload();
    if (up.status == UPLOAD_FILE_START) Update.begin(UPDATE_SIZE_UNKNOWN);
    else if (up.status == UPLOAD_FILE_WRITE) Update.write(up.buf, up.currentSize);
    else if (up.status == UPLOAD_FILE_END) Update.end(true);
  });
  server.begin();
}

// ---------- GitHub OTA ----------
// Checks api.github.com for the latest release tag; if newer than
// FW_VERSION, downloads firmware.bin from that release and flashes it.
// Release workflow (.github/workflows/release.yml) uploads firmware.bin.
void otaCheckGithub() {
  if (String(GITHUB_OWNER).isEmpty() || String(GITHUB_REPO).isEmpty()) {
    uiSetStatus("GitHub OTA: set GITHUB_OWNER/REPO in config.h"); return;
  }
  uiSetStatus("GitHub OTA: checking...");
  WiFiClientSecure client; client.setInsecure();
  HTTPClient http;
  String api = String("https://api.github.com/repos/") + GITHUB_OWNER + "/" + GITHUB_REPO + "/releases/latest";
  if (!http.begin(client, api)) { uiSetStatus("GitHub OTA: begin failed"); return; }
  http.setTimeout(10000);
  http.addHeader("User-Agent", "DeskBuddy-ESP32");
  int code = http.GET();
  if (code != 200) { uiSetStatus(String("GitHub OTA: API ") + code); http.end(); return; }
  String payload = http.getString(); http.end();
  JsonDocument doc;
  if (deserializeJson(doc, payload)) { uiSetStatus("GitHub OTA: bad JSON"); return; }
  String tag = String((const char*)(doc["tag_name"] | ""));
  String ver = tag; if (ver.startsWith("v")) ver.remove(0, 1);
  uiSetStatus(String("Latest: ") + tag + "  (this: " + FW_VERSION + ")");
  if (ver.isEmpty() || ver == String(FW_VERSION)) return;  // up to date
  String url = String("https://github.com/") + GITHUB_OWNER + "/" + GITHUB_REPO +
               "/releases/latest/download/firmware.bin";
  uiSetStatus(String("Downloading ") + tag + " ...");
  WiFiClientSecure dl; dl.setInsecure();
  HTTPClient h2;
  if (!h2.begin(dl, url)) { uiSetStatus("GitHub OTA: download begin failed"); return; }
  h2.setTimeout(15000);
  int dc = h2.GET();
  if (dc != 200) { uiSetStatus(String("GitHub OTA: download ") + dc); h2.end(); return; }
  int total = h2.getSize();
  if (!Update.begin(total > 0 ? total : UPDATE_SIZE_UNKNOWN)) { uiSetStatus("OTA: Update.begin failed"); h2.end(); return; }
  WiFiClient* s = h2.getStreamPtr();
  uint8_t buf[1024]; int written = 0;
  while (h2.connected() && (total <= 0 || written < total)) {
    size_t avail = s->available();
    if (!avail) { delay(10); continue; }
    int n = s->readBytes(buf, min(avail, sizeof(buf)));
    if (n <= 0) break;
    if (Update.write(buf, n) != n) break;
    written += n;
  }
  h2.end();
  if (!Update.end(true)) { uiSetStatus("OTA: Update.end failed"); return; }
  uiSetStatus("OTA done - rebooting");
  beepAlarm(); delay(500); ESP.restart();
}

static void loadAlarms() {
  prefs.begin("deskbuddy", false);
  for (int i = 0; i < 2; i++) {
    char k[16];
    snprintf(k, sizeof(k), "al%dh", i); g_timer.alarms[i].hour = prefs.getInt(k, i == 0 ? 7 : 22);
    snprintf(k, sizeof(k), "al%dm", i); g_timer.alarms[i].minute = prefs.getInt(k, 0);
    snprintf(k, sizeof(k), "al%den", i); g_timer.alarms[i].enabled = prefs.getBool(k, false);
    snprintf(g_timer.alarms[i].label, sizeof(g_timer.alarms[i].label), "Alarm %d", i + 1);
  }
}
static void saveAlarms() {
  for (int i = 0; i < 2; i++) {
    char k[16];
    snprintf(k, sizeof(k), "al%dh", i); prefs.putInt(k, g_timer.alarms[i].hour);
    snprintf(k, sizeof(k), "al%dm", i); prefs.putInt(k, g_timer.alarms[i].minute);
    snprintf(k, sizeof(k), "al%den", i); prefs.putBool(k, g_timer.alarms[i].enabled);
  }
}
static void loadWork() {
  g_work.running = prefs.getBool("wk_run", false);
  g_work.paused = prefs.getBool("wk_pause", false);
  g_work.sitSec = prefs.getInt("wk_sit", 0);
  g_work.sinceWater = prefs.getInt("wk_sw", 0);
  g_work.sinceMove = prefs.getInt("wk_sm", 0);
  g_work.sinceEye = prefs.getInt("wk_se", 0);
  g_work.waterGlasses = prefs.getInt("wk_wtr", 0);
  g_work.waterYday = prefs.getInt("wk_wyd", -1);
  g_work.medCount = constrain(prefs.getInt("wk_medn", 2), 1, WORK_MED_MAX);
  for (int i = 0; i < WORK_MED_MAX; i++) {
    char k[16];
    snprintf(k, sizeof(k), "md%dh", i); g_work.meds[i].hour = prefs.getInt(k, 8 + i * 6);
    snprintf(k, sizeof(k), "md%dm", i); g_work.meds[i].minute = prefs.getInt(k, 0);
    snprintf(k, sizeof(k), "md%de", i); g_work.meds[i].enabled = prefs.getBool(k, i < 2);
    snprintf(k, sizeof(k), "md%df", i); g_work.meds[i].firedYday = prefs.getInt(k, -1);
    snprintf(k, sizeof(k), "md%dt", i); g_work.meds[i].taken = prefs.getBool(k, false);
  }
  // A reboot must not resume a session mid-snooze with stale counters.
  g_work.snoozeWaterAt = g_work.snoozeMoveAt = -1;
  g_work.snoozeMedUntil = 0; g_work.medEventSlot = -1;
}
static void saveWork() {
  prefs.putBool("wk_run", g_work.running);
  prefs.putBool("wk_pause", g_work.paused);
  prefs.putInt("wk_sit", (int)g_work.sitSec);
  prefs.putInt("wk_sw", (int)g_work.sinceWater);
  prefs.putInt("wk_sm", (int)g_work.sinceMove);
  prefs.putInt("wk_se", (int)g_work.sinceEye);
  prefs.putInt("wk_wtr", g_work.waterGlasses);
  prefs.putInt("wk_wyd", g_work.waterYday);
  prefs.putInt("wk_medn", g_work.medCount);
  for (int i = 0; i < WORK_MED_MAX; i++) {
    char k[16];
    snprintf(k, sizeof(k), "md%dh", i); prefs.putInt(k, g_work.meds[i].hour);
    snprintf(k, sizeof(k), "md%dm", i); prefs.putInt(k, g_work.meds[i].minute);
    snprintf(k, sizeof(k), "md%de", i); prefs.putBool(k, g_work.meds[i].enabled);
    snprintf(k, sizeof(k), "md%df", i); prefs.putInt(k, g_work.meds[i].firedYday);
    snprintf(k, sizeof(k), "md%dt", i); prefs.putBool(k, g_work.meds[i].taken);
  }
}

void setup() {
  Serial.begin(115200);
  delay(100);
  Serial.println();
  Serial.println("DeskBuddy v" FW_VERSION " starting...");
  soundBegin();
  loadAlarms();
  loadWork();
  uiBegin();
  Serial.println("UI ready");
  uiSetStatus("Connecting WiFi...");

#ifdef DESKBUDDY_WOKWI
  // Wokwi simulator: the virtual WiFi gateway is the open AP "Wokwi-GUEST".
  // (WiFiManager's captive portal can't be opened inside the simulator.)
  uiSetStatus("Connecting WiFi (Wokwi-GUEST)...");
  WiFi.begin("Wokwi-GUEST", "");
  for (int i = 0; i < 40 && WiFi.status() != WL_CONNECTED; i++) delay(500);
  if (WiFi.status() != WL_CONNECTED) uiSetStatus("Wokwi WiFi failed");
#else
  WiFiManager wm;
  wm.setConfigPortalTimeout(180);
  wm.setTitle("DeskBuddy-Setup");
  if (!wm.autoConnect("DeskBuddy-Setup")) {
    uiSetStatus("WiFi setup failed - rebooting");
    delay(2000); ESP.restart();
  }
#endif
  uiSetWifi(WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
  Serial.print("WiFi: "); Serial.print(WiFi.SSID());
  Serial.print("  IP "); Serial.println(WiFi.localIP());
  MDNS.begin("deskbuddy");
  configTime(0, 0, NTP_SERVER);
  setenv("TZ", TZ_INFO, 1); tzset();
  // Wait briefly for NTP so clock + Tuya timestamps are right
#ifdef DESKBUDDY_WOKWI
  // Wokwi's gateway blocks NTP (UDP 123): after a short wait, fall back
  // to a fixed demo time so the clock tile shows something sensible.
  for (int i = 0; i < 4; i++) { if (time(nullptr) > 1700000000) break; delay(500); }
  if (time(nullptr) < 1700000000) {
    struct timeval tv = { .tv_sec = 1795755600, .tv_usec = 0 };  // 2026-11-27 12:00 +07
    settimeofday(&tv, nullptr);
    Serial.println("Time: demo time (NTP blocked in sim)");
  } else Serial.println("Time: NTP ok");
#else
  for (int i = 0; i < 10; i++) { if (time(nullptr) > 1700000000) break; delay(500); }
  Serial.print("Time: "); Serial.println(time(nullptr) > 1700000000 ? "NTP ok" : "NTP timeout");
#endif
  tuyaBegin();
  webSetup();
  uiSetStatus("Ready - swipe for Timer / Lights / Printer");
  // First fetches happen in loop() (lastWeather==0 triggers weather
  // immediately, printer at 5 s) — NOT here. fetchWeather/fetchPrinter
  // block up to ~21 s on a slow network, and lv_timer_handler only
  // runs in loop(), so fetching in setup() left the screen black
  // until the fetches finished. Drawing the UI first, then fetching,
  // is the fix (Gemini review §5.5, v0.3.20).
  Serial.println("Setup done — entering loop");
  beep(880, 120);  // v0.3.14: power-on chirp — confirms the speaker works
}

void loop() {
  unsigned long now = millis();
#ifdef DESKBUDDY_WOKWI
  // Sim diagnostics (v0.3.3, throttled in v0.3.20): a short heartbeat
  // proving loop() is alive — millis, LVGL tick, flush count, deepest
  // row flushed, and how many invalid areas LVGL still owes (inv_p).
  // It used to print every iteration (~7 ms) and flooded the log, so
  // now it prints once every 5 s. If it stops advancing, loop() is
  // stuck (in uiTick or in a blocking network call); if it advances
  // but flush/maxY never grow, LVGL is not rendering.
  static unsigned long lastBeat = 0;
  if (now - lastBeat >= 5000) {
    lastBeat = now;
    lv_disp_t* d0 = lv_disp_get_default();
    Serial.print("loop ms="); Serial.print(now);
    Serial.print(" tick="); Serial.print(lv_tick_get());
    Serial.print(" flush="); Serial.print(uiFlushCount());
    Serial.print(" maxY="); Serial.print(uiFlushMaxY());
    Serial.print(" inv_p="); Serial.print(d0 ? (int)d0->inv_p : -1);
    if (d0 && d0->inv_p > 0) {
      Serial.print(" inv0=("); Serial.print(d0->inv_areas[0].x1);
      Serial.print(","); Serial.print(d0->inv_areas[0].y1);
      Serial.print(")-("); Serial.print(d0->inv_areas[0].x2);
      Serial.print(","); Serial.print(d0->inv_areas[0].y2);
      Serial.print(")");
    }
    Serial.println();
  }
#endif
  uiTick();
#ifdef DESKBUDDY_WOKWI
  // Simulator diagnostics: how many LVGL flushes happened — 0 means
  // LVGL never drew, >0 means it drew and the display path is the
  // suspect. Printed at 3 s and 10 s so it is visible even in a log
  // copied soon after boot.
  static bool flushReported3 = false, flushReported10 = false;
  if (!flushReported3 && now > 3000) {
    flushReported3 = true;
    Serial.print("LVGL flush count @3s: "); Serial.println(uiFlushCount());
  }
  if (!flushReported10 && now > 10000) {
    flushReported10 = true;
    Serial.print("LVGL flush count @10s: "); Serial.println(uiFlushCount());
  }
  // Sim only: if LVGL still hasn't flushed down to the bottom of the
  // screen (max y2 < 200 means only the top strip ever rendered),
  // re-invalidate the whole screen once a second (max 5 times) to
  // force a fresh full-screen render. Stops as soon as a flush
  // reaches the bottom rows.
  static unsigned long lastForce = 0;
  static int forceTries = 0;
  if (uiFlushMaxY() < 200 && forceTries < 5 && now - lastForce >= 1000) {
    lastForce = now;
    forceTries++;
    Serial.print("WOKWI force redraw #"); Serial.println(forceTries);
    uiForceRedraw();
  }
#endif
  server.handleClient();
  g_timer.tick(now);

  if (now - lastClock >= 1000) {
    lastClock = now;
    uiUpdateClock();
    uiUpdateTimer();
#ifdef DESKBUDDY_WOKWI
    uiTouchDebugLog();  // v0.3.14: raw touch x/y/z, 1 line/s (sim only)
#endif
    int slot = -1;
    if (alarmDueNow(slot)) { beepAlarm(); uiShowToast("Alarm!"); }
    if (g_timer.cdDone) { g_timer.cdDone = false; beepAlarm(); uiShowToast("Countdown done"); }
    // Work + medication reminders (see docs/WORK.md for the intervals)
    int wev = workTick1s(uiReminderShowing());
    if (wev == 1) { beepAlarm(); uiShowReminder(1, -1, "Drink water", "1 glass - 250 ml"); }
    else if (wev == 2) { beepAlarm(); uiShowReminder(2, -1, "Move break", "Walk 5 min - stand up, stretch"); }
    else if (wev == 3) { uiShowToast("Rest eyes: look far 20s"); }
    else if (wev == 4) {
      int s = g_work.medEventSlot;
      char t[48]; snprintf(t, sizeof(t), "Dose %d - %02d:%02d", s + 1,
                           g_work.meds[s].hour, g_work.meds[s].minute);
      beepMed(); uiShowReminder(4, s, "Take medicine", t);
    }
    uiUpdateWork();
  }
  if (now - lastWeather >= 15UL * 60 * 1000 || lastWeather == 0) {
    lastWeather = now;
    if (fetchWeather(g_weather)) uiUpdateWeather(g_weather);
  }
  if (now - lastPrinter >= 5000) {
    lastPrinter = now;
    if (fetchPrinter(g_printerCache)) {
      // Print finished: was printing, now complete -> chime
      if (g_prevPrintState == "printing" && String(g_printerCache.state) == "complete") {
        beepAlarm(); uiShowToast("Print complete");
      }
      g_prevPrintState = g_printerCache.state;
      uiUpdatePrinter(g_printerCache, g_plug);
    }
  }
  // Tuya: one device per poll, round-robin, every 3 s — a full handshake
  // takes ~1 s, so polling all four at once would freeze the UI.
  if (now - lastTuya >= 3000) {
    lastTuya = now;
    switch (tuyaPollIdx) {
      case 0: if (tuyaGetBulb(g_bulb)) uiUpdateLights(g_bulb, g_sw, g_plug); break;
      case 1: if (tuyaGetSwitch(0, g_sw[0])) uiUpdateLights(g_bulb, g_sw, g_plug); break;
      case 2: if (tuyaGetSwitch(1, g_sw[1])) uiUpdateLights(g_bulb, g_sw, g_plug); break;
      case 3: if (tuyaGetPlug(g_plug)) { uiUpdateLights(g_bulb, g_sw, g_plug); uiUpdatePrinter(g_printerCache, g_plug); } break;
    }
    tuyaPollIdx = (tuyaPollIdx + 1) % 4;
  }
  if (now - lastAlarmSave >= 30000) { lastAlarmSave = now; saveAlarms(); saveWork(); }
}
