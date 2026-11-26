// Desk Buddy v0.1.0 — main: WiFi, NTP, polling schedule, local + GitHub OTA.
// Hardware: JC2432W328, ESP32-WROOM-32, 2.8" 240x320, XPT2046 touch.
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
    server.send(200, "text/plain", Update.hasError() ? "Update FAILED" : "Update OK — rebooting");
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
  uiSetStatus("OTA done — rebooting");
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

void setup() {
  Serial.begin(115200);
  soundBegin();
  loadAlarms();
  uiBegin();
  uiSetStatus("Connecting WiFi...");

  WiFiManager wm;
  wm.setConfigPortalTimeout(180);
  wm.setTitle("DeskBuddy-Setup");
  if (!wm.autoConnect("DeskBuddy-Setup")) {
    uiSetStatus("WiFi setup failed — rebooting");
    delay(2000); ESP.restart();
  }
  uiSetWifi(WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
  MDNS.begin("deskbuddy");
  configTime(0, 0, NTP_SERVER);
  setenv("TZ", TZ_INFO, 1); tzset();
  // Wait briefly for NTP so clock + Tuya timestamps are right
  for (int i = 0; i < 10; i++) { if (time(nullptr) > 1700000000) break; delay(500); }
  tuyaBegin();
  webSetup();
  uiSetStatus("Ready — swipe for Timer / Lights / Printer");
  // First fetches (non-blocking schedule below also does them)
  fetchWeather(g_weather); uiUpdateWeather(g_weather);
  fetchPrinter(g_printerCache); uiUpdatePrinter(g_printerCache, g_plug);
}

void loop() {
  unsigned long now = millis();
  uiTick();
  server.handleClient();
  g_timer.tick(now);

  if (now - lastClock >= 1000) {
    lastClock = now;
    uiUpdateClock();
    uiUpdateTimer();
    int slot = -1;
    if (alarmDueNow(slot)) { beepAlarm(); uiShowToast("Alarm!"); }
    if (g_timer.cdDone) { g_timer.cdDone = false; beepAlarm(); uiShowToast("Countdown done"); }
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
  if (now - lastAlarmSave >= 30000) { lastAlarmSave = now; saveAlarms(); }
}
