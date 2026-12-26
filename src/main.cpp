#include <Arduino.h>
#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <WiFiManager.h>
#include <esp_wifi.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <sys/time.h>
#include <time.h>
#include <atomic>
#include <utility>
#include "device_config.h"
#include "bounded_http_client.h"
#include "local_preferences.h"
#include "firmware_verify.h"
#include "integration_portal.h"
#include "night_sleep.h"
#include "panel.h"
#include "status_led.h"
#include "printer_power.h"
#include "data.h"
#include "runtime.h"
#include "nest_music.h"
#include "poll_backoff.h"
#include "profile.h"
#ifdef DESKBUDDY_WOKWI
#include "sim_buttons.h"
#endif
#include "ui.h"
#include "ui_language.h"
#include "version.h"
#ifdef DESKBUDDY_GOFA
#include <esp32-hal-bt.h>
#include <esp_heap_caps.h>
#include "gofa.h"
#include "gofa_session.h"
#endif

PrinterData g_printerCache;

namespace {
#ifdef DESKBUDDY_GOFA
// The ESP32 controller pool cannot be reclaimed by BLE once released to
// the heap. Request exactly one HUD boot, using the existing OTA image.
struct HudBoot {
  uint32_t magic, inverse, elapsed, fraction;
  int64_t wall;
  long total, left;
  bool counting, paused, stopwatch;
};
constexpr uint32_t HudMagic = 0x48445536;
RTC_NOINIT_ATTR HudBoot hudBoot;

int64_t wallMillis() {
  timeval tv{};
  gettimeofday(&tv, nullptr);
  return int64_t(tv.tv_sec) * 1000 + tv.tv_usec / 1000;
}

void restartForHud() {
  persistUserState(true);
  const auto now = millis();
  hudBoot = {0, ~HudMagic, uint32_t(g_timer.swElapsedMs(now)), uint32_t(now - g_timer.cdLastTickMs),
             wallMillis(), g_timer.cdTotalSec, g_timer.cdLeftSec, g_timer.cdRunning,
             g_timer.cdPaused, g_timer.swRunning};
  hudBoot.magic = HudMagic;
  ESP.restart();
}

void restoreHudTimers() {
  const auto now = millis();
  const auto delta = wallMillis() - hudBoot.wall;
  const uint32_t gap = delta >= 0 && delta < 60000 ? uint32_t(delta) : now;
  g_timer.swAccumMs = hudBoot.elapsed;
  g_timer.swRunning = hudBoot.stopwatch;
  g_timer.swStartMs = now - gap;
  g_timer.cdLeftSec = hudBoot.left;
  g_timer.cdTotalSec = hudBoot.total;
  g_timer.cdRunning = hudBoot.counting;
  g_timer.cdPaused = hudBoot.paused;
  g_timer.cdLastTickMs = now - gap - hudBoot.fraction;
  g_timer.tick(now);
}
#endif
constexpr uint32_t Second = 1000;
constexpr uint32_t WeatherInterval = 15 * 60 * Second;
constexpr uint32_t AirInterval = 30 * 60 * Second;
constexpr uint32_t PrinterInterval = 5 * Second;
constexpr uint32_t PurifierInterval = 15 * Second, PurifierRetry = 60 * Second;
constexpr uint32_t PurifierConfirmDelay = 350;
constexpr unsigned PurifierConfirmAttempts = 3;
std::atomic<bool> networkStarted{false};
bool brownoutRecovery = false, scheduledNetworkWake = false;
TaskHandle_t uiTask = nullptr;
std::atomic<TaskHandle_t> netTask{nullptr};
void wakeNetworkTask() {
  if (auto task = netTask.load()) xTaskNotifyGive(task);
}
std::atomic<DisplayActivity> displayActivity{DisplayActivity::Visible};
// Odd generations identify a visible Devices visit, including a return after screen-off.
std::atomic<uint32_t> deviceViewGeneration{0};
// The low three bits encode the active data subscriptions. The generation identifies a new visit.
std::atomic<uint32_t> homeViewGeneration{0};
// A change of AOD content can change subscriptions without waking the screen.
std::atomic<bool> resetAmbientPolling{false};
HomeView homeView(uint32_t visit) { return static_cast<HomeView>(visit & 7U); }
std::atomic<uint32_t> printerViewGeneration{0};
std::atomic<bool> jobIdRequested{false};
#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
std::atomic<NightSleepMode> sleepRequested{NightSleepMode::None}, sleepGranted{NightSleepMode::None};
std::atomic<const char*> networkSleepReason{nullptr};
uint32_t sleepActionRequestedAt = 0;
#endif

struct Command {
  NetworkAction action;
  int a, b, c;
  uint32_t queuedAt;
  uint32_t printerSession = 0;
  uint32_t idlePowerPrompt = 0;
};

enum Change : uint32_t {
  WeatherChanged = 1 << 0,
  PrinterChanged = 1 << 1,
  LightsChanged = 1 << 2,
  WifiChanged = 1 << 3,
  WifiStatusChanged = 1 << 4,
  ToastChanged = 1 << 5,
  UpdateAvailableChanged = 1 << 9,
  PrintCompleted = 1 << 6,
  PrinterAlert = 1 << 7,
  PrinterNotice = 1 << 8,
  PurifierChanged = 1 << 10,
  PurifierCommandDone = 1 << 11,
  UpdateStatusChanged = 1 << 12,
  IdlePowerPromptChanged = 1 << 13,
  MusicChanged = 1 << 18,
  PrinterPowerOnDone = 1 << 19,
  TuyaDoneBase = 1 << 14,  // Four consecutive bits, one per device.
};

struct Snapshot {
  uint32_t checkedPrinterView = 0, idleCycle = 0;
  bool printerPlugPaired = false;
  uint32_t deviceView = 0;
  uint8_t sampledDevices = 0;
  uint32_t changes = 0;
  MusicState music;
  WeatherData weather;
  PrinterData printer;
  BulbState bulb;
  SwitchState switches[2];
  PlugState plug;
  PurifierData purifier;
  char ssid[33] = "Offline";
  char ip[16] = "--";
  char setupPassword[11] = "";
  bool updateAvailable = false;
  WebOtaState webOta = WebOtaState::Closed;
  char wifiMessage[80] = "";
  char updateMessage[80] = "";
  char toast[80] = "";
  ToastSound toastSound = ToastSound::Silent;
  char printerAlert[96] = "";
  bool printerAlertQuiet = false;
  char printerNotice[96] = "";
  char completedFilename[72] = "";
  bool printCompletedQuiet = false;
  uint32_t idlePowerPrompt = 0;
};

QueueHandle_t commands = nullptr;
QueueHandle_t internetRequests = nullptr, internetResults = nullptr;
enum class InternetPoll : uint8_t { Weather, AirQuality, Music };
#ifdef DESKBUDDY_GOFA
// The network task alone reads these copies and serves the local OTA page.
ClimateReport climateStatus[2];
std::atomic<unsigned> lastAllocationFailure{0};
std::atomic<int> hudStatus{0};
#endif
int githubHttp = 0, githubTls = 0, githubJson = 0;
struct InternetRequest {
  InternetPoll kind;
  MusicRequest music{};
  uint32_t connection = 0, homeVisit = 0;
};
struct InternetResult {
  InternetRequest request;
  MusicState music{};
  NestMusicStream* stream = nullptr;  // Ownership transfers through internetResults.
  bool success = false;
  WeatherData data;
  ClimateReport report;
};

void internetLoop(void*) {
  for (;;) {
    InternetRequest request;
    xQueueReceive(internetRequests, &request, portMAX_DELAY);
    const auto kind = request.kind;
    InternetResult result{request};
#ifdef DESKBUDDY_PROFILE
    const auto started = profileClock();
#endif
    if (kind == InternetPoll::Music) result.success = readNestMusic(request.music, result.music, &result.stream);
    else result.success = kind == InternetPoll::Weather ? fetchWeather(result.data, result.report)
                                                       : fetchAirQuality(result.data, result.report);
#ifdef DESKBUDDY_PROFILE
    profileNetworkPoll(kind == InternetPoll::Music ? "music" : kind == InternetPoll::Weather ? "weather" : "aqi", profileClock() - started);
    profileInternetReport();
#endif
    if (kind == InternetPoll::Weather) Serial.println(result.success ? "Forecast received" : "Forecast failed");
    if (kind == InternetPoll::AirQuality) Serial.println(result.success ? "AQI received" : "AQI failed");
    xQueueSend(internetResults, &result, portMAX_DELAY);
    wakeNetworkTask();
  }
}
SemaphoreHandle_t snapshotLock = nullptr;
// Only the network task mutates network; only the UI loop reads mailbox copies.
Snapshot network;
Snapshot mailbox;
uint32_t renderedDeviceView = 0;
uint8_t renderedDeviceSamples = 0;

void publish(uint32_t changes) {
  xSemaphoreTake(snapshotLock, portMAX_DELAY);
  const uint32_t pending = mailbox.changes;
  mailbox = network;
  mailbox.changes = pending | changes;
  xSemaphoreGive(snapshotLock);
  if (uiTask && displayActivity.load() != DisplayActivity::Visible) xTaskNotifyGive(uiTask);
}

void wifiStatus(const char* message) {
  strlcpy(network.wifiMessage, message, sizeof(network.wifiMessage));
  publish(WifiStatusChanged);
}

void updateStatus(const char* message) {
  strlcpy(network.updateMessage, message, sizeof(network.updateMessage));
  publish(UpdateStatusChanged);
}

void notify(const char* message, ToastSound sound = ToastSound::Popup) {
  network.toastSound = sound;
  strlcpy(network.toast, message, sizeof(network.toast));
  publish(ToastChanged);
}

void paintNetwork(bool render, bool quietHours) {
  static Snapshot view;
  static uint32_t pendingPaint = 0;
  static char pendingError[96], pendingCompletion[72], pendingNotice[96];
  static bool errorQuiet = false, completionQuiet = false;

  if (xSemaphoreTake(snapshotLock, 0) != pdTRUE) return;
  const uint32_t changes = mailbox.changes;
  if (changes) {
    view = mailbox;
    mailbox.changes = 0;
  }
  xSemaphoreGive(snapshotLock);
  pendingPaint |= changes;
  if (!render && (changes & (MusicChanged | WeatherChanged))) uiCacheAmbient(view.weather, view.music);
  if (changes & PrinterChanged) g_printerCache = view.printer;
  if ((render ? pendingPaint : changes) & (PrinterChanged | LightsChanged))
    uiUpdatePrinter(g_printerCache, view.plug);
  if (render) {
    renderedDeviceView = view.deviceView;
    renderedDeviceSamples = view.sampledDevices;
    if (pendingPaint & MusicChanged) uiUpdateMusic(view.music);
    if (pendingPaint & WeatherChanged) uiUpdateWeather(view.weather);
    if (pendingPaint & PurifierChanged) uiUpdatePurifier(view.purifier);
    if (pendingPaint & PurifierCommandDone) uiPurifierPowerDone();
    uiTuyaDone((pendingPaint >> 14) & 15);
    if (pendingPaint & LightsChanged) uiUpdateLights(view.bulb, view.switches, view.plug);
    if (pendingPaint & WifiChanged) uiSetWifi(view.ssid, view.ip, view.setupPassword);
    if (pendingPaint & WifiStatusChanged) uiSetWifiStatus(view.wifiMessage);
    if (pendingPaint & UpdateStatusChanged) uiSetUpdateStatus(view.updateMessage, view.webOta);
    if (pendingPaint & UpdateAvailableChanged) uiSetUpdateAvailable(view.updateAvailable);
    pendingPaint = 0;
  }
  if ((changes & PrinterChanged) && ((view.printer.ok && view.printer.klippyReady && !view.printer.error) ||
      view.printer.issue == PrinterIssue::PowerOff)) pendingError[0] = 0;
  else if (changes & PrinterAlert) {
    strlcpy(pendingError, view.printerAlert, sizeof(pendingError));
    errorQuiet = view.printerAlertQuiet;
  }
  if (changes & PrintCompleted) {
    strlcpy(pendingCompletion, view.completedFilename, sizeof(pendingCompletion));
    completionQuiet = view.printCompletedQuiet;
  }
  if ((changes & PrinterChanged) && printerSupersedesCompletion(view.printer, millis()))
    pendingCompletion[0] = 0;
  if (changes & PrinterNotice) strlcpy(pendingNotice, view.printerNotice, sizeof(pendingNotice));

  errorQuiet = errorQuiet || quietHours;
  completionQuiet = completionQuiet || quietHours;
  if (*pendingError) {
    if (uiShowReminder(PrinterErrorReminder, -1, "Printer error", pendingError, !errorQuiet))
      pendingError[0] = 0;
  }
  if (*pendingCompletion &&
      uiShowReminder(PrintCompleteReminder, -1, "Print complete", pendingCompletion, !completionQuiet)) {
    pendingCompletion[0] = 0;
  }
  const uint32_t now = millis();
  const bool printerFresh = printerSampleFresh(view.printer, now);
  if (*pendingNotice) {
    if (!printerFresh || strcmp(pendingNotice, view.printer.message) != 0) {
      pendingNotice[0] = 0;
    } else {
      char notice[sizeof(pendingNotice) + sizeof("Máy in: ")];
      snprintf(notice, sizeof(notice), tr("Printer: %s"), pendingNotice);
      uiShowToast(notice, ToastSound::PrinterPopup);
      pendingNotice[0] = 0;
    }
  }
  const bool canOfferPowerOff = view.idlePowerPrompt &&
      plugSampleFresh(view.plug, now, PlugIdleFreshMs) && view.plug.on &&
      canTurnPlugOff(view.printer, printerFresh);
  uiSyncIdlePowerPrompt(canOfferPowerOff ? view.idlePowerPrompt : 0, view.idleCycle);
  const auto printerVisit = printerViewGeneration.load();
  const bool offerPowerOn = (printerVisit & 1U) && view.checkedPrinterView == printerVisit &&
      view.plug.ok && !view.plug.on;
  const bool checkingPlug = (printerVisit & 1U) && view.printerPlugPaired && view.checkedPrinterView != printerVisit;
  uiSyncPrinterPowerOn(offerPowerOn ? printerVisit : 0, changes & PrinterPowerOnDone, checkingPlug);
  if ((changes & ToastChanged) &&
      (view.toastSound != ToastSound::Connection || WiFi.status() != WL_CONNECTED))
    uiShowToast(view.toast, view.toastSound);
}

bool due(uint32_t now, uint32_t deadline) {
  return static_cast<int32_t>(now - deadline) >= 0;
}

template <size_t N>
void randomAccessCode(char (&buffer)[N]) {
  constexpr char alphabet[] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
  static_assert(sizeof(alphabet) == 33);
  uint8_t bytes[N - 1];
  esp_fill_random(bytes, sizeof(bytes));
  for (size_t i = 0; i < sizeof(bytes); ++i) buffer[i] = alphabet[bytes[i] & 31];
  buffer[N - 1] = '\0';
}

class WebUpdate {
 public:
  void begin() {
    server.on("/", HTTP_GET, [this] {
#ifdef DESKBUDDY_GOFA
      // Only during a user-opened Web OTA window. No location, credentials or sensor values.
      if (unlocked() && localClient()) {
        const auto& w = climateStatus[0];
        const auto& a = climateStatus[1];
        const auto ble = gofa::packetStatus();
        char health[280];
        snprintf(health, sizeof(health),
                 "clock=%d worker=%d w=%d,%d,%d,%d,%d a=%d,%d,%d,%d,%d gh=%d,%d,%d heap=%u,%u,%u fail=%u ok=%d,%d hud=%d ble=%x rx=%u,%u idle=%u,%u",
                 int(clockReady()), int(internetRequests != nullptr),
                 w.http, w.tls, w.json, w.heap, w.block, a.http, a.tls, a.json, a.heap, a.block,
                 githubHttp, githubTls, githubJson, unsigned(ESP.getFreeHeap()), unsigned(ESP.getMaxAllocHeap()),
                 unsigned(ESP.getMinFreeHeap()), lastAllocationFailure.load(),
                 int(weatherFresh(network.weather, millis())), int(airQualityFresh(network.weather, millis())),
                 hudStatus.load(), ble.flags, ble.packets, ble.speeds, ble.idleSeconds, ble.speedIdleSeconds);
        server.sendHeader("X-DeskBuddy-Health", health);
        server.sendHeader("Cache-Control", "no-store");
      }
#endif
      server.send(200, "text/html",
          String("<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><h1>DeskBuddy " DESKBUDDY_VERSION "</h1><p><a href=/update>") +
          tr("Update firmware") + "</a></p>");
    });
    server.on("/update", HTTP_GET, [this] {
      if (!unlocked() || !localClient()) {
        server.send(403, "text/plain; charset=utf-8", tr("On DeskBuddy, open Settings, select Update, then Open Web OTA."));
        return;
      }
      if (!authorized()) {
        server.requestAuthentication(DIGEST_AUTH, "DeskBuddy update");
        return;
      }
      server.sendHeader("Cache-Control", "no-store");
      server.sendHeader("X-Frame-Options", "DENY");
      server.sendHeader("Referrer-Policy", "no-referrer");
      server.send(200, "text/html",
          String("<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><h1>") +
          tr("Update DeskBuddy firmware") + "</h1><form method=post action='/update?token=" + token +
          "' enctype=multipart/form-data><input type=file name=firmware accept=.bin required>"
          "<p>" + tr("Choose the signed .bin file for your DeskBuddy.") + "</p><button>" +
          tr("Install firmware") + "</button></form>");
    });
    server.on("/update", HTTP_POST, [this] { finish(); }, [this] { receive(); });
  }

  bool isOpen() const { return network.webOta != WebOtaState::Closed; }

  void stop() {
    image.abort();
    if (isOpen()) server.stop();
    network.webOta = WebOtaState::Closed;
    sawFile = writing = complete = false;
  }

  void open() {
    if (isOpen()) return;
    if (!signedFirmwareAvailable() || !deviceConfigReady()) {
      updateStatus("Signed OTA unavailable. Update via USB.");
      return;
    }
    randomAccessCode(code);
    randomAccessCode(token);
    deadline = millis() + 5 * 60 * Second;
    server.begin();
    network.webOta = WebOtaState::Open;
    char message[80];
    snprintf(message, sizeof(message), "Username: %s\nPassword: %s (5 min)", username, code);
    // Status line only: the code already shows on the Settings page,
    // so no toast popup for it.
    updateStatus(message);
  }

  void process() {
    if (!isOpen()) return;
    if (!unlocked()) {
      stop();
      updateStatus("Web update window expired");
      return;
    }
    server.handleClient();
    // The web server parses a multipart request synchronously. If parsing
    // exited without invoking its POST handler, discard the incomplete image.
    if (network.webOta == WebOtaState::Receiving) {
      network.webOta = WebOtaState::Open;
      image.abort();
      writing = false;
      updateStatus("Web update interrupted");
    }
    sawFile = false;
    complete = false;
  }

 private:
  static constexpr const char* username = "deskbuddy";
  WebServer server{80};
  SignedFirmware image;
  uint32_t deadline = 0;
  // The multipart parser uses this per-client limit while waiting for the next byte.
  static constexpr uint32_t UploadIdleMs = 15000;
  bool sawFile = false, writing = false, complete = false;
  char code[6] = "";
  char token[17] = "";

  bool unlocked() const {
    return isOpen() && !due(millis(), deadline);
  }

  bool authorized() {
    return isOpen() && localClient() && server.header("Authorization").startsWith("Digest ") &&
           server.authenticate(username, code);
  }

  bool localClient() {
    const uint32_t mask = WiFi.subnetMask();
    const uint32_t address = WiFi.localIP();
    const uint32_t peer = server.client().remoteIP();
    return mask && address && peer && (address & mask) == (peer & mask);
  }

  bool validPost() {
    return authorized() && server.arg("token") == token;
  }

  void receive() {
    HTTPUpload& upload = server.upload();
    switch (upload.status) {
      case UPLOAD_FILE_START:
        if (sawFile || upload.name != "firmware" || !unlocked() || !validPost()) {
          image.abort();
          writing = complete = false;
          return;
        }
        sawFile = true;
        network.webOta = WebOtaState::Receiving;
        server.client().setTimeout(UploadIdleMs);
        image.begin();
        writing = true;
        updateStatus("Receiving signed firmware...");
        break;
      case UPLOAD_FILE_WRITE:
        if (writing && !image.write(upload.buf, upload.currentSize)) {
          writing = false;
        }
        // The multipart parser can keep core 0 busy for the entire upload.
        delay(1);
        break;
      case UPLOAD_FILE_END:
        if (writing && upload.totalSize > 0) complete = true;
        break;
      case UPLOAD_FILE_ABORTED:
        image.abort();
        writing = complete = false;
        break;
    }
  }

  void finish() {
    // sawFile belongs to this handleClient() invocation. Admission was checked
    // at FILE_START. Recheck the credentials and token without expiring an admitted upload.
    if (!sawFile || !validPost()) {
      server.send(403, "text/plain; charset=utf-8", tr("Reopen the update page and sign in with the current credentials on DeskBuddy."));
      return;
    }
    network.webOta = WebOtaState::Open;
    const bool installed = complete && writing && image.finish();
    if (!installed) image.abort();
    writing = false;
    if (!installed) {
      const char* message = image.error() ? image.error() : "Firmware upload incomplete";
      updateStatus(message);
      server.send(400, "text/plain; charset=utf-8", tr(message));
      return;
    }
    updateStatus("Update installed. Rebooting...");
    server.send(200, "text/plain; charset=utf-8", tr("Firmware installed. DeskBuddy is restarting."));
    delay(500);
    ESP.restart();
  }
};

struct ReleaseAsset {
  String url;
  firmware::Version version;
  size_t size = 0;
  String directUrl;
};

bool beginGithubGet(WiFiClientSecure& client, HTTPClient& http, const String& url) {
  if (!url.startsWith("https://")) return false;
  client.useBuiltinCACertBundle();
  client.setHandshakeTimeout(20);
  http.useHTTP10(true);
  http.setConnectTimeout(12000);
  http.setTimeout(15000);
  http.setUserAgent("DeskBuddy/" DESKBUDDY_VERSION);
  return http.begin(client, url);
}

ReleaseAsset githubAsset(String& version, bool* retry = nullptr) try {
  githubHttp = githubTls = githubJson = 0;
  // NetworkClient::readBytes treats a temporary -1 between TLS records as
  // end of input. Use the same time-bounded reader as the forecast worker.
  BoundedHttpClient<WiFiClientSecure> client;
  client.startRequest(35000);
  HTTPClient http;
  const auto& config = deviceConfig();
  String api = String("https://api.github.com/repos/") + config.githubOwner + "/" + config.githubRepo;
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setRedirectLimit(4);
  const int responseCode = githubHttp = beginGithubGet(client, http, api + "/releases/latest") ? http.GET() : 0;
  if (responseCode != HTTP_CODE_OK) {
    char detail[72]{};
    const int tls = githubTls = client.lastError(detail, sizeof(detail));
    Serial.printf("GitHub HTTP=%d TLS=%d %s heap=%u largest=%u\n", responseCode, tls, detail,
                  static_cast<unsigned>(ESP.getFreeHeap()), static_cast<unsigned>(ESP.getMaxAllocHeap()));
    if (retry && responseCode < 0 && WiFi.status() == WL_CONNECTED) *retry = true;
    else updateStatus(responseCode == HTTP_CODE_NOT_FOUND ? "No public GitHub release" : "GitHub release unavailable");
    return {};
  }
  JsonDocument filter;
  filter["tag_name"] = true;
  filter["assets"][0]["name"] = true;
  filter["assets"][0]["browser_download_url"] = true;
  filter["assets"][0]["size"] = true;
  JsonDocument response;
  const auto error = deserializeJson(response, http.getStream(), DeserializationOption::Filter(filter));
  githubJson = static_cast<int>(error.code());
  if (error) {
    if (retry && WiFi.status() == WL_CONNECTED &&
        (error == DeserializationError::EmptyInput || error == DeserializationError::IncompleteInput))
      *retry = true;
    else updateStatus("GitHub release unreadable");
    return {};
  }
  firmware::Version latest, current;
  version = response["tag_name"] | "";
  if (!latest.parse(version.c_str()) || !current.parse(DESKBUDDY_VERSION)) {
    updateStatus("Unsupported release version");
    return {};
  }
#ifdef DESKBUDDY_WOKWI
  char message[80];
  snprintf(message, sizeof(message), latest.newerThan(current) ? "Latest: %s. Rebuild Wokwi to update." :
                                                                 "Latest: %s. No newer release.", version.c_str());
  updateStatus(message);
  return {};
#else
  if (!latest.newerThan(current)) {
    updateStatus("Firmware is up to date");
    return {};
  }
  for (JsonObjectConst asset : response["assets"].as<JsonArrayConst>()) {
    if (strcmp(asset["name"] | "", firmware::SignedAsset) == 0) {
      return {String(asset["browser_download_url"] | ""), latest, asset["size"] | 0U,
              api + "/contents/firmware.bin?ref=ota-" + version};
    }
  }
  updateStatus("No compatible firmware in this release");
  return {};
#endif
} catch (const std::bad_alloc&) {
  updateStatus("GitHub release unavailable");
  return {};
}

ReleaseAsset checkGithubUpdate() {
  const auto& config = deviceConfig();
  if (!*config.githubOwner || !*config.githubRepo) {
    updateStatus("GitHub updates are not configured");
    return {};
  }
#ifndef DESKBUDDY_WOKWI
  if (!deviceConfigAllowsGithubOta() || !signedFirmwareAvailable()) {
    updateStatus("Signed OTA unavailable. Update via USB.");
    return {};
  }
#endif
  if (!clockReady()) {
    updateStatus("Wait for network time to sync");
    return {};
  }
  updateStatus("Checking GitHub releases...");
  String version;
  bool retry = false;
  auto asset = githubAsset(version, &retry);
  if (retry) {
    // Fresh client after a transient transport failure. Never retry an installation.
    delay(350);
    asset = githubAsset(version);
  }
  if (!asset.url.length()) return {};

  char message[80];
  snprintf(message, sizeof(message), "%s available", version.c_str());
  updateStatus(message);
  return asset;
}

struct FirmwareDownload {
  SignedFirmware image;
  size_t received = 0;
  size_t total = 0;
  ~FirmwareDownload() { image.abort(); }
  void reset() {
    image.abort();
    received = total = 0;
  }
};

enum class GithubRetry { Stop, Resume, SwitchSource };

// A 200 response to a Range request starts a new image. A 206 may only append at the exact offset.
const char* receiveGithubFirmware(HTTPClient& http, int code, const ReleaseAsset& asset,
                                  FirmwareDownload& download, GithubRetry& retry) {
  if (code == HTTP_CODE_PARTIAL_CONTENT) {
    if (!firmware::matchesResumeRange(http.header("Content-Range").c_str(), download.received,
                                      download.total, http.getSize())) return "Firmware size rejected";
  } else {
    const auto* slot = esp_ota_get_next_update_partition(nullptr);
    download.total = firmware::downloadSize(asset.size, http.getSize(), slot ? slot->size : 0);
    if (!download.total || !http.getSize()) return "Firmware size rejected";
    download.received = 0;
    download.image.begin(download.total, &asset.version);
  }
  const auto start = download.received;
  Serial.printf("GitHub OTA HTTP=%d start=%u total=%u\n", code,
                static_cast<unsigned>(download.received), static_cast<unsigned>(download.total));
  auto& stream = http.getStream();
  uint8_t buffer[1024];
  const uint32_t deadline = millis() + 3 * 60 * Second;
  uint32_t idleDeadline = millis() + 15 * Second;
  while (download.received < download.total && !due(millis(), deadline) && !due(millis(), idleDeadline)) {
    const int available = stream.available();
    if (available <= 0) {
      if (!stream.connected()) break;
      delay(10);
      continue;
    }
    const int limit = min(static_cast<int>(download.total - download.received),
                          min(available, static_cast<int>(sizeof(buffer))));
    const int count = stream.read(buffer, limit);
    if (count <= 0) break;
    if (!download.image.write(buffer, count)) return download.image.error();
    download.received += count;
    idleDeadline = millis() + 15 * Second;
    delay(1);
  }
  if (download.received != download.total) {
    Serial.printf("GitHub OTA interrupted at %u bytes\n", static_cast<unsigned>(download.received));
    retry = download.received > start ? GithubRetry::Resume : GithubRetry::SwitchSource;
    return "Firmware download incomplete";
  }
  return download.image.finish() ? nullptr : download.image.error();
}

const char* downloadGithubFirmware(const ReleaseAsset& asset, bool direct, FirmwareDownload& download,
                                   GithubRetry& retry) try {
  String url = direct ? asset.directUrl : asset.url;
  for (unsigned hop = 0; hop <= 4; ++hop) {
    WiFiClientSecure client;
    HTTPClient http;
    if (!beginGithubGet(client, http, url)) break;
    http.addHeader("Accept", direct ? "application/vnd.github.raw+json" : "application/octet-stream");
    http.addHeader("Cache-Control", "no-cache");
    if (download.received) {
      http.addHeader("Range", String("bytes=") + download.received + "-");
      const char* headers[] = {"Content-Range"};
      http.collectHeaders(headers, 1);
    }
    const int code = http.GET();
    if (code == HTTP_CODE_OK || code == HTTP_CODE_PARTIAL_CONTENT)
      return receiveGithubFirmware(http, code, asset, download, retry);
    if (code == 301 || code == 302 || code == 303 || code == 307 || code == 308) {
      // GitHub signs the complete CDN query string. Start a new TLS session for
      // each host, releasing the preceding connection before the next handshake.
      url = http.getLocation();
      if (url.startsWith("https://")) continue;
      break;
    }
    char detail[100] = {};
    const int tlsError = client.lastError(detail, sizeof(detail));
    Serial.printf("GitHub OTA host=%s HTTP=%d TLS=%d (%s) free=%u largest=%u\n",
                  url.substring(8, url.indexOf('/', 8)).c_str(), code, tlsError, detail,
                  static_cast<unsigned>(ESP.getFreeHeap()), static_cast<unsigned>(ESP.getMaxAllocHeap()));
    if (code <= 0 || code == 403 || code == 404 || code == 408 || code == 416 || code == 429 || code >= 500)
      retry = GithubRetry::SwitchSource;
    return "Firmware download failed";
  }
  Serial.println("GitHub OTA refused an invalid or excessive redirect");
  return "Firmware download failed";
} catch (const std::bad_alloc&) {
  Serial.println("GitHub OTA: low memory");
  retry = GithubRetry::SwitchSource;
  return "Firmware download failed";
}

void installGithubUpdate(const ReleaseAsset& asset) {
  updateStatus("Downloading firmware...");
  FirmwareDownload download;
  bool direct = true;
  for (unsigned attempt = 0; attempt < 3; ++attempt) {
    auto retry = GithubRetry::Stop;
    const char* error = downloadGithubFirmware(asset, direct, download, retry);
    if (!error) {
      Serial.println("GitHub OTA image verified and boot slot selected");
      updateStatus("Update installed. Rebooting...");
      delay(500);
      ESP.restart();
      return;
    }
    if (retry == GithubRetry::Stop || attempt == 2) {
      Serial.printf("GitHub OTA failed: %s\n", error);
      updateStatus(error);
      return;
    }
    if (retry == GithubRetry::SwitchSource) {
      // A configured repository may serve different bytes on the two paths.
      download.reset();
      direct = !direct;
    }
    delay((attempt + 1) * 500);
  }
}
class NetworkService {
 public:
  void run() {
#ifdef DESKBUDDY_GOFA
    // Keep the existing UI, alarms and audio worker alive during the HUD
    // session. Start Wi-Fi only after the controller has stopped.
    if (!gofa::session.idle()) {
      const bool started = gofa::session.active() && gofa::start();
      hudStatus.store(started ? 1 : -5);
      if (started) {
        while (gofa::session.active()) {
          gofa::pollReconnect();
          delay(20);
        }
        gofa::stop();
      }
      if (!btMemRelease(BT_MODE_BLE)) Serial.println("BLE release failed");
      gofa::session.restored(!started);
    }
#endif
    web.begin();
    const bool wifiStarted = WiFi.mode(WIFI_STA);
    if (brownoutRecovery) WiFi.setTxPower(WIFI_POWER_8_5dBm);
    WiFi.setAutoReconnect(true);
    tuyaBegin();
    network.printerPlugPaired = tuyaPlugConfigured();
    // Boot health depends on local initialization, even when the router is offline.
    networkStarted.store(wifiStarted);
#ifdef DESKBUDDY_WOKWI
    WiFi.begin("Wokwi-GUEST", "");
#else
    manager.setDebugOutput(false);
    manager.setConfigPortalBlocking(false);
    manager.setConfigPortalTimeout(180);
    manager.setConnectTimeout(8);
    manager.setSaveConnectTimeout(8);
    manager.setEnableConfigPortal(false);
    manager.setPreSaveConfigCallback([this] { portalTriedCredentials = true; });
    const char* setupMenu[] = {"custom"};
    manager.setMenu(setupMenu, 1);
    configureSetupMenu();
    manager.setShowInfoUpdate(false);
    manager.setWebServerCallback([this] {
      const auto apAddress = WiFi.softAPIP();
      manager.server.reset(new WebServer(apAddress == IPAddress() ? IPAddress(127, 0, 0, 1) : apAddress));
      auto& server = *manager.server;
      const auto rejectUpdate = [&server] {
        server.send(404, "text/plain; charset=utf-8", tr("To install signed firmware, open Update in DeskBuddy Settings."));
      };
      // WiFiManager 2.0.17 invokes this callback before adding its own routes.
      // WebServer selects the first matching handler for both requests and uploads.
      server.on("/update", HTTP_ANY, rejectUpdate, nullptr);
      server.on("/u", HTTP_ANY, rejectUpdate, nullptr);
      registerIntegrationPortal(server);
    });
    wifi_config_t savedWifi{};
    const auto& bootConfig = deviceConfig();
    const bool hasProfile = esp_wifi_get_config(WIFI_IF_STA, &savedWifi) == ESP_OK && savedWifi.sta.ssid[0];
    retryWifiQuietly = scheduledNetworkWake && (hasProfile ||
        (*bootConfig.wifiSsid && strcmp(bootConfig.wifiSsid, "YOUR_WIFI_SSID") != 0));
    if (!manager.autoConnect("DeskBuddy-Setup")) {
      const auto& config = deviceConfig();
      if (*config.wifiSsid && strcmp(config.wifiSsid, "YOUR_WIFI_SSID") != 0 &&
          esp_wifi_get_config(WIFI_IF_STA, &portalPreviousWifi) == ESP_OK &&
          esp_wifi_set_storage(WIFI_STORAGE_RAM) == ESP_OK) {
        fallbackInRam = true;
        WiFi.begin(config.wifiSsid, config.wifiPassword);
        fallbackPending = true;
        fallbackDeadline = millis() + 8 * Second;
      } else if (!retryWifiQuietly) openPortal();
    }
#endif
    for (;;) {
      maintainConnection();
      refreshIdlePowerPrompt(millis());
      if (resetAmbientPolling.load()) {
        resetAmbientPolling.store(false);
        ambientNestSchedule.reset();
        climateReads[0].wake();
      }
      collectInternet();
      if (pendingIdleOff.idlePowerPrompt && (!printerTlsBusy() || plugCommandExpired(millis(), pendingIdleOff.queuedAt))) {
        const Command pending = pendingIdleOff;
        pendingIdleOff = {};
        handle(pending);
      }
      serviceMusicStream();
#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
      const auto sleep = sleepRequested.load();
      const bool firmwareBusy = web.isOpen() || githubCheckPending || githubInstallPending;
      const bool portal = portalActive();
      const char* reason = nullptr;
      if (portal) reason = "Wi-Fi setup is open";
      else if (web.isOpen()) reason = "Web OTA is active";
      else if (firmwareBusy) reason = "Firmware update is busy";
      else if (internetBusy) reason = "Network request in progress";
      networkSleepReason.store(reason);
#endif
      Command command;
      if (xQueueReceive(commands, &command, 0) == pdTRUE) {
#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
        networkSleepReason.store("Network request in progress");
#endif
#ifdef DESKBUDDY_PROFILE
        const auto started = profileClock();
        const uint32_t waited = millis() - command.queuedAt;
#endif
        handle(command);
#ifdef DESKBUDDY_PROFILE
        profileCommand(waited, profileClock() - started);
#endif
#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
#ifdef DESKBUDDY_GOFA
      } else if (gofa::session.pending()) {
        // The network worker also handles uploads synchronously. Only an
        // idle Web OTA listener can yield to an explicit Home long press.
        if (network.webOta == WebOtaState::Receiving || githubCheckPending || githubInstallPending ||
            portal || fallbackPending || sleep != NightSleepMode::None ||
            lightReadbacks || purifierConfirmLeft || verifyPrinterCommand || pendingIdleOff.idlePowerPrompt) {
          hudStatus.store(-4);
          gofa::session.refuse();
        } else if (!internetBusy && gofa::session.allowRestart()) {
          if (web.isOpen()) {
            web.stop();
            updateStatus("Web OTA closed");
          }
          // The UI owns the timers and preferences. It can cancel until
          // it has checkpointed them for the one-shot software restart.
          while (gofa::session.switching()) delay(10);
        }
#endif
      } else if (nightSleepCanPauseNetwork(sleep, firmwareBusy, portal, internetBusy)) {
        // Hand off between network operations so sleep cannot interrupt an update.
        if (!online && (lightReadbacks || purifierConfirmLeft || verifyPrinterCommand)) {
          suspendReadbacks(true);
        } else if (lightReadbacks || purifierConfirmLeft) {
          verifyDeviceCommands(millis());
        } else if (verifyPrinterCommand) {
          if (printerPollAllowed()) pollPrinter(PrinterRead::BeforeSleep);
          else suspendReadbacks(true);
        } else {
          releaseMusicStream();
          sleepGranted.store(sleep);
          while (sleepRequested.load() == sleep) delay(5);
          sleepGranted.store(NightSleepMode::None);
        }
#endif
      } else if (online && !portalActive()) {
        if (githubCheckPending && !internetBusy) {
          githubCheckPending = false;
          githubCandidate = checkGithubUpdate();
          setUpdateAvailable(githubCandidate.url.length() != 0);
        } else if (githubInstallPending && !internetBusy) {
          githubInstallPending = false;
          auto asset = std::move(githubCandidate);
          githubCandidate = {};
          setUpdateAvailable(false);
          installGithubUpdate(asset);
        } else {
          web.process();
          if (!uxQueueMessagesWaiting(commands) && !pollOne() &&
              !uxQueueMessagesWaiting(commands)) servicePrinterExtras();
        }
      }
#ifdef DESKBUDDY_PROFILE
      profileNetworkReport();
#endif
      const bool idleDark = displayActivity.load() != DisplayActivity::Visible &&
                            !web.isOpen() && !portalActive() && (!online || (!lightReadbacks && !purifierConfirmLeft));
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(idleDark ? 100 : 10));
    }
  }

 private:
  WebUpdate web;
  PrinterIdlePowerPrompt idlePower;
  bool online = false;
  String observedPrintPath;
  bool lastPrinterError = false;
  char lastPrinterMessage[sizeof(network.printer.message)] = "";
  bool clockWasValid = false, mdns = false;
  uint32_t polls[6] = {};
  HomeReadSchedule climateReads[2];
  AmbientNestSchedule ambientNestSchedule;
  uint32_t seenHomeView = 0;
  uint32_t connectionGeneration = 0;
  PollBackoff printerRetry, musicRetry;
  uint32_t seenPrinterView = 0, nextPlugCheck = 0;
  bool awaitingMusicStatus = false, refreshDiscovery = false;
  MusicRequest queuedMusic;
  NestMusicStream* musicStream = nullptr;
  ForecastModel pollingModel = ForecastModel::IconGlobal;
  DisplayActivity pollingActivity = DisplayActivity::Visible;
  unsigned nextPoll = 0;
  DevicePolling devicePolls;
  uint32_t lastPrintConfirmed = 0;
  uint32_t sharedTlsFailureAt = 0;
  bool sharedTlsCoolingDown = false;
  Command pendingIdleOff{};
  bool plugValidBeforeDisconnect = false, printMeterActive = false;
  uint32_t purifierConfirmAt = 0;
  unsigned purifierConfirmLeft = 0;
  bool purifierTargetOn = false;
  bool internetBusy = false, printerReadback = false;
  bool githubCheckPending = false, githubInstallPending = false;
  ReleaseAsset githubCandidate;

  void setUpdateAvailable(bool available) {
    network.updateAvailable = available;
    publish(UpdateAvailableChanged);
  }

  void refreshIdlePowerPrompt(uint32_t now) {
    const auto& printer = network.printer;
    auto observation = IdlePowerObservation::Unavailable;
    if (portalActive()) observation = IdlePowerObservation::NotIdle;
    else if (online) observation = observeIdlePower(printer, network.plug, now);
    const auto prompt = idlePower.update(now, observation, printerCooledForPowerOff(printer));
    if (prompt != network.idlePowerPrompt) {
      network.idlePowerPrompt = prompt;
      network.idleCycle = idlePower.cycle();
      publish(IdlePowerPromptChanged);
    }
  }
  Command bulbSetting{};
  uint8_t lightReadbacks = 0, tuyaInFlight = 0, powerTargetsKnown = 0, powerTargetsOn = 0;
  int bulbTimerTarget = -1;
  uint32_t bulbTimerSentAt = 0, bulbTimerReplyAt = 0, bulbTimerRetryAt = 0;
  uint32_t lastBulbExpiryPoll = 0;
  bool bulbTimerRetry = false;
  PrinterFile printerFile;
  PrinterJobId printerJob;
  uint32_t printerGeneration = 0, nextHistory = 0, nextMetadata = 0;
  bool metadataLookupDone = false, metadataTailDone = false;
  bool tryMetadataTail = false;
  uint32_t historyDelay = 30000, metadataDelay = 30000;
  bool verifyPrinterCommand = false, reconnectPrinter = false, reconnectPurifier = false;
  uint8_t reconnectLights = 0;
  String commandFile;
  PrinterJobId commandJob;
  NetworkAction lastPrinterAction = NetworkAction::PrinterPause;
  float metadataGrams = -1, metadataTime = -1;
  int metadataLayers = -1;
#ifndef DESKBUDDY_WOKWI
  WiFiManager manager;
  bool fallbackPending = false, fallbackInRam = false, retryWifiQuietly = false;
  uint32_t lastQuietRetry = 0;
  bool portalTriedCredentials = false;
  wifi_config_t portalPreviousWifi{};
  uint32_t fallbackDeadline = 0;
#endif

  bool portalActive() {
#ifdef DESKBUDDY_WOKWI
    return false;
#else
    return manager.getConfigPortalActive();
#endif
  }

#ifndef DESKBUDDY_WOKWI
  void configureSetupMenu() {
    manager.setCustomMenuHTML(localized(
        "<form action='/wifi' method='get'><button>Set up Wi-Fi</button></form><br><form action='/deskbuddy-devices' method='get'><button>Device connections</button></form><br><form action='/exit' method='get'><button>Exit setup</button></form><br>",
        "<form action='/wifi' method='get'><button>Thiết lập Wi-Fi</button></form><br><form action='/deskbuddy-devices' method='get'><button>Kết nối thiết bị</button></form><br><form action='/exit' method='get'><button>Thoát thiết lập</button></form><br>"));
  }
#endif

  void openPortal() {
#ifdef DESKBUDDY_WOKWI
    disconnect();
    wifiStatus("Connecting to Wokwi-GUEST...");
    if (!WiFi.reconnect()) WiFi.begin("Wokwi-GUEST", "");
#else
    if (portalActive()) return;
    retryWifiQuietly = false;
    fallbackPending = false;
    if (fallbackInRam) {
      // Return to the saved profile before the portal snapshots or tests credentials.
      restorePortalWifi();
      fallbackInRam = false;
    }
    if (esp_wifi_get_config(WIFI_IF_STA, &portalPreviousWifi) != ESP_OK) {
      portalPreviousWifi = {};
      wifiStatus("Wi-Fi setup could not start");
      return;
    }
    disconnect();
    portalTriedCredentials = false;
    randomAccessCode(network.setupPassword);
    configureSetupMenu();
    manager.startConfigPortal("DeskBuddy-Setup", network.setupPassword);
    // WiFiManager sets a submitted profile before testing it. Keep trials in RAM
    // while the portal is served, even if starting the AP restarted the driver.
    if (portalActive() && esp_wifi_set_storage(WIFI_STORAGE_RAM) == ESP_OK) {
      strlcpy(network.ssid, "DeskBuddy-Setup", sizeof(network.ssid));
      strlcpy(network.ip, WiFi.softAPIP().toString().c_str(), sizeof(network.ip));
      publish(WifiChanged);
      wifiStatus("Join DeskBuddy-Setup using the key shown above.");
    } else {
      if (portalActive()) manager.stopConfigPortal();
      portalPreviousWifi = {};
      network.setupPassword[0] = '\0';
      wifiStatus("Wi-Fi setup could not start");
    }
#endif
  }

  // Keep expected states for one reconnection. A readback never replays a write.
  void suspendReadbacks(bool sleeping) {
    const uint8_t expired = lightReadbacks & (sleeping ? 0xff : reconnectLights);
    if (expired) {
      lightReadbacks &= ~expired;
      tuyaInFlight &= ~expired;
      powerTargetsKnown &= ~expired;
      if (expired & 1) { bulbTimerTarget = -1; bulbTimerRetry = false; }
      publish(TuyaDoneBase * expired);
      notify("Power change not confirmed", ToastSound::Silent);
    }
    if (purifierConfirmLeft && (sleeping || reconnectPurifier)) {
      purifierConfirmLeft = 0;
      publish(PurifierCommandDone);
      notify("Purifier power not confirmed", ToastSound::Silent);
    }
    if (verifyPrinterCommand && (sleeping || reconnectPrinter)) {
      verifyPrinterCommand = false;
      notify("Printer status not confirmed", ToastSound::Silent);
    }
    reconnectLights = lightReadbacks;
    reconnectPurifier = purifierConfirmLeft != 0;
    reconnectPrinter = verifyPrinterCommand;
  }

  void disconnect() {
    if (!online) return;
    online = false;
    suspendReadbacks(false);
    if (pendingIdleOff.idlePowerPrompt) notify("Plug command expired", ToastSound::Silent);
    pendingIdleOff = {};
    releaseMusicStream();
    queuedMusic = {};
    network.music.reconnecting = network.music.session != 0;
    githubCheckPending = githubInstallPending = printerReadback = false;
    githubCandidate = {};
    setUpdateAvailable(false);
    web.stop();
    updateStatus("");
    if (mdns) {
      MDNS.end();
      mdns = false;
    }
    network.checkedPrinterView = 0;
    network.printer.ok = false;
    if (!printerConfigured()) network.printer.issue = PrinterIssue::NotConfigured;
    else if (network.printer.issue != PrinterIssue::PowerOff) network.printer.issue = PrinterIssue::None;
    plugValidBeforeDisconnect = network.plug.ok;
    network.bulb.ok = network.switches[0].ok = network.switches[1].ok = network.plug.ok = false;
    strlcpy(network.ssid, "Offline", sizeof(network.ssid));
    strlcpy(network.ip, "--", sizeof(network.ip));
    network.purifier.online = false;
    network.purifier.sampled = network.purifier.configured;
    uint32_t changes = WifiChanged | PrinterChanged | LightsChanged | PurifierChanged | MusicChanged;
    publish(changes);
    wifiStatus("Wi-Fi disconnected");
  }

  void connect() {
    online = true;
    ++connectionGeneration;
    refreshDiscovery = true;
    for (auto& read : climateReads) read.resume();
    printerRetry.reset();
    musicRetry.reset();
    const uint32_t now = millis();
    for (unsigned i = 2; i < 6; ++i) polls[i] = now;
    if (ambientNest(homeView(homeViewGeneration.load())) && ambientNestSchedule.waiting(now))
      polls[5] = ambientNestSchedule.deadline();
    seenPrinterView = 0;
    printerReadback = verifyPrinterCommand;
    nextPlugCheck = now;
    devicePolls.refreshForeground();
    network.sampledDevices = 0;
    // Resume the hourly observation after a Wi-Fi interruption, keeping its original age.
    network.plug.ok = plugValidBeforeDisconnect && now - network.plug.sampledMs < PlugIdleFreshMs;
    strlcpy(network.ssid, WiFi.SSID().c_str(), sizeof(network.ssid));
    strlcpy(network.ip, WiFi.localIP().toString().c_str(), sizeof(network.ip));
    publish(WifiChanged | LightsChanged);
    mdns = MDNS.begin("deskbuddy");
    const auto& config = deviceConfig();
    configTzTime(config.timeZone, config.ntpServer, "162.159.200.1", "time.google.com");
    wifiStatus("Connected");
  }

#ifndef DESKBUDDY_WOKWI
  void restorePortalWifi() {
    WiFi.setAutoReconnect(false);
    WiFi.disconnect(false, false, 500);
    if (esp_wifi_set_storage(WIFI_STORAGE_RAM) == ESP_OK &&
        esp_wifi_set_config(WIFI_IF_STA, &portalPreviousWifi) == ESP_OK &&
        esp_wifi_set_storage(WIFI_STORAGE_FLASH) == ESP_OK) {
      WiFi.setAutoReconnect(true);
      if (portalPreviousWifi.sta.ssid[0]) WiFi.reconnect();
      return;
    }

    // If the driver was still connecting, initialize it again from the
    // original persistent profile, which the trial did not overwrite.
    WiFi.persistent(true);
    WiFi.mode(WIFI_OFF);
    if (WiFi.mode(WIFI_STA)) {
      if (brownoutRecovery) WiFi.setTxPower(WIFI_POWER_8_5dBm);
      WiFi.setAutoReconnect(true);
      WiFi.begin();
    }
  }

  void finishPortal(bool cancelled, bool connectedWithNewCredentials = false) {
    network.setupPassword[0] = '\0';
    const bool triedCredentials = portalTriedCredentials;
    portalTriedCredentials = false;
    bool saved = false;
    if (connectedWithNewCredentials && triedCredentials) {
      wifi_config_t verified{};
      saved = esp_wifi_get_config(WIFI_IF_STA, &verified) == ESP_OK &&
              esp_wifi_set_storage(WIFI_STORAGE_FLASH) == ESP_OK &&
              esp_wifi_set_config(WIFI_IF_STA, &verified) == ESP_OK;
    }
    if (triedCredentials && !saved) {
      restorePortalWifi();
    } else if (!saved) {
      esp_wifi_set_storage(WIFI_STORAGE_FLASH);
    }
    portalPreviousWifi = {};
    if (WiFi.status() == WL_CONNECTED) {
      connect();
      if (cancelled) wifiStatus("Setup cancelled. Connected.");
      return;
    }

    strlcpy(network.ssid, "Offline", sizeof(network.ssid));
    strlcpy(network.ip, "--", sizeof(network.ip));
    publish(WifiChanged);
    wifiStatus(cancelled ? "Wi-Fi setup cancelled." : "Wi-Fi setup ended. Open Settings to retry.");
    if (!triedCredentials) WiFi.reconnect();
  }
#endif

  void maintainConnection() {
#ifndef DESKBUDDY_WOKWI
    if (portalActive()) {
      const bool connectedWithNewCredentials = manager.process();
      if (portalActive()) return;
      finishPortal(false, connectedWithNewCredentials);
    }
    if (fallbackPending) {
      if (WiFi.status() == WL_CONNECTED) {
        fallbackPending = false;
      } else if (due(millis(), fallbackDeadline)) {
        if (retryWifiQuietly) {
          fallbackPending = false;
          if (fallbackInRam && portalPreviousWifi.sta.ssid[0]) {
            restorePortalWifi();
            fallbackInRam = false;
          }
          lastQuietRetry = millis();
        } else openPortal();
        return;
      }
    }
#endif
    const bool connected = WiFi.status() == WL_CONNECTED;
#ifndef DESKBUDDY_WOKWI
    if (retryWifiQuietly && !fallbackPending && !connected && millis() - lastQuietRetry >= 60000) {
      lastQuietRetry = millis();
      WiFi.reconnect();
    }
#endif
    if (connected && !online) connect();
    else if (!connected && online) disconnect();
  }

  void applyCachedMetadata(PrinterData& data) const {
    data.modelGrams = metadataGrams;
    data.estTime = metadataTime;
    if (data.totalLayer <= 0) data.totalLayer = metadataLayers;
  }

  void resetPrinterJob(bool keepFileMetadata = false) {
    printerJob = {};
    historyDelay = 30000;
    nextHistory = millis();
    if (keepFileMetadata) return;
    metadataGrams = metadataTime = -1;
    metadataLayers = -1;
    metadataLookupDone = metadataTailDone = tryMetadataTail = false;
    metadataDelay = 30000;
    nextMetadata = millis();
  }

  void acceptPrinter(PrinterData& current, PrinterFile&& file) {
    // A failed poll or an incomplete status reply does not end a print session.
    if (current.jobActive || current.completionPending) {
      printMeterActive = true;
      lastPrintConfirmed = millis();
    }
    else if (current.klippyReady && strcmp(current.state, "unknown") != 0) printMeterActive = false;
    uint32_t changes = PrinterChanged;
    const bool sameObservedJob = observedPrintPath.length() && file.path == observedPrintPath;
    if (sameObservedJob && strcmp(current.state, "complete") == 0) {
      strlcpy(network.completedFilename, strcmp(current.filename, "--") != 0
                 ? current.filename : "Print complete", sizeof(network.completedFilename));
      network.printCompletedQuiet = printerQuietHours(time(nullptr));
      changes |= PrintCompleted;
    }
    if (current.jobActive) observedPrintPath = file.path;
    else if (!current.completionPending || !sameObservedJob) observedPrintPath.clear();
    if (current.jobActive && file.path.length()) {
      const auto& previous = network.printer;
      if (!previous.session || file.path != printerFile.path || file.size != printerFile.size ||
          (file.eventTime >= 0 && printerFile.eventTime >= 0 && file.eventTime < printerFile.eventTime) ||
          (current.totalDuration >= 0 && current.totalDuration + 1.0f < previous.totalDuration)) {
        const bool recoveringSameFile = !previous.session && file.path == printerFile.path &&
            file.size == printerFile.size && file.eventTime >= printerFile.eventTime;
        resetPrinterJob(recoveringSameFile);
        if (++printerGeneration == 0) ++printerGeneration;
      }
      current.session = printerGeneration;
      current.cancelReady = *printerJob.id;
      applyCachedMetadata(current);
      printerFile = std::move(file);
    } else if (!current.klippyReady && printMeterActive) {
      resetPrinterJob(true);
    } else {
      resetPrinterJob();
      printerFile = std::move(file);
    }

    const bool messageChanged = strcmp(lastPrinterMessage, current.message) != 0;
    if (current.error && (messageChanged || !lastPrinterError)) {
      strlcpy(network.printerAlert, *current.message ? current.message : "Error",
              sizeof(network.printerAlert));
      network.printerAlertQuiet = printerQuietHours(time(nullptr));
      changes |= PrinterAlert;
    } else if (!current.error && *current.message && (messageChanged || lastPrinterError)) {
      strlcpy(network.printerNotice, current.message, sizeof(network.printerNotice));
      changes |= PrinterNotice;
    }
    strlcpy(lastPrinterMessage, current.message, sizeof(lastPrinterMessage));
    lastPrinterError = current.error;
    network.printer = current;
    publish(changes);
  }

  bool printerPollAllowed() const {
    return devicePolls.mayPollPrinter(tuyaPlugConfigured(), printerViewGeneration.load(), network.checkedPrinterView);
  }

  void preparePrinterTls() {
    if (!musicStream || !integrationConfig().printerTls || !printerConfigured()) return;
    // Leave room for the TLS handshake, certificate chain and status JSON.
    if (sharedTlsCoolingDown && millis() - sharedTlsFailureAt >= 60 * Second) sharedTlsCoolingDown = false;
    if (!sharedTlsCoolingDown && ESP.getFreeHeap() >= 80 * 1024 && ESP.getMaxAllocHeap() >= 36 * 1024) return;
    releaseMusicStream();
    if (homeView(homeViewGeneration.load()) == HomeView::Forecast && network.music.session)
      polls[5] = network.music.sampledAt + 14000;  // Before the 18 s freshness limit.
  }

  bool pollPrinter(PrinterRead kind = PrinterRead::Regular) {
    PrinterData current;
    PrinterFile file;
    const uint32_t requestedAt = millis();
#ifdef DESKBUDDY_PROFILE
    const auto started = profileClock();
#endif
    if (!printerPollAllowed()) return false;
    preparePrinterTls();
    const bool received = fetchPrinter(current, file, kind);
#ifdef DESKBUDDY_PROFILE
    profileNetworkPoll("printer_poll", profileClock() - started);
#endif
    current.updatedMs = requestedAt;
    const bool finalRead = kind == PrinterRead::BeforeSleep;
    const bool linkLost = WiFi.status() != WL_CONNECTED;
    if (verifyPrinterCommand && (finalRead || !linkLost)) {
      const bool cancel = lastPrinterAction == NetworkAction::PrinterCancel;
      bool matched = received && printerSampleFresh(current, millis()) && current.klippyReady &&
          commandFile.length() && file.path == commandFile &&
          (cancel ? !strcmp(current.state, "cancelled") || !strcmp(current.state, "canceled") :
           current.jobActive && !strcmp(current.state,
               lastPrinterAction == NetworkAction::PrinterPause ? "paused" : "printing"));
      if (matched && reconnectPrinter) {
        PrinterJobId live;
        matched = !finalRead && *commandJob.id && fetchHistoryJob(commandFile, live, cancel) &&
                  !strcmp(live.id, commandJob.id) && live.start == commandJob.start;
      }
      if (!matched) notify("Printer status not confirmed", ToastSound::Silent);
      verifyPrinterCommand = reconnectPrinter = false;
      if (finalRead) {
        printerReadback = true;
        return matched;
      }
    }
    if (received && printerSampleFresh(current, millis())) {
      acceptPrinter(current, std::move(file));
      return true;
    }
    if (kind != PrinterRead::BeforeSleep && !received && musicStream && integrationConfig().printerTls) {
      // Retry without the second socket before treating a failed shared handshake as a lasting outage.
      sharedTlsFailureAt = millis();
      sharedTlsCoolingDown = true;
      releaseMusicStream();
      printerReadback = true;
    }
    if (received) current = {};
    if (network.printer.ok || network.printer.issue != current.issue) {
      network.printer = current;
      resetPrinterJob(true);
      publish(PrinterChanged);
    }
    return false;
  }

  void servicePrinterExtras() {
    auto& data = network.printer;
    const uint32_t now = millis();
    if (!printerPollAllowed() || printerTlsBusy() || !data.session || !printerSampleFresh(data, now)) return;
    if (jobIdRequested.exchange(false)) nextHistory = now;
    if (!*printerJob.id && due(now, nextHistory)) {
      preparePrinterTls();
      if (fetchActiveJobId(printerFile.path, printerJob)) {
        data.cancelReady = true;
        publish(PrinterChanged);
      }
      nextHistory = millis() + historyDelay;
      historyDelay = std::min<uint32_t>(historyDelay * 2, 300000);
      return;
    }
    const bool incomplete = metadataGrams < 0 || metadataTime <= 0 || data.totalLayer <= 0;
    if (!incomplete || (metadataLookupDone && metadataTailDone) || !due(now, nextMetadata)) return;
    preparePrinterTls();
    const bool tail = metadataLookupDone || (tryMetadataTail && !metadataTailDone);
    const auto step = tail ? PrinterMetadataStep::Tail : PrinterMetadataStep::Lookup;
    const bool completed = fetchPrinterMetadata(printerFile.path, data, step);
    if (tail) metadataTailDone = completed;
    else metadataLookupDone = completed;
    metadataGrams = data.modelGrams;
    metadataTime = data.estTime;
    metadataLayers = data.totalLayer;
    tryMetadataTail = !tail;
    if (!tail && !metadataTailDone) nextMetadata = millis();
    else {
      nextMetadata = millis() + metadataDelay;
      metadataDelay = std::min<uint32_t>(metadataDelay * 2, 300000);
    }
    publish(PrinterChanged);
  }

  bool sessionCurrent(uint32_t session) const {
    return session && network.printer.session == session && network.printer.jobActive &&
           printerSampleFresh(network.printer, millis());
  }

  bool validatePause(const Command& command) {
    if (millis() - command.queuedAt >= 5000 || !sessionCurrent(command.printerSession)) return false;
    return pollPrinter() && sessionCurrent(command.printerSession) &&
           strcmp(network.printer.state, "paused") != 0 && millis() - command.queuedAt < 5000;
  }

  bool validatePrinterJob(const Command& command) {
    if (millis() - command.queuedAt >= 5000 || !sessionCurrent(command.printerSession) ||
        !network.printer.cancelReady) return false;
    if (!pollPrinter() || !sessionCurrent(command.printerSession) || !network.printer.cancelReady) return false;
    PrinterJobId live;
    if (millis() - command.queuedAt < 5000 &&
        fetchActiveJobId(printerFile.path, live) &&
        strcmp(live.id, printerJob.id) == 0 && live.start == printerJob.start &&
        millis() - command.queuedAt < 5000) return true;

    resetPrinterJob(true);
    if (++printerGeneration == 0) ++printerGeneration;
    network.printer.session = printerGeneration;
    network.printer.cancelReady = false;
    publish(PrinterChanged);
    return false;
  }

  void releaseMusicStream() {
    if (!musicStream) return;
    closeNestMusic(musicStream);
    // A printer/weather TLS request may need the heap. Keep the original
    // refresh cadence unless it interrupted a status reply already in flight.
    if (awaitingMusicStatus) polls[5] = millis();
    awaitingMusicStatus = false;
  }

  void musicConnectionLost() {
    queuedMusic = {};
    if (network.music.session && !network.music.reconnecting) {
      network.music.reconnecting = true;
      publish(MusicChanged);
    }
  }

  void deferIdleNest(uint32_t now, bool confirmedIdle) {
    // No active track. A paused Cast connection would otherwise keep refreshing
    // every ten seconds. Leave the receiver untouched and release our socket.
    releaseMusicStream();
    musicRetry.reset();
    polls[5] = ambientNestSchedule.defer(now, confirmedIdle);
  }

  void serviceMusicStream() {
    if (!musicStream) return;
    const auto view = homeView(homeViewGeneration.load());
    if (!online || !pollMusic(view) ||
        githubCheckPending || githubInstallPending || web.isOpen()) {
      releaseMusicStream();
      return;
    }
    const auto previousSample = network.music.sampledAt;
    const auto event = receiveNestMusic(*musicStream, network.music);
    if (event == MusicEvent::Updated) publish(MusicChanged);
    const uint32_t now = millis();
    if (nestIdle(view, network.music.playing)) {
      const bool idle = event == MusicEvent::Updated ||
                        (event == MusicEvent::None && network.music.fresh(now));
      deferIdleNest(now, idle);
      return;
    }
    if (event == MusicEvent::Reconnect || !network.music.session) {
      if (event == MusicEvent::Reconnect) musicConnectionLost();
      releaseMusicStream();
      polls[5] = now + musicRetry.next(network.music.session ? 2000 : 8000);
      return;
    }
    if (previousSample != network.music.sampledAt) {
      awaitingMusicStatus = false;
      polls[5] = now + 10 * Second;
    }
    if (!due(now, polls[5])) return;
    if (!awaitingMusicStatus && refreshNestMusic(*musicStream)) {
      awaitingMusicStatus = true;
      polls[5] = now + 4 * Second;
    } else {
      musicConnectionLost();
      releaseMusicStream();
      polls[5] = now + musicRetry.next(2000);
    }
  }

  void collectInternet() {
    if (!internetBusy) return;
    InternetResult result;
    if (xQueueReceive(internetResults, &result, 0) != pdTRUE) return;
    internetBusy = false;
    if (!online || result.request.connection != connectionGeneration) {
      closeNestMusic(result.stream);
      return;
    }
    if (result.request.kind == InternetPoll::Music) {
      const auto visit = homeViewGeneration.load();
      const auto home = homeView(visit);
      const bool sameAmbientSession = ambientNest(home) && ambientNest(homeView(result.request.homeVisit)) &&
          ((visit & ~7U) - (result.request.homeVisit & ~7U) == 8U);
      if (result.request.homeVisit != visit && !sameAmbientSession) {
        closeNestMusic(result.stream);
        return;
      }
      const bool command = result.request.music.action != MusicAction::Status;
      musicStream = result.stream;
      if (result.success || result.music.session) {
        if (result.music.session && !*result.music.title && result.music.session == network.music.session &&
            (!result.music.playing || !network.music.fresh(millis())))
          strlcpy(result.music.title, network.music.title, sizeof(result.music.title));
        network.music = result.music;
        publish(MusicChanged);
      } else musicConnectionLost();
      if (command && !result.success) notify("Music control unavailable", ToastSound::Silent);
      const auto now = millis();
      // A brief failure during playback still gets a fast retry.
      const bool playing = network.music.session && network.music.playing &&
                           now - network.music.sampledAt < MusicFreshMs;
      if (playing) ambientNestSchedule.reset();
      if (nestIdle(home, playing)) {
        deferIdleNest(now, result.success && !result.music.playing);
        return;
      }
      if (musicStream || command) musicRetry.reset();
      uint32_t interval = 0;
      if (musicStream) interval = 10 * Second;
      else if (!command) interval = musicRetry.next(network.music.session ? 2000 : 8000);
      polls[5] = millis() + interval;
      return;
    }
    auto& cached = network.weather;
    const bool forecast = result.request.kind == InternetPoll::Weather;
#ifdef DESKBUDDY_GOFA
    climateStatus[forecast ? 0 : 1] = result.report;
#endif
    if (forecast && result.data.model != forecastModel.load()) {
      climateReads[0] = {};
      nextPoll = 0;
      return;
    }
    // Reuse a late response, but don't advance a new visit's idle interval.
    const auto visit = homeViewGeneration.load();
    const auto origin = forecast && result.request.homeVisit == visit ? homeView(visit) : HomeView::Forecast;
    climateReads[forecast ? 0 : 1].complete(millis(), result.success, forecast ? WeatherInterval : AirInterval, origin);
    if (!result.success) return;
    if (forecast) {
      result.data.aqi = cached.aqi;
      result.data.aqiUpdatedMs = cached.aqiUpdatedMs;
      result.data.pm25 = cached.pm25;
      strlcpy(result.data.aqiText, cached.aqiText, sizeof(result.data.aqiText));
      cached = result.data;
    } else {
      cached.aqi = result.data.aqi;
      cached.aqiUpdatedMs = result.data.aqiUpdatedMs;
      cached.pm25 = result.data.pm25;
      strlcpy(cached.aqiText, result.data.aqiText, sizeof(cached.aqiText));
    }
    publish(WeatherChanged);
  }

  bool requestInternet(InternetPoll kind, MusicRequest music = {}) {
    if (internetBusy || githubCheckPending || githubInstallPending || !internetRequests) return false;
    const auto visit = homeViewGeneration.load();
    const auto view = homeView(visit);
    if (kind == InternetPoll::Music ? !pollMusic(view) : !pollClimate(view, kind == InternetPoll::AirQuality)) return false;
    if (kind == InternetPoll::Music && web.isOpen()) return false;
    releaseMusicStream();  // Share the TLS heap with weather, commands and reconnects.
    if (kind == InternetPoll::Music && music.action == MusicAction::Status) music.refreshDiscovery = refreshDiscovery;
    const InternetRequest request{kind, music, connectionGeneration, visit};
    internetBusy = xQueueSend(internetRequests, &request, 0) == pdTRUE;
    if (internetBusy && music.refreshDiscovery) refreshDiscovery = false;
#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
    if (internetBusy) networkSleepReason.store("Network request in progress");
#endif
    return internetBusy;
  }

  bool printerTlsBusy() const { return internetBusy && integrationConfig().printerTls; }

  template<typename State, typename Read>
  void readLight(State& state, Read&& read) {
    auto next = state;
    next.ok = read(next);
    if (!next.ok && !state.ok) return;
    state = next;
    publish(LightsChanged);
  }

  void pollLight(unsigned device) {
    network.sampledDevices |= 1U << device;
    switch (device) {
      case 0: readLight(network.bulb, tuyaGetBulb); break;
      case 1: readLight(network.switches[0], [](SwitchState& s) { return tuyaGetSwitch(0, s); }); break;
      case 2: readLight(network.switches[1], [](SwitchState& s) { return tuyaGetSwitch(1, s); }); break;
      case 3: {
        PlugState next;
        tuyaGetPlug(next);
        if (devicePolls.observedPlug(millis(), next.ok, next.on)) {
          printerRetry.reset();
          printerReadback = true;
        }
        network.plug = next;
        if (!next.ok) network.checkedPrinterView = 0;
        if (next.ok && next.on && network.printer.issue == PrinterIssue::PowerOff) {
          network.printer = {};
          publish(PrinterChanged);
        }
        if (next.ok && !next.on && network.printer.issue != PrinterIssue::PowerOff) {
          network.printer = {};
          network.printer.issue = PrinterIssue::PowerOff;
          observedPrintPath.clear();
          lastPrinterError = false;
          lastPrinterMessage[0] = 0;
          printMeterActive = false;
          if (verifyPrinterCommand) notify("Printer status not confirmed", ToastSound::Silent);
          verifyPrinterCommand = reconnectPrinter = false;
          printerFile = {};
          resetPrinterJob();
          printerReadback = false;
          publish(PrinterChanged);
        }
        publish(LightsChanged);
        break;
      }
    }
    const bool onlineNow[] = {network.bulb.ok, network.switches[0].ok, network.switches[1].ok, network.plug.ok};
    devicePolls.recordResult(device, millis(), onlineNow[device]);
  }

  PurifierData readPurifier() {
    PurifierData sample;
    sample.configured = sample.sampled = true;
    strlcpy(sample.name, network.purifier.name, sizeof(sample.name));
    sample.online = fetchPurifier(sample);
    sample.sampledMs = millis();
    network.sampledDevices |= 1U << 4;
    return sample;
  }

  uint32_t purifierPollInterval() const {
    return network.purifier.online ? PurifierInterval : PurifierRetry;
  }

  bool verifyDeviceCommands(uint32_t now) {
    if (lightReadbacks) {
      for (unsigned device = 0; device < 4; ++device) {
        if (!(lightReadbacks & (1U << device))) continue;
        const uint32_t readAt = millis();
        if (device == 0 && bulbTimerRetry && !due(readAt, bulbTimerRetryAt)) continue;
        pollLight(device);
        if (WiFi.status() != WL_CONNECTED) return true;
        lightReadbacks &= ~(1U << device);
        finishTuyaReadback(device, readAt);
        return true;
      }
    }
    if (purifierConfirmLeft && due(now, purifierConfirmAt)) {
      const auto sample = readPurifier();
      if (!sample.online && WiFi.status() != WL_CONNECTED) return true;
      --purifierConfirmLeft;
      const bool confirmed = sample.online && sample.on == static_cast<int>(purifierTargetOn);
      if (confirmed || !purifierConfirmLeft) {
        purifierConfirmLeft = 0;
        reconnectPurifier = false;
        network.purifier = sample;
        polls[4] = millis() + purifierPollInterval();
        publish(PurifierChanged | PurifierCommandDone);
        if (!confirmed) notify("Purifier power not confirmed", ToastSound::Silent);
      } else purifierConfirmAt = millis() + PurifierConfirmDelay;
      return true;
    }
    return false;
  }

  bool pollOne() {
    const uint32_t now = millis();
    const auto homeVisit = homeViewGeneration.load();
    const auto home = homeView(homeVisit);
    if (seenHomeView != homeVisit) {
      // The UI may leave and return while a synchronous LAN read occupies this task.
      const auto previous = homeView(seenHomeView);
      const bool skipped = (homeVisit & ~7U) - (seenHomeView & ~7U) != 8U;
      if (!pollMusic(home) || skipped) {
        releaseMusicStream();
        musicConnectionLost();
      }
      seenHomeView = homeVisit;
      if (home == HomeView::Forecast) {
        for (auto& read : climateReads) read.resume();
      }
      // Clock <-> now playing only changes weather eligibility. Do not
      // replace a pending idle deadline with an immediate poll.
      if (pollMusic(home) && (skipped || !ambientNest(previous) || !ambientNest(home))) {
        refreshDiscovery = !musicStream;
        musicRetry.reset();
        if (ambientNest(home) && ambientNestSchedule.waiting(now))
          polls[5] = ambientNestSchedule.deadline();
        else if (nestIdle(home, network.music.playing) && network.music.fresh(now))
          deferIdleNest(now, true);
        else if (!awaitingMusicStatus && !(ambientNest(home) && musicStream)) polls[5] = now;
        nextPoll = 0;
      }
    }
    if (home != HomeView::Music) queuedMusic = {};
    if (queuedMusic.action != MusicAction::Status) {
      if (now - queuedMusic.queuedAt >= 5000 || !network.music.fresh(now) ||
          queuedMusic.session != network.music.session) {
        queuedMusic = {};
        notify("Music control unavailable", ToastSound::Silent);
      } else if (requestInternet(InternetPoll::Music, queuedMusic)) {
        queuedMusic = {};
        return true;
      }
    }
    const auto selectedModel = forecastModel.load();
    if (selectedModel != pollingModel) {
      pollingModel = selectedModel;
      climateReads[0] = {};
      nextPoll = 0;
    }
    const auto activity = displayActivity.load(std::memory_order_relaxed);
    const uint32_t visit = deviceViewGeneration.load();
    const bool devicesVisible = (visit & 1U) != 0;
    const bool openingDevices = devicesVisible && visit != network.deviceView;
    if (visit != network.deviceView) {
      network.deviceView = visit;
      network.sampledDevices = 0;
      if (devicesVisible) {
        devicePolls.refreshForeground();
        polls[4] = now;
        nextPoll = 3;
      }
    }
    const auto printerVisit = printerViewGeneration.load();
    const bool printerVisible = (printerVisit & 1U) != 0;
    const bool openingPrinter = printerVisible && printerVisit != seenPrinterView;
    seenPrinterView = printerVisit;
    if (openingPrinter) {
      nextHistory = now;
      printerRetry.reset();
      polls[2] = now;
      nextPlugCheck = now;
    }
    const bool plugConfigured = tuyaPlugConfigured();
    // A failed relay read cannot authorize an offer to turn on the printer.
    if (plugConfigured && (openingPrinter || (due(now, nextPlugCheck) &&
        (devicePolls.needsPlugBaseline() || (printerVisible && network.checkedPrinterView != printerVisit))))) {
      network.checkedPrinterView = printerVisible ? printerVisit : 0;
      pollLight(PrinterPlugIndex);
      nextPlugCheck = millis() + (printerVisible ? 10 * Second : devicePolls.baselineDelay());
      return true;
    }
    if (activity != pollingActivity) {
      if (activity == DisplayActivity::Visible) {
        printerRetry.reset();
        polls[2] = now;
      }
      pollingActivity = activity;
    }
    // Start the active-session refresh before synchronous local-device polls.
    // Leave the shared worker available when a weather or air sample is due.
    if (!musicStream && network.music.session && mdns && pollMusic(home) && due(now, polls[5]) &&
        !(clockReady() && ((pollClimate(home, false) && climateReads[0].due(now, home)) ||
                            (pollClimate(home, true) && climateReads[1].due(now))))) {
      if (requestInternet(InternetPoll::Music)) polls[5] = now + 2000;
    }
    if (printerPollAllowed() && !printerTlsBusy() && (printerReadback || (!openingDevices && due(now, polls[2])))) {
      printerReadback = false;
      const bool fresh = pollPrinter();
      if (fresh || printerVisible) printerRetry.reset();
      uint32_t interval = PrinterInterval;
      if (!fresh && !printerVisible) interval = printerRetry.next(PrinterInterval);
      else if (fresh && activity != DisplayActivity::Visible && network.printer.powerOffSafe)
        interval = idlePower.darkIdlePollInterval(network.printer, network.plug, millis());
      polls[2] = millis() + interval;
      return true;
    }
    if (verifyDeviceCommands(now)) return true;
    const auto& bulb = network.bulb;
    if (devicesVisible && (network.sampledDevices & 1) && !(lightReadbacks & 1) && bulb.ok && bulb.countdownSeconds > 0 &&
        now - lastBulbExpiryPoll >= TuyaIntervalMs &&
        now - bulb.sampledMs >= static_cast<uint32_t>(bulb.countdownSeconds) * Second) {
      lastBulbExpiryPoll = now;
      const bool expectedOff = bulb.on;
      pollLight(0);
      if (expectedOff && bulb.ok && bulb.on && bulb.countdownSeconds == 0)
        notify("Timer ended; bulb still on", ToastSound::Popup);
      return true;
    }
    const bool clockValid = clockReady();
    if (clockValid && !clockWasValid) {
      Serial.println("Clock synchronized");
      publish(WifiChanged);
    }
    clockWasValid = clockValid;
    constexpr unsigned count = sizeof(polls) / sizeof(polls[0]);
    for (unsigned offset = 0; offset < count; ++offset) {
      const unsigned index = (nextPoll + offset) % count;
      if (index == 2 || (index >= 4 && !due(now, polls[index]))) continue;
#ifndef DESKBUDDY_WOKWI
      if (index < 2 && !clockValid) continue;
#endif
      if (index < 2) {
        if (!pollClimate(home, index == 1) || !climateReads[index].due(now, home)) continue;
        const auto kind = index == 0 ? InternetPoll::Weather : InternetPoll::AirQuality;
        if (!requestInternet(kind)) continue;
      } else if (index == 5) {
        if (musicStream || !mdns || !pollMusic(home) || !requestInternet(InternetPoll::Music)) continue;
      } else if (index == 3) {
        const auto interval = printMeterActive ? printMeterInterval(now - lastPrintConfirmed) : BackgroundPlugIntervalMs;
        if (interval == BackgroundPlugIntervalMs) printMeterActive = false;
        const int device = devicePolls.dueDevice(now, devicesVisible, interval);
        if (device < 0) continue;
        pollLight(device);
        if (devicesVisible) devicePolls.finishForeground(millis(), device);
      } else {
        if (!devicesVisible || !network.purifier.configured || purifierConfirmLeft) continue;
        network.purifier = readPurifier();
        publish(PurifierChanged);
      }
      nextPoll = (index + 1) % count;
      if (index == 4) polls[4] = millis() + purifierPollInterval();
      if (index == 5) polls[5] = millis() + 8 * Second;
      return true;
    }
    return false;
  }

  void finishTuyaReadback(unsigned device, uint32_t readAt) {
    const uint8_t bit = 1U << device;
    if (!(tuyaInFlight & bit)) return;
    const bool onlineNow[] = {network.bulb.ok, network.switches[0].ok, network.switches[1].ok, network.plug.ok};
    const bool on[] = {network.bulb.on, network.switches[0].on, network.switches[1].on, network.plug.on};
    if (device == 0 && bulbTimerTarget >= 0) {
      const auto& bulb = network.bulb;
      const bool confirmed = bulb.ok && bulbTimerConfirmed(bulbTimerTarget, bulb.on, bulb.countdownSeconds,
                                                            bulb.sampledMs - bulbTimerSentAt,
                                                            readAt - bulbTimerReplyAt);
      if (!confirmed && !bulbTimerRetry && !(reconnectLights & bit)) {
        bulbTimerRetry = true;
        bulbTimerRetryAt = millis() + 400;
        lightReadbacks |= bit;
        return;
      }
      if (bulb.ok && !confirmed) notify("Off timer not confirmed", ToastSound::Silent);
      bulbTimerTarget = -1;
      bulbTimerRetry = false;
    }
    if (device == 0 && onlineNow[0]) {
      using Action = NetworkAction;
      const auto& bulb = network.bulb;
      const auto action = bulbSetting.action;
      bool confirmed = true;
      if (action == Action::BulbTemperature || action == Action::BulbWhite)
        confirmed = strcmp(bulb.mode, "white") == 0 && bulb.temp == 10 * bulbSetting.a;
      else if (action == Action::BulbBrightness)
        confirmed = bulb.bright == 10 + bulbSetting.a * 990 / 100;
      else if (action == Action::BulbColour) {
        char expected[16];
        snprintf(expected, sizeof(expected), "%04x%04x%04x", unsigned(bulbSetting.a), unsigned(bulbSetting.b), unsigned(bulbSetting.c));
        confirmed = strcmp(bulb.mode, "colour") == 0 && strcasecmp(bulb.hsv, expected) == 0;
      }
      if (!confirmed) notify("Bulb setting not confirmed", ToastSound::Silent);
    }
    if (!onlineNow[device]) notify("Device did not respond", ToastSound::Silent);
    else if ((powerTargetsKnown & bit) && on[device] != bool(powerTargetsOn & bit))
      notify("Power change not confirmed", ToastSound::Silent);
    reconnectLights &= ~bit;
    tuyaInFlight &= ~bit;
    powerTargetsKnown &= ~bit;
    publish((TuyaDoneBase << device) | LightsChanged);
  }

  void handle(const Command& command) {
    const int device = tuyaCommandDevice(command.action, command.a);
    handleAction(command);
    if (command.action == NetworkAction::PrinterPowerOn) publish(PrinterPowerOnDone);
    if (device < 0) return;
    const uint8_t bit = 1U << device;
    if (!(lightReadbacks & bit)) {
      publish((TuyaDoneBase << device) | LightsChanged);
      return;
    }
    tuyaInFlight |= bit;
    if (device == 0) bulbSetting = command;
    const bool isSwitch = command.action == NetworkAction::SwitchPower;
    if (isSwitch || command.action == NetworkAction::BulbPower || command.action == NetworkAction::PlugPower) {
      powerTargetsKnown |= bit;
      if (isSwitch ? command.b : command.a) powerTargetsOn |= bit;
      else powerTargetsOn &= ~bit;
    }
  }

  bool checkPowerCard(const Command& cmd) {
    using Action = NetworkAction;
    const bool purifier = cmd.action == Action::PurifierPower;
    if (!purifier && cmd.action != Action::BulbPower && cmd.action != Action::SwitchPower &&
        cmd.action != Action::PlugPower) return true;
    const int i = purifier ? 4 : tuyaCommandDevice(cmd.action, cmd.a);
    if (i < 0 || i > 4) return false;
    const uint32_t sampled[] = {network.bulb.sampledMs, network.switches[0].sampledMs,
        network.switches[1].sampledMs, network.plug.sampledMs, network.purifier.sampledMs};
    const uint32_t ageLimit = purifier ? PurifierInterval : 4 * TuyaIntervalMs;
    if (millis() - sampled[i] >= ageLimit) {
      if (purifier) {
        network.purifier = readPurifier();
        publish(PurifierChanged);
      } else pollLight(i);
    }
    const bool ok[] = {network.bulb.ok, network.switches[0].ok, network.switches[1].ok,
                       network.plug.ok, network.purifier.online && network.purifier.on >= 0};
    const bool on[] = {network.bulb.on, network.switches[0].on, network.switches[1].on,
                       network.plug.on, network.purifier.on == 1};
    const bool wanted = cmd.action == Action::SwitchPower ? cmd.b : cmd.a;
    if (ok[i] && on[i] != wanted && !plugCommandExpired(millis(), cmd.queuedAt)) return true;
    if (purifier) publish(PurifierCommandDone);
    notify(!ok[i] ? "Device did not respond" : on[i] == wanted ? "State changed. Check the card." :
           "Device command expired", ToastSound::Silent);
    return false;
  }

  void handleAction(const Command& command) {
    using Action = NetworkAction;
    if (command.action == Action::WifiSetup) {
      openPortal();
      return;
    }
    if (command.action == Action::WifiCancelSetup) {
#ifndef DESKBUDDY_WOKWI
      if (portalActive()) {
        manager.stopConfigPortal();
        if (!portalActive()) finishPortal(true);
        else wifiStatus("Wi-Fi setup could not be closed");
      }
#endif
      return;
    }
#ifdef DESKBUDDY_WOKWI
    if (command.action == Action::GithubInstallUpdate || command.action == Action::EnableWebUpdate) {
      updateStatus("Web OTA installs signed firmware on CYD hardware.");
      return;
    }
#endif
    if (!online) {
      if (command.action == Action::CloseWebUpdate) return;
      if (command.action == Action::PurifierPower) publish(PurifierCommandDone);
      if (command.action == Action::GithubCheckUpdate || command.action == Action::GithubInstallUpdate ||
          command.action == Action::EnableWebUpdate) updateStatus("Connect to Wi-Fi first.");
      else notify("Wi-Fi offline", ToastSound::Connection);
      return;
    }

    const bool expiresBeforeDispatch = command.action == Action::PurifierPower ||
        (tuyaCommandDevice(command.action, command.a) >= 0 && command.action != Action::PlugPower &&
         command.action != Action::BulbOffTimer);
    if (expiresBeforeDispatch && millis() - command.queuedAt >= 5 * Second) {
      if (command.action == Action::PurifierPower) publish(PurifierCommandDone);
      notify("Device command expired", ToastSound::Silent);
      return;
    }
    if ((command.action == Action::PrinterPause || command.action == Action::PrinterResume ||
         command.action == Action::PrinterCancel) && tuyaPlugConfigured() &&
        (!network.plug.ok || !network.plug.on || network.checkedPrinterView != printerViewGeneration.load())) {
      notify("Network busy. Try again.", ToastSound::Silent);
      return;
    }
    if (!checkPowerCard(command)) return;
    const bool readsPrinter = command.action == Action::PrinterPause || command.action == Action::PrinterResume ||
        command.action == Action::PrinterCancel || (command.action == Action::PlugPower && command.a == 0) ||
        (command.action == Action::PrinterIdlePowerReply && command.a != 0);
    if (readsPrinter && printerTlsBusy()) {
      if (command.action == Action::PrinterIdlePowerReply) {
        if (!plugCommandExpired(millis(), command.queuedAt)) {
          pendingIdleOff = command;
          return;
        }
        idlePower.retry(command.idlePowerPrompt);
        refreshIdlePowerPrompt(millis());
      }
      notify("Network busy. Try again.", ToastSound::Silent);
      return;
    }

    bool success = false;
    int light = -1;
    bool printer = false;
    int printerResponse = 0;
    switch (command.action) {
      case Action::BulbPower: success = tuyaSetBulb(command.a != 0); light = 0; break;
      case Action::BulbOffTimer:
        if (!validBulbOffDelay(command.a) || millis() - command.queuedAt >= 5 * Second) {
          notify("Off timer request expired or invalid", ToastSound::Silent);
          return;
        }
        pollLight(0);
        if (!network.bulb.ok) {
          notify("Bulb did not respond", ToastSound::Silent);
          return;
        }
        if (network.bulb.countdownSeconds < 0 || (command.a > 0 && !network.bulb.on)) {
          notify(network.bulb.countdownSeconds < 0 ? "Bulb timer unavailable" : "Turn on the bulb first", ToastSound::Silent);
          return;
        }
        if (millis() - command.queuedAt >= 5 * Second) {
          notify("Off timer request expired", ToastSound::Silent);
          return;
        }
        bulbTimerSentAt = millis();
        // A lost write reply can still mean the timer was applied. Verify by
        // reading back, never resend a write that would restart the timer.
        tuyaSetBulbOffTimer(command.a);
        bulbTimerReplyAt = millis();
        bulbTimerTarget = command.a;
        bulbTimerRetry = false;
        lightReadbacks |= 1;
        return;
      case Action::BulbBrightness: success = tuyaSetBulbBright(command.a); light = 0; break;
      case Action::BulbTemperature: success = tuyaSetBulbTemp(command.a); light = 0; break;
      case Action::BulbWhite: success = tuyaSetBulbWhite(command.a); light = 0; break;
      case Action::BulbColour: success = tuyaSetBulbColour(command.a, command.b, command.c); light = 0; break;
      case Action::SwitchPower:
        if (command.a < 0 || command.a > 1) return;
        success = tuyaSetSwitch(command.a, command.b != 0);
        light = command.a + 1;
        break;
      case Action::PrinterPowerOn: {
        const auto visit = command.printerSession;
        if (!(visit & 1U) || visit != printerViewGeneration.load() || visit != network.checkedPrinterView ||
            !network.plug.ok || network.plug.on || plugCommandExpired(millis(), command.queuedAt)) return;
        // Set explicitly ON. Even a lost write reply can mean the relay switched.
        tuyaSetPlug(true);
        pollLight(PrinterPlugIndex);
        if (!network.plug.ok && WiFi.status() != WL_CONNECTED) {
          lightReadbacks |= 8;
          tuyaInFlight |= 8;
          powerTargetsKnown |= 8;
          powerTargetsOn |= 8;
        }
        if (!network.plug.ok || !network.plug.on) {
          network.checkedPrinterView = 0;
          nextPlugCheck = millis();
          notify("Power change not confirmed", ToastSound::Silent);
        }
        return;
      }
      case Action::PlugPower:
        if (plugCommandExpired(millis(), command.queuedAt)) {
          notify("Plug command expired", ToastSound::Silent);
          return;
        }
        if (command.a == 0) {
          const bool fresh = pollPrinter(PrinterRead::BeforePowerOff);
          if (!canTurnPlugOff(network.printer, fresh)) {
            notify("Power kept on: idle and cool readings required", ToastSound::Silent);
            return;
          }
          if (plugCommandExpired(millis(), command.queuedAt)) {
            notify("Plug command expired", ToastSound::Silent);
            return;
          }
        }
        success = tuyaSetPlug(command.a != 0);
        light = 3;
        break;
      case Action::PrinterIdlePowerReply: {
        if (!command.idlePowerPrompt || command.idlePowerPrompt != network.idlePowerPrompt) {
          if (command.a) notify("Plug stays on: idle status changed", ToastSound::Silent);
          return;
        }
        if (!command.a) {
          idlePower.defer(command.idlePowerPrompt, millis());
          refreshIdlePowerPrompt(millis());
          notify("Will remind again after 30 min idle", ToastSound::Silent);
          return;
        }
        if (plugCommandExpired(millis(), command.queuedAt)) {
          idlePower.retry(command.idlePowerPrompt);
          refreshIdlePowerPrompt(millis());
          notify("Plug command expired", ToastSound::Silent);
          return;
        }
        // A user-confirmed power cut needs current relay and printer readings.
        if (!plugSampleFresh(network.plug, millis(), PlugDisplayFreshMs)) pollLight(PrinterPlugIndex);
        const bool fresh = pollPrinter(PrinterRead::BeforePowerOff);
        const auto now = millis();
        refreshIdlePowerPrompt(now);
        if (!fresh || command.idlePowerPrompt != network.idlePowerPrompt || !canTurnPlugOff(network.printer, fresh)) {
          notify("Plug stays on: printer not idle or still hot", ToastSound::Silent);
          return;
        }
        if (plugCommandExpired(now, command.queuedAt)) {
          idlePower.retry(command.idlePowerPrompt);
          refreshIdlePowerPrompt(now);
          notify("Plug command expired", ToastSound::Silent);
          return;
        }
        success = tuyaSetPlug(false);
        if (success) {
          idlePower.defer(command.idlePowerPrompt, now);
          notify("Printer power off requested", ToastSound::Silent);
        } else idlePower.retry(command.idlePowerPrompt);
        tuyaInFlight |= 8;
        powerTargetsKnown |= 8;
        powerTargetsOn &= ~8;
        refreshIdlePowerPrompt(now);
        light = 3;
        break;
      }
      case Action::PurifierPower:
        if (!network.purifier.configured) {
          publish(PurifierCommandDone);
          notify("Purifier not configured", ToastSound::Silent);
          return;
        }
        if (setPurifierPower(command.a != 0) || WiFi.status() != WL_CONNECTED) {
          purifierTargetOn = command.a != 0;
          purifierConfirmLeft = PurifierConfirmAttempts;
          purifierConfirmAt = millis() + PurifierConfirmDelay;
        } else {
          polls[4] = millis() + PurifierConfirmDelay;
          publish(PurifierCommandDone);
          notify("Purifier did not accept the command", ToastSound::Silent);
        }
        return;
      case Action::PrinterPause:
        if (!validatePause(command)) {
          notify("Pause expired or print job changed", ToastSound::Silent);
          return;
        }
        printerResponse = printerPost("/printer/print/pause");
        printer = true;
        break;
      case Action::PrinterResume:
        if (!validatePrinterJob(command) || strcmp(network.printer.state, "paused") != 0) {
          notify("Resume expired or paused job changed", ToastSound::Silent);
          return;
        }
        printerResponse = printerPost("/printer/print/resume");
        printer = true;
        break;
      case Action::PrinterCancel:
        if (!validatePrinterJob(command)) {
          notify("Cancel expired or print job changed", ToastSound::Silent);
          return;
        }
        printerResponse = printerPost("/printer/print/cancel");
        printer = true;
        break;
      case Action::NestMusic:
        if (static_cast<uint32_t>(command.b) != network.music.session || !network.music.fresh(millis()) ||
            queuedMusic.action != MusicAction::Status || millis() - command.queuedAt >= 5000) {
          notify("Music control unavailable", ToastSound::Silent);
        } else {
          queuedMusic = {static_cast<MusicAction>(command.a), network.music.session, command.queuedAt};
        }
        return;
      case Action::GithubCheckUpdate:
        if (!githubInstallPending) githubCheckPending = true;
        return;
      case Action::GithubInstallUpdate:
        if (deviceConfigAllowsGithubOta() && signedFirmwareAvailable() && !githubCheckPending && githubCandidate.url.length()) {
          githubInstallPending = true;
        }
        return;
      case Action::EnableWebUpdate: web.open(); return;
      case Action::CloseWebUpdate:
        if (web.isOpen()) {
          web.stop();
          updateStatus("Web OTA closed");
        }
        return;
      case Action::WifiSetup: case Action::WifiCancelSetup: return;
    }
    if (printer) {
      if (printerResponse == HTTP_CODE_UNAUTHORIZED || printerResponse == HTTP_CODE_FORBIDDEN)
        notify("Moonraker authorization failed", ToastSound::Silent);
      else if (printerResponse > 0 && (printerResponse < 200 || printerResponse >= 300)) notify("Printer did not accept the command", ToastSound::Silent);
    } else if (!success) notify("Device did not accept the command", ToastSound::Silent);
    if (light >= 0) lightReadbacks |= 1U << light;
    if (printer) {
      printerReadback = true;
      verifyPrinterCommand = (printerResponse >= 200 && printerResponse < 300) || printerResponse <= 0;
      reconnectPrinter = false;
      commandFile = printerFile.path;
      commandJob = printerJob;
      lastPrinterAction = command.action;
    }
  }
};

void networkLoop(void*) {
  netTask.store(xTaskGetCurrentTaskHandle());
  static NetworkService services;
  services.run();
}
bool queueCommand(const Command& command) {
#ifdef DESKBUDDY_GOFA
  if (!gofa::session.idle()) return false;
#endif
  if (!commands || xQueueSend(commands, &command, 0) != pdTRUE) return false;
  wakeNetworkTask();
  return true;
}
}  // namespace

#ifdef DESKBUDDY_GOFA
bool gofa::requestHud() {
  // A very early refusal can precede the first HUD frame.
  if (session.refused()) session.leave();
  hudStatus.store(-1);
  if (!session.idle()) return false;
  hudStatus.store(-2);
  if (uiModalBusy() || workBreakActive() || g_timer.cdDone || !prepare()) return false;
  hudStatus.store(-3);
  if (!networkStarted.load() || firmwareBootPending() || sleepRequested.load() != NightSleepMode::None ||
      !session.request()) return false;
  hudStatus.store(2);
  wakeNetworkTask();
  return true;
}
#endif

bool networkRequest(NetworkAction action, int a, int b, int c) {
  if (action == NetworkAction::PrinterPause || action == NetworkAction::PrinterCancel ||
      action == NetworkAction::PrinterResume || action == NetworkAction::PrinterPowerOn || action == NetworkAction::PrinterIdlePowerReply) return false;
  const int device = action == NetworkAction::PurifierPower ? 4 : tuyaCommandDevice(action, a);
  if (device >= 0) {
    const auto visit = deviceViewGeneration.load();
    if (!(visit & 1U) || visit != renderedDeviceView || !(renderedDeviceSamples & (1U << device))) return false;
  }
  const Command command{action, a, b, c, millis()};
  return queueCommand(command);
}
bool networkRequestForPrint(NetworkAction action, uint32_t session) {
  if (action != NetworkAction::PrinterPause && action != NetworkAction::PrinterCancel &&
      action != NetworkAction::PrinterResume) return false;
  const Command command{action, 0, 0, 0, millis(), session};
  return session && queueCommand(command);
}

bool networkPowerOnPrinter(uint32_t visit) {
  const Command command{NetworkAction::PrinterPowerOn, 0, 0, 0, millis(), visit};
  return visit && visit == printerViewGeneration.load() && queueCommand(command);
}

bool networkReplyToIdlePower(bool turnOff, uint32_t prompt) {
  const Command command{NetworkAction::PrinterIdlePowerReply, turnOff, 0, 0, millis(), 0, prompt};
  return prompt && queueCommand(command);
}

void requestNightSleepTest() {
#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
  sleepActionRequestedAt = millis();
  sleepRequested.store(NightSleepMode::Test);
#else
  uiShowToast("Deep sleep test requires a CYD board", ToastSound::Silent);
#endif
}

void requestNightSleepNow() {
#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
  sleepActionRequestedAt = millis();
  sleepRequested.store(NightSleepMode::Manual);
#else
  uiShowToast("Deep sleep requires a CYD board", ToastSound::Silent);
#endif
}

namespace {
uint32_t lastSecond = 0;
#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
RTC_DATA_ATTR WorkNotices savedWorkNotices{};
void tryNightSleep(const NightSleepPlan& plan) {
  savedWorkNotices = uiWorkNotices();
  persistUserState(true);
  uiSetSleepBacklight(true);
  enterNightSleep(plan);
  uiSetSleepBacklight(false);  // Deep sleep returns only if entry was rejected.
  sleepRequested.store(NightSleepMode::None);
}

void updateNightSleep(time_t wallTime, bool periodic, bool timerActive) {
  static uint32_t retryAt = 0;
  const uint32_t now = millis();
  const auto action = sleepRequested.load();
  if (action == NightSleepMode::Manual || action == NightSleepMode::Test) {
    const bool test = action == NightSleepMode::Test;
    const char* unavailable = test ? "Deep sleep test unavailable" : "Deep sleep unavailable";
    if (timerActive || uiModalBusy() || now - sleepActionRequestedAt >= 5 * Second) {
      sleepRequested.store(NightSleepMode::None);
      const char* reason = networkSleepReason.load();
      if (timerActive) reason = "Timer or break is active";
      else if (uiModalBusy()) reason = "Dismiss the open dialog";
      uiShowToast(reason ? reason : unavailable, ToastSound::Silent);
    } else if (!uiSleepGestureInProgress() && (!commands || sleepGranted.load() == action)) {
      const auto plan = test ? planNightSleepTest(wallTime) : planNightSleepNow(time(nullptr));
      if (plan.mode == NightSleepMode::None) {
        sleepRequested.store(NightSleepMode::None);
        uiShowToast(unavailable, ToastSound::Silent);
      } else {
        tryNightSleep(plan);
        uiShowToast("Could not enter deep sleep", ToastSound::Silent);
      }
    }
    return;
  }
  const bool settingsIdle = uiInactiveForNightSleep(now);
  const bool canSleep = settingsIdle ||
                        (uiDisplayActivity(now) != DisplayActivity::Visible && uiCanResumeAfterAlarm() &&
                         resumingSleepAfterAlarm(wallTime));
  if (!nightSleepSettings.enabled || !canSleep || g_work.running || uiBlocksScheduledSleep(settingsIdle) || timerActive ||
      (retryAt && !due(now, retryAt))) {
    sleepRequested.store(NightSleepMode::None);
    return;
  }
  retryAt = 0;
  if (periodic) {
    sleepRequested.store(planNightSleep(wallTime).mode);
  }
  if (sleepRequested.load() == NightSleepMode::Scheduled && (!commands || sleepGranted.load() == NightSleepMode::Scheduled)) {
    const auto plan = planNightSleep(time(nullptr));
    if (!plan.wakeAt) {
      sleepRequested.store(NightSleepMode::None);
      return;
    }
    tryNightSleep(plan);
    retryAt = millis() + 30 * Second;
  }
}
#endif

void updateReminders() {
  bool missed = false;
  int day = -1;
  const int slot = dueAlarm(missed, day);
  if (slot >= 0) {
    auto& alarm = g_timer.alarms[slot];
    char label[32], timeStr[8];
    snprintf(label, sizeof(label), tr(missed ? "Missed alarm %d" : "Alarm %d"), slot + 1);
    snprintf(timeStr, sizeof(timeStr), "%02d:%02d", alarm.hour, alarm.minute);
    if (uiShowReminder(6, slot, label, timeStr)) alarm.firedDay = day;
  }
  switch (workTick1s(false, uiPendingMedicine())) {
    case 1: uiShowWorkNotice(1); break;
    case 2: uiShowWorkNotice(2); break;
    case 3: uiShowWorkNotice(3); break;
    case 4: {
      const int i = g_work.medEventSlot;
      if (i < 0 || i >= WORK_MED_MAX) break;
      uiShowMedicineNotice(i);
      break;
    }
  }
}
}  // namespace

void setup() {
#ifdef DESKBUDDY_GOFA
  heap_caps_register_failed_alloc_callback([](size_t bytes, uint32_t, const char*) {
    lastAllocationFailure.store(bytes, std::memory_order_relaxed);
  });
#endif
  uiTask = xTaskGetCurrentTaskHandle();
  Serial.begin(115200);
  const auto resetReason = esp_reset_reason();
  brownoutRecovery = resetReason == ESP_RST_BROWNOUT;
  const bool watchdogReset = resetReason == ESP_RST_TASK_WDT ||
                             resetReason == ESP_RST_INT_WDT || resetReason == ESP_RST_WDT;
  Serial.printf("DeskBuddy " DESKBUDDY_VERSION " reset=%d watchdog=%s\n",
                static_cast<int>(resetReason), watchdogReset ? "yes" : "no");
  Serial.println(firmwareBoardMarker());
  const bool trialBoot = firmwareBootPending();
#ifdef DESKBUDDY_GOFA
  const bool openingHud = resetReason == ESP_RST_SW && !trialBoot &&
                          hudBoot.magic == HudMagic && hudBoot.inverse == ~HudMagic;
  hudBoot.magic = hudBoot.inverse = 0;
  if (openingHud && gofa::prepare()) {
    gofa::session.request();
    gofa::session.claim();
  } else if (!btMemRelease(BT_MODE_BLE)) Serial.println("BLE release failed");
#endif
  deviceConfigBegin(trialBoot);
  setWeatherLocation(network.weather);
  if (!printerConfigured()) network.printer.issue = PrinterIssue::NotConfigured;
  network.purifier.configured = purifierConfigured();
  if (*purifierConfig().name)
    strlcpy(network.purifier.name, purifierConfig().name, sizeof(network.purifier.name));
  setenv("TZ", deviceConfig().timeZone, 1);
  tzset();
  loadUserState();
#ifdef DESKBUDDY_GOFA
  if (openingHud) restoreHudTimers();
#endif
  bool sleepTestWake = false, startDark = false;
#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
  const bool nightWake = restoreNightSleep(sleepTestWake);
  scheduledNetworkWake = wokeOnSchedule();
  startDark = !trialBoot && wokeBeforeReminder();
  if (startDark) displayActivity.store(DisplayActivity::Dark);
#else
  const bool nightWake = false;
#endif
  uiBegin(startDark);
  uiUpdateWeather(network.weather);
  Serial.println("Display ready");
  const bool audioReady = soundBegin();
  Serial.printf("Audio %s, GPIO %u, volume %u%%\n", audioReady ? "ready" : "init failed",
                static_cast<unsigned>(deviceConfig().speakerPin), soundVolume());
  uiUpdatePrinter(network.printer, network.plug);
  uiUpdatePurifier(network.purifier);
#ifdef DESKBUDDY_WOKWI
  simButtonsBegin();
#endif
  uiSetWifiStatus("Connecting to Wi-Fi...");
  uiUpdateClock();
  uiUpdateTimer();
  uiUpdateWork();
#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
  if (nightWake) uiRestoreWorkNotices(savedWorkNotices);
  savedWorkNotices = {};
#endif
  if (sleepTestWake) uiShowToast("Deep sleep test complete", ToastSound::Popup);
  uiTick();
  if (!brownoutRecovery && !nightWake && !trialBoot) beepTouch();

  snapshotLock = xSemaphoreCreateMutex();
  commands = xQueueCreate(8, sizeof(Command));
  internetRequests = xQueueCreate(1, sizeof(InternetRequest));
  internetResults = xQueueCreate(1, sizeof(InternetResult));
  if (!internetRequests || !internetResults ||
      xTaskCreatePinnedToCore(internetLoop, "deskbuddy-http", 8192, nullptr, 1,
                             nullptr, 0) != pdPASS) {
    if (internetRequests) vQueueDelete(internetRequests);
    if (internetResults) vQueueDelete(internetResults);
    internetRequests = internetResults = nullptr;
    Serial.println("Weather service unavailable");
  }
  if (!snapshotLock || !commands ||
      xTaskCreatePinnedToCore(networkLoop, "deskbuddy-net", 10240, nullptr, 1,
                             nullptr, 0) != pdPASS) {
    commands = nullptr;
    uiSetWifiStatus("Network service could not start");
  }
}

void loop() {
  static DisplayActivity previousActivity = DisplayActivity::Visible;
  static bool quietHours = true;
  static time_t lastQuietCheck = -1;
#ifdef DESKBUDDY_WOKWI
  simButtonsTick();
#endif
#ifdef DESKBUDDY_PROFILE
  const auto uiStarted = profileClock();
#endif
#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
  if (wokeBeforeReminder() && uiCanResumeAfterAlarm() && digitalRead(0) == LOW)
    uiWakeForUser();
#endif
  const uint32_t nextUi = uiTick();
#ifdef DESKBUDDY_GOFA
  if (gofa::session.switching()) {
    if (!uiModalBusy() && !workBreakActive() && !g_timer.cdDone) restartForHud();
    hudStatus.store(-6);
    gofa::session.refuse();
  }
#endif
#ifdef DESKBUDDY_PROFILE
  profileUiTick(profileClock() - uiStarted);
  profileUiReport();
#endif
  // A failed weather worker allocation is recoverable. Confirm using the
  // display and the core network service, and let a trial boot finish first.
  const auto boot = verifyFirmwareBoot(deviceConfigReadyForBoot(), uiFlushCount() != 0, networkStarted.load());
  if (boot == FirmwareBootResult::Confirmed && !deviceConfigFinishTrialBoot())
    Serial.println("Could not save confirmed device configuration");
  const uint32_t now = millis();
  const auto activity = uiDisplayActivity(now);
  static bool wasInDetails = false;
  const bool inDetails = activity == DisplayActivity::Visible && uiViewingPrinterDetails();
  if (inDetails != wasInDetails) {
    if (inDetails || uiViewingPrinter()) jobIdRequested.store(true);
    wasInDetails = inDetails;
  }
  const bool becameVisible = activity == DisplayActivity::Visible && activity != previousActivity;
  if (becameVisible) resetAmbientPolling.store(true);
  const auto home = uiHomeView();
  const auto homeVisit = homeViewGeneration.load();
  if (homeView(homeVisit) != home)
    homeViewGeneration.store(((homeVisit & ~7U) + 8U) | static_cast<uint32_t>(home));
  const auto visit = deviceViewGeneration.load();
  if (((visit & 1U) != 0) != (activity == DisplayActivity::Visible && uiViewingDevices()))
    deviceViewGeneration.store(visit + 1);
  const auto printerVisit = printerViewGeneration.load();
  if (((printerVisit & 1U) != 0) != (activity == DisplayActivity::Visible && uiViewingPrinter()))
    printerViewGeneration.store(printerVisit + 1);
  if (activity != previousActivity) {
    displayActivity.store(activity, std::memory_order_relaxed);
    previousActivity = activity;
    wakeNetworkTask();
  }
  const bool screenVisible = activity == DisplayActivity::Visible;
  const bool periodic = now - lastSecond >= Second;
  const time_t wallTime = time(nullptr);
  if (wallTime != lastQuietCheck) {
    if (wallTime / 60 != lastQuietCheck / 60) uiAmbientMinute();
    lastQuietCheck = wallTime;
    quietHours = printerQuietHours(wallTime);
    if (quietHours) {
      soundMutePrinter();
      uiMutePrinterReminder();
    }
  }
  soundTick();
  g_timer.tick(now);

  if (g_timer.cdDone) {
    // Keep cdDone until the dialog is actually up, so a countdown that
    // finishes while another dialog is showing is not lost.
    if (uiShowReminder(5, -1, "Countdown done", "Time is up")) g_timer.cdDone = false;
  }
  if (periodic) {
    lastSecond = now;
    updateReminders();
    if (!screenVisible) uiAmbientWorkTick();
    persistUserState();
  }
  if (becameVisible || (screenVisible && periodic)) {
    uiUpdateClock();
    uiUpdateTimer();
    if (screenVisible) uiUpdateWork();
  }
  if (snapshotLock) paintNetwork(screenVisible, quietHours);
#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
  const bool timerActive = g_timer.blocksDeepSleep() || workBreakActive();
  const bool bootPending = boot == FirmwareBootResult::Pending;
  const bool queued = commands && uxQueueMessagesWaiting(commands);
  const auto requested = sleepRequested.load();
  const bool waitingForNetwork = commands && requested != NightSleepMode::None && requested != sleepGranted.load();
  const bool sleepBlocked = g_work.running || timerActive || bootPending || networkSleepReason.load() || queued || waitingForNetwork;
  statusLedUpdate(uiStatusPopupOpen(), sleepBlocked, now);
  if (!bootPending) updateNightSleep(wallTime, periodic, timerActive);
#endif
#ifdef DESKBUDDY_WOKWI
  static uint32_t lastReport = 0;
  if (now - lastReport >= 5 * Second) {
    lastReport = now;
    Serial.printf("loop ms=%lu flush=%lu maxY=%lu\n",
                  static_cast<unsigned long>(now),
                  static_cast<unsigned long>(uiFlushCount()),
                  static_cast<unsigned long>(uiFlushMaxY()));
    uiTouchDebugLog();
  }
#endif
  const uint32_t spent = millis() - now;
  const uint32_t wait = screenVisible ? 5 : std::min<uint32_t>(TouchReadScreenOffMs, nextUi > spent ? nextUi - spent : 1);
  ulTaskNotifyTake(pdTRUE, std::max<TickType_t>(1, pdMS_TO_TICKS(wait)));
}
