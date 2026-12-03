#include <Arduino.h>
#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <WiFiManager.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <sys/time.h>
#include <time.h>
#include <atomic>
#include <new>
#include <utility>
#include "device_config.h"
#include "local_preferences.h"
#include "firmware_verify.h"
#include "integration_portal.h"
#include "night_sleep.h"
#include "printer_power.h"
#include "data.h"
#include "runtime.h"
#include "profile.h"
#ifdef DESKBUDDY_WOKWI
#include "sim_buttons.h"
#endif
#include "ui.h"
#include "ui_language.h"
#include "version.h"

PrinterData g_printerCache;

namespace {
constexpr uint32_t Second = 1000;
constexpr uint32_t WeatherInterval = 15 * 60 * Second;
constexpr uint32_t AirInterval = 30 * 60 * Second;
constexpr uint32_t InternetRetry = 30 * Second;
constexpr uint32_t DailyNewsInterval = 30 * 60 * Second;
constexpr uint32_t PrinterInterval = 5 * Second;
constexpr uint32_t TuyaInterval = 3 * Second;
constexpr uint32_t PurifierInterval = 15 * Second, PurifierRetry = 60 * Second;
constexpr uint32_t DarkUiInterval = 5 * Second;
constexpr uint32_t DarkTuyaInterval = 15 * Second, DarkPurifierInterval = 60 * Second;
constexpr uint32_t PurifierConfirmDelay = 350;
constexpr unsigned PurifierConfirmAttempts = 3;
std::atomic<bool> networkStarted{false};
bool brownoutRecovery = false;
std::atomic<DisplayActivity> displayActivity{DisplayActivity::Visible};
std::atomic<UiLanguage> newsLanguage{UiLanguage::English};
#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
std::atomic<bool> sleepRequested{false}, sleepGranted{false};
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
  TuyaDoneBase = 1 << 14,  // Four consecutive bits, one per device.
  DailyNewsChanged = 1 << 18,
  NewsRefreshDone = 1 << 19,
};

struct Snapshot {
  uint32_t changes = 0;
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
  const char* newsRefreshMessage = nullptr;
  char wifiMessage[80] = "";
  char updateMessage[80] = "";
  char toast[80] = "";
  char printerAlert[96] = "";
  bool printerAlertQuiet = false;
  char printerNotice[96] = "";
  char completedFilename[72] = "";
  bool printCompletedQuiet = false;
  uint32_t idlePowerPrompt = 0;
};

QueueHandle_t commands = nullptr;
QueueHandle_t internetRequests = nullptr, internetResults = nullptr;
enum class InternetPoll : uint8_t { Weather, AirQuality, DailyNews };
// The HTTP task owns this buffer until it sends back the DailyNews result.
DailyNewsList* newsCache = nullptr;
struct InternetRequest {
  InternetPoll kind;
  NewsEdition edition;
  NewsReadHistory readHistory;
  bool manual = false;
};
struct InternetResult {
  InternetPoll kind;
  bool success = false;
  WeatherData data;
  NewsEdition edition;
  bool manual = false;
};

void internetLoop(void*) {
  for (;;) {
    InternetRequest request;
    xQueueReceive(internetRequests, &request, portMAX_DELAY);
    const auto kind = request.kind;
    InternetResult result{kind, false, {}, {}};
#ifdef DESKBUDDY_PROFILE
    const auto started = profileClock();
#endif
    if (kind == InternetPoll::DailyNews) {
      result.edition = request.edition;
      result.manual = request.manual;
      newsCache->edition = request.edition;
      newsCache->count = 0;
      result.success = fetchDailyNews(*newsCache, request.readHistory);
    } else {
      result.success = kind == InternetPoll::Weather ? fetchWeather(result.data) : fetchAirQuality(result.data);
    }
#ifdef DESKBUDDY_PROFILE
    profileNetworkPoll(kind == InternetPoll::Weather ? "weather" :
                       kind == InternetPoll::AirQuality ? "aqi" : "news", profileClock() - started);
    profileInternetReport();
#endif
    if (kind == InternetPoll::Weather) Serial.println(result.success ? "Forecast received" : "Forecast failed");
    xQueueSend(internetResults, &result, portMAX_DELAY);
  }
}
SemaphoreHandle_t snapshotLock = nullptr;
// Only the network task mutates network; only the UI loop reads mailbox copies.
Snapshot network;
Snapshot mailbox;
DailyNews* newsMailbox = nullptr;

void publish(uint32_t changes) {
  xSemaphoreTake(snapshotLock, portMAX_DELAY);
  const uint32_t pending = mailbox.changes;
  mailbox = network;
  mailbox.changes = pending | changes;
  xSemaphoreGive(snapshotLock);
}

void wifiStatus(const char* message) {
  strlcpy(network.wifiMessage, message, sizeof(network.wifiMessage));
  publish(WifiStatusChanged);
}

void updateStatus(const char* message) {
  strlcpy(network.updateMessage, message, sizeof(network.updateMessage));
  publish(UpdateStatusChanged);
}

void notify(const char* message) {
  strlcpy(network.toast, message, sizeof(network.toast));
  publish(ToastChanged);
}

void paintNetwork(bool render, bool screenVisible, bool quietHours, bool keepAlarmClear) {
  static Snapshot view;
  static uint32_t pendingPaint = 0;
  static char pendingError[96], pendingCompletion[72], pendingNotice[96];
  static bool errorQuiet = false, completionQuiet = false;
  DailyNews latestNews;

  if (xSemaphoreTake(snapshotLock, 0) != pdTRUE) return;
  const uint32_t changes = mailbox.changes;
  if (changes) {
    view = mailbox;
    mailbox.changes = 0;
  }
  const bool paintNews = render && ((pendingPaint | changes) & DailyNewsChanged) && newsMailbox;
  if (paintNews) latestNews = *newsMailbox;
  xSemaphoreGive(snapshotLock);
  pendingPaint |= changes;
  if (changes & PrinterChanged) g_printerCache = view.printer;
  if (render) {
    if (pendingPaint & WeatherChanged) uiUpdateWeather(view.weather);
    if (paintNews) uiUpdateDailyNews(latestNews);
    if (pendingPaint & NewsRefreshDone) uiFinishNewsRefresh(view.newsRefreshMessage);
    if (pendingPaint & PurifierChanged) uiUpdatePurifier(view.purifier);
    if (pendingPaint & PurifierCommandDone) uiPurifierPowerDone();
    if (pendingPaint & (PrinterChanged | LightsChanged)) uiUpdatePrinter(g_printerCache, view.plug);
    uiTuyaDone((pendingPaint >> 14) & 15);
    if (pendingPaint & LightsChanged) uiUpdateLights(view.bulb, view.switches, view.plug);
    if (pendingPaint & WifiChanged) uiSetWifi(view.ssid, view.ip, view.setupPassword);
    if (pendingPaint & WifiStatusChanged) uiSetWifiStatus(view.wifiMessage);
    if (pendingPaint & UpdateStatusChanged) uiSetUpdateStatus(view.updateMessage);
    if (pendingPaint & UpdateAvailableChanged) uiSetUpdateAvailable(view.updateAvailable);
    if (pendingPaint & ToastChanged) uiShowToast(view.toast);
    pendingPaint = 0;
  }
  if (changes & PrinterAlert) {
    strlcpy(pendingError, view.printerAlert, sizeof(pendingError));
    errorQuiet = view.printerAlertQuiet;
  }
  if (changes & PrintCompleted) {
    strlcpy(pendingCompletion, view.completedFilename, sizeof(pendingCompletion));
    completionQuiet = view.printCompletedQuiet;
  }
  if ((changes & PrinterChanged) && view.printer.ok &&
      (view.printer.jobActive || *view.printer.phase)) pendingCompletion[0] = 0;
  if (changes & PrinterNotice) strlcpy(pendingNotice, view.printerNotice, sizeof(pendingNotice));

  errorQuiet = errorQuiet || quietHours;
  completionQuiet = completionQuiet || quietHours;
  if (!keepAlarmClear && *pendingError) {
    if ((screenVisible || !errorQuiet) &&
        uiShowReminder(PrinterErrorReminder, -1, "Printer error", pendingError, !errorQuiet))
      pendingError[0] = 0;
  } else if (!keepAlarmClear && *pendingCompletion && (screenVisible || !completionQuiet) &&
             uiShowReminder(PrintCompleteReminder, -1, "Print complete", pendingCompletion, !completionQuiet)) {
    pendingCompletion[0] = 0;
  }
  const uint32_t now = millis();
  const bool printerFresh = printerSampleFresh(view.printer, now);
  if (*pendingNotice) {
    if (!printerFresh || strcmp(pendingNotice, view.printer.message) != 0) {
      pendingNotice[0] = 0;
    } else if (render && !uiModalBusy()) {
      char notice[sizeof(pendingNotice)];
      snprintf(notice, sizeof(notice), tr("Printer: %.85s"), pendingNotice);
      uiShowToast(notice);
      pendingNotice[0] = 0;
    }
  }
  const bool canOfferPowerOff = view.idlePowerPrompt &&
      plugSampleFresh(view.plug, now, PlugIdleFreshMs) && view.plug.on &&
      canTurnPlugOff(view.printer, printerFresh);
  uiSyncIdlePowerPrompt(canOfferPowerOff ? view.idlePowerPrompt : 0, screenVisible && !keepAlarmClear);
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
      server.send(200, "text/html",
          "<!doctype html><meta charset=utf-8><h1>DeskBuddy " DESKBUDDY_VERSION "</h1>"
          "<p><a href=/update>Firmware update</a></p>");
    });
    server.on("/update", HTTP_GET, [this] {
      if (!unlocked() || !localClient()) {
        server.send(403, "text/plain", "Enable Web update from the DeskBuddy Settings screen.");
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
          String("<!doctype html><meta charset=utf-8><h1>DeskBuddy firmware update</h1>"
            "<form method=post action='/update?token=") + token +
          "' enctype=multipart/form-data><input type=file name=firmware accept=.bin required>"
          "<p>Choose the signed firmware package.</p>"
          "<button>Install firmware</button></form>");
    });
    server.on("/update", HTTP_POST, [this] { finish(); }, [this] { receive(); });
  }

  bool isOpen() const { return windowOpen; }

  void stop() {
    image.abort();
    if (windowOpen) server.stop();
    windowOpen = false;
  }

  void open() {
    if (!signedFirmwareAvailable() || !deviceConfigReady()) {
      updateStatus("Signed OTA unavailable. Update via USB.");
      return;
    }
    randomAccessCode(code);
    randomAccessCode(token);
    deadline = millis() + 5 * 60 * Second;
    if (!windowOpen) server.begin();
    windowOpen = true;
    char message[80];
    snprintf(message, sizeof(message), "Username: %s\nPassword: %s (5 min)", username, code);
    // Status line only: the code already shows on the Settings page,
    // so no toast popup for it.
    updateStatus(message);
  }

  void process() {
    if (!windowOpen) return;
    if (!unlocked()) {
      stop();
      updateStatus("Web update window expired");
      return;
    }
    server.handleClient();
    // The web server parses a multipart request synchronously. If parsing
    // exited without invoking its POST handler, discard the incomplete image.
    if (writing) {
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
  bool windowOpen = false;
  bool sawFile = false, writing = false, complete = false;
  char code[6] = "";
  char token[17] = "";

  bool unlocked() const {
    return windowOpen && !due(millis(), deadline);
  }

  bool authorized() {
    return unlocked() && localClient() && server.header("Authorization").startsWith("Digest ") &&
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
        if (sawFile || upload.name != "firmware" || !validPost()) {
          image.abort();
          writing = complete = false;
          return;
        }
        sawFile = true;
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
    if (!validPost()) {
      server.send(403, "text/plain", "Open the update page and enter the current authorization code.");
      return;
    }
    const bool installed = complete && writing && image.finish();
    if (!installed) image.abort();
    writing = false;
    if (!installed) {
      const char* message = image.error() ? image.error() : "Firmware upload incomplete";
      updateStatus(message);
      server.send(400, "text/plain", message);
      return;
    }
    updateStatus("Update installed. Rebooting...");
    server.send(200, "text/plain", "Firmware installed. DeskBuddy is rebooting.");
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

ReleaseAsset githubAsset(String& version) try {
  WiFiClientSecure client;
  HTTPClient http;
  const auto& config = deviceConfig();
  String api = String("https://api.github.com/repos/") + config.githubOwner + "/" + config.githubRepo;
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setRedirectLimit(4);
  const int responseCode = beginGithubGet(client, http, api + "/releases/latest") ? http.GET() : 0;
  if (responseCode != HTTP_CODE_OK) {
    updateStatus(responseCode == HTTP_CODE_NOT_FOUND ? "No public GitHub release" : "GitHub release unavailable");
    return {};
  }
  JsonDocument filter;
  filter["tag_name"] = true;
  filter["assets"][0]["name"] = true;
  filter["assets"][0]["browser_download_url"] = true;
  filter["assets"][0]["size"] = true;
  JsonDocument response;
  if (deserializeJson(response, http.getStream(), DeserializationOption::Filter(filter))) {
    updateStatus("GitHub release unreadable");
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
  auto asset = githubAsset(version);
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
};

// A 200 response to a Range request starts a new image. A 206 may only append at the exact offset.
const char* receiveGithubFirmware(HTTPClient& http, int code, const ReleaseAsset& asset,
                                  FirmwareDownload& download, bool& retry) {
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
    retry = true;
    return "Firmware download incomplete";
  }
  return download.image.finish() ? nullptr : download.image.error();
}

const char* downloadGithubFirmware(const ReleaseAsset& asset, bool direct, FirmwareDownload& download, bool& retry) try {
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
                  ESP.getFreeHeap(), ESP.getMaxAllocHeap());
    retry = code <= 0 || code == 403 || code == 404 || code == 408 || code == 429 || code >= 500;
    return "Firmware download failed";
  }
  Serial.println("GitHub OTA refused an invalid or excessive redirect");
  return "Firmware download failed";
} catch (const std::bad_alloc&) {
  Serial.println("GitHub OTA: low memory");
  download.image.abort();
  download.received = 0;
  download.total = 0;
  retry = true;
  return "Firmware download failed";
}

void installGithubUpdate(const ReleaseAsset& asset) {
  updateStatus("Downloading firmware...");
  FirmwareDownload download;
  for (unsigned attempt = 0; attempt < 3; ++attempt) {
    bool retry = false;
    // Keep a partial transfer on the API origin, which also handles release checks.
    const bool direct = attempt != 1 || download.received != 0;
    const char* error = downloadGithubFirmware(asset, direct, download, retry);
    if (!error) {
      updateStatus("Update installed. Rebooting...");
      delay(500);
      ESP.restart();
      return;
    }
    if (!retry || attempt == 2) {
      updateStatus(error);
      return;
    }
    delay((attempt + 1) * 500);
  }
}
class NetworkService {
 public:
  void run() {
    web.begin();
    const bool wifiStarted = WiFi.mode(WIFI_STA);
    if (brownoutRecovery) WiFi.setTxPower(WIFI_POWER_8_5dBm);
    WiFi.setAutoReconnect(true);
    tuyaBegin();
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
    const char* setupMenu[] = {"wifi", "custom", "exit"};
    manager.setMenu(setupMenu, sizeof(setupMenu) / sizeof(setupMenu[0]));
    manager.setCustomMenuHTML("<form action='/deskbuddy-devices'><button>DeskBuddy devices</button></form><br>");
    manager.setWebServerCallback([this] { registerIntegrationPortal(*manager.server); });
    if (!manager.autoConnect("DeskBuddy-Setup")) {
      const auto& config = deviceConfig();
      if (*config.wifiSsid && strcmp(config.wifiSsid, "YOUR_WIFI_SSID") != 0) {
        WiFi.begin(config.wifiSsid, config.wifiPassword);
        fallbackPending = true;
        fallbackDeadline = millis() + 8 * Second;
      } else {
        openPortal();
      }
    }
#endif
    for (;;) {
      maintainConnection();
      refreshIdlePowerPrompt(millis());
      collectInternet();
      Command command;
      if (xQueueReceive(commands, &command, 0) == pdTRUE) {
#ifdef DESKBUDDY_PROFILE
        const auto started = profileClock();
        const uint32_t waited = millis() - command.queuedAt;
#endif
        handle(command);
#ifdef DESKBUDDY_PROFILE
        profileCommand(waited, profileClock() - started);
#endif
#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
      } else if (sleepRequested.load() && !portalActive() && !web.isOpen() &&
                 !githubInstallPending && !newsRefreshPending && !internetBusy && !observedPrint &&
                 !network.printer.jobActive && !*network.printer.phase) {
        // Finish network work before letting the UI task stop Wi-Fi and sleep.
        sleepGranted.store(true);
        while (sleepRequested.load()) delay(5);
        sleepGranted.store(false);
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
          if (!(newsRefreshPending && pollDailyNews()) && !uxQueueMessagesWaiting(commands) && !pollOne() &&
              !uxQueueMessagesWaiting(commands) && !pollDailyNews()) servicePrinterExtras();
        }
      }
#ifdef DESKBUDDY_PROFILE
      profileNetworkReport();
#endif
      delay(10);
    }
  }

 private:
  WebUpdate web;
  PrinterIdlePowerPrompt idlePower;
  bool online = false, observedPrint = false;
  bool lastPrinterError = false;
  char lastPrinterMessage[sizeof(network.printer.message)] = "";
  bool clockWasValid = false, mdns = false;
  uint32_t polls[5] = {};
  DisplayActivity pollingActivity = DisplayActivity::Visible;
  unsigned nextPoll = 0, nextTuya = 0;
  uint32_t purifierConfirmAt = 0;
  unsigned purifierConfirmLeft = 0;
  bool purifierTargetOn = false;
  bool internetBusy = false, printerReadback = false;
  NewsEdition lastNewsEdition;
  uint32_t nextNewsFetch = 0, nextDailyNewsCheck = 0;
  bool newsRefreshPending = false, newsFetchInProgress = false, newsFetchSucceeded = false;
  bool githubCheckPending = false, githubInstallPending = false;
  ReleaseAsset githubCandidate;

  void setUpdateAvailable(bool available) {
    network.updateAvailable = available;
    publish(UpdateAvailableChanged);
  }

  void refreshIdlePowerPrompt(uint32_t now) {
    const auto& printer = network.printer;
    const bool idle = online && !portalActive() && plugSampleFresh(network.plug, now, PlugIdleFreshMs) &&
                      network.plug.on &&
                      plugOffState(printer, printerSampleFresh(printer, now)) == PlugOffState::Idle;
    const auto prompt = idlePower.update(now, idle, printerCooledForPowerOff(printer));
    if (prompt != network.idlePowerPrompt) {
      network.idlePowerPrompt = prompt;
      publish(IdlePowerPromptChanged);
    }
  }
  uint8_t lightReadbacks = 0, tuyaInFlight = 0, powerTargetsKnown = 0, powerTargetsOn = 0;
  int bulbTimerTarget = -1;
  uint32_t bulbTimerSentAt = 0, bulbTimerReplyAt = 0, bulbTimerRetryAt = 0;
  uint32_t lastBulbExpiryPoll = 0;
  bool bulbTimerRetry = false;
  PrinterFile printerFile;
  PrinterJobId printerJob;
  uint32_t printerGeneration = 0, nextHistory = 0, nextMetadata = 0;
  PrinterMetadataStep metadataStep = PrinterMetadataStep::Lookup;
  float metadataGrams = -1, metadataTime = -1;
  int metadataLayers = -1;
#ifndef DESKBUDDY_WOKWI
  WiFiManager manager;
  bool fallbackPending = false;
  uint32_t fallbackDeadline = 0;
#endif

  bool portalActive() {
#ifdef DESKBUDDY_WOKWI
    return false;
#else
    return manager.getConfigPortalActive();
#endif
  }

  void openPortal() {
#ifdef DESKBUDDY_WOKWI
    disconnect();
    wifiStatus("Connecting to Wokwi-GUEST...");
    if (!WiFi.reconnect()) WiFi.begin("Wokwi-GUEST", "");
#else
    if (portalActive()) return;
    fallbackPending = false;
    disconnect();
    randomAccessCode(network.setupPassword);
    manager.startConfigPortal("DeskBuddy-Setup", network.setupPassword);
    if (portalActive()) {
      strlcpy(network.ssid, "DeskBuddy-Setup", sizeof(network.ssid));
      strlcpy(network.ip, WiFi.softAPIP().toString().c_str(), sizeof(network.ip));
      publish(WifiChanged);
      wifiStatus("Join DeskBuddy-Setup using the key shown above.");
    } else {
      network.setupPassword[0] = '\0';
      wifiStatus("Wi-Fi setup could not start");
    }
#endif
  }

  void disconnect() {
    if (!online) return;
    online = false;
    if (newsRefreshPending) {
      newsRefreshPending = false;
      finishNewsRefresh("Wi-Fi offline");
    }
    githubCheckPending = githubInstallPending = printerReadback = false;
    githubCandidate = {};
    setUpdateAvailable(false);
    lightReadbacks = 0;
    if (tuyaInFlight) publish(TuyaDoneBase * tuyaInFlight);
    tuyaInFlight = powerTargetsKnown = powerTargetsOn = 0;
    bulbTimerTarget = -1;
    bulbTimerRetry = false;
    web.stop();
    updateStatus("");
    if (mdns) {
      MDNS.end();
      mdns = false;
    }
    network.printer.ok = false;
    network.printer.issue = printerConfigured() ? PrinterIssue::None : PrinterIssue::NotConfigured;
    network.bulb.ok = network.switches[0].ok = network.switches[1].ok = network.plug.ok = false;
    strlcpy(network.ssid, "Offline", sizeof(network.ssid));
    strlcpy(network.ip, "--", sizeof(network.ip));
    network.purifier.online = false;
    network.purifier.sampled = network.purifier.configured;
    uint32_t changes = WifiChanged | PrinterChanged | LightsChanged | PurifierChanged;
    if (purifierConfirmLeft) {
      purifierConfirmLeft = 0;
      changes |= PurifierCommandDone;
    }
    publish(changes);
    wifiStatus("Wi-Fi disconnected");
  }

  void connect() {
    online = true;
    const uint32_t now = millis();
    for (auto& deadline : polls) deadline = now;
    strlcpy(network.ssid, WiFi.SSID().c_str(), sizeof(network.ssid));
    strlcpy(network.ip, WiFi.localIP().toString().c_str(), sizeof(network.ip));
    publish(WifiChanged);
    mdns = MDNS.begin("deskbuddy");
    const auto& config = deviceConfig();
    configTzTime(config.timeZone, config.ntpServer, "162.159.200.1", "time.google.com");
    wifiStatus("Connected");
  }

#ifndef DESKBUDDY_WOKWI
  void finishPortal(bool cancelled) {
    network.setupPassword[0] = '\0';
    if (WiFi.status() == WL_CONNECTED) {
      connect();
      if (cancelled) wifiStatus("Setup cancelled. Connected.");
      return;
    }

    strlcpy(network.ssid, "Offline", sizeof(network.ssid));
    strlcpy(network.ip, "--", sizeof(network.ip));
    publish(WifiChanged);
    wifiStatus(cancelled ? "Wi-Fi setup cancelled." : "Wi-Fi setup ended. Open Settings to retry.");
    WiFi.reconnect();
  }
#endif

  void maintainConnection() {
#ifndef DESKBUDDY_WOKWI
    if (portalActive()) {
      manager.process();
      if (portalActive()) return;
      finishPortal(false);
    }
    if (fallbackPending) {
      if (WiFi.status() == WL_CONNECTED) {
        fallbackPending = false;
      } else if (due(millis(), fallbackDeadline)) {
        openPortal();
        return;
      }
    }
#endif
    if (WiFi.status() == WL_CONNECTED && !online) connect();
    else if (WiFi.status() != WL_CONNECTED && online) disconnect();
  }

  void applyCachedMetadata(PrinterData& data) const {
    data.modelGrams = metadataGrams;
    data.estTime = metadataTime;
    if (data.totalLayer <= 0) data.totalLayer = metadataLayers;
  }

  void resetPrinterJob() {
    printerJob = {};
    metadataGrams = metadataTime = -1;
    metadataLayers = -1;
    metadataStep = PrinterMetadataStep::Lookup;
    nextHistory = nextMetadata = millis();
  }

  void acceptPrinter(PrinterData& current, PrinterFile&& file) {
    uint32_t changes = PrinterChanged;
    const bool sameObservedJob = observedPrint && !strcmp(current.filename, network.printer.filename);
    if (sameObservedJob && strcmp(current.state, "complete") == 0) {
      strlcpy(network.completedFilename, strcmp(current.filename, "--") != 0
                 ? current.filename : "Print complete", sizeof(network.completedFilename));
      network.printCompletedQuiet = printerQuietHours(time(nullptr));
      changes |= PrintCompleted;
    }
    observedPrint = current.jobActive || (current.completionPending && sameObservedJob);
    if (current.jobActive && file.path.length()) {
      const auto& previous = network.printer;
      if (!previous.session || file.path != printerFile.path || file.size != printerFile.size ||
          (file.eventTime >= 0 && printerFile.eventTime >= 0 && file.eventTime < printerFile.eventTime) ||
          (current.totalDuration >= 0 && current.totalDuration + 1.0f < previous.totalDuration)) {
        resetPrinterJob();
        if (++printerGeneration == 0) ++printerGeneration;
      }
      current.session = printerGeneration;
      current.cancelReady = *printerJob.id;
      applyCachedMetadata(current);
    } else {
      resetPrinterJob();
    }
    printerFile = std::move(file);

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

  bool pollPrinter() {
    PrinterData current;
    PrinterFile file;
    const uint32_t requestedAt = millis();
#ifdef DESKBUDDY_PROFILE
    const auto started = profileClock();
#endif
    const bool received = fetchPrinter(current, file);
#ifdef DESKBUDDY_PROFILE
    profileNetworkPoll("printer_poll", profileClock() - started);
#endif
    current.updatedMs = requestedAt;
    if (received && printerSampleFresh(current, millis())) {
      acceptPrinter(current, std::move(file));
      return true;
    }
    if (received) current = {};
    if (network.printer.ok || network.printer.issue != current.issue) {
      network.printer = current;
      printerFile = {};
      resetPrinterJob();
      publish(PrinterChanged);
    }
    return false;
  }

  void servicePrinterExtras() {
    auto& data = network.printer;
    const uint32_t now = millis();
    if (!data.session || !printerSampleFresh(data, now)) return;
    if (!*printerJob.id && due(now, nextHistory)) {
      if (fetchActiveJobId(printerFile.path, printerJob)) {
        data.cancelReady = true;
        publish(PrinterChanged);
      }
      nextHistory = millis() + 30 * Second;
      return;
    }
    const bool incomplete = metadataGrams < 0 || metadataTime <= 0 || data.totalLayer <= 0;
    if (!incomplete || !due(now, nextMetadata)) return;
    fetchPrinterMetadata(printerFile.path, data, metadataStep);
    metadataGrams = data.modelGrams;
    metadataTime = data.estTime;
    metadataLayers = data.totalLayer;
    if (metadataStep == PrinterMetadataStep::Lookup) {
      metadataStep = PrinterMetadataStep::Tail;
      nextMetadata = millis();
    } else {
      metadataStep = PrinterMetadataStep::Lookup;
      nextMetadata = millis() + 60 * Second;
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

    resetPrinterJob();
    if (++printerGeneration == 0) ++printerGeneration;
    network.printer.session = printerGeneration;
    network.printer.cancelReady = false;
    publish(PrinterChanged);
    return false;
  }

  void finishNewsRefresh(const char* message) {
    network.newsRefreshMessage = message;
    publish(NewsRefreshDone);
  }

  NewsEdition currentNewsEdition() const {
    const time_t wall = time(nullptr);
    std::tm local{};
    if (wall < ClockValidSince || !localtime_r(&wall, &local)) return {};
    return newsEdition(local, newsLanguage.load(std::memory_order_relaxed));
  }

  bool selectUnreadNews(const NewsEdition& date) {
    if (newsFetchInProgress || !newsCache || !(newsCache->edition == date)) return false;
    xSemaphoreTake(snapshotLock, portMAX_DELAY);
    const uint32_t current = newsMailbox->edition == date ? newsMailbox->article : 0;
    const auto* article = newsCache->nextUnread(newsReadHistory, current);
    if (article) {
      *newsMailbox = *article;
      mailbox.changes |= DailyNewsChanged;
    }
    xSemaphoreGive(snapshotLock);
    return article != nullptr;
  }

  void collectInternet() {
    if (!internetBusy) return;
    InternetResult result;
    if (xQueueReceive(internetResults, &result, 0) != pdTRUE) return;
    internetBusy = false;
    if (result.kind == InternetPoll::DailyNews) newsFetchInProgress = false;
    if (!online) {
      if (result.manual) finishNewsRefresh("Wi-Fi offline");
      return;
    }
    if (result.kind == InternetPoll::DailyNews) {
      if (!(result.edition == currentNewsEdition())) {
        if (result.manual) finishNewsRefresh(nullptr);
        return;
      }
      lastNewsEdition = result.edition;
      newsFetchSucceeded = result.success;
      nextNewsFetch = millis() + (result.success ? DailyNewsInterval : 5 * 60 * Second);
      const bool unread = result.success && (result.manual || !newsMailbox->article ||
                          !(newsMailbox->edition == lastNewsEdition)) && selectUnreadNews(lastNewsEdition);
      xSemaphoreTake(snapshotLock, portMAX_DELAY);
      const bool sameEdition = newsMailbox->edition == lastNewsEdition;
      if (!sameEdition || (!newsMailbox->article && newsCache->count)) {
        *newsMailbox = newsCache->count ? newsCache->articles[0] : DailyNews{lastNewsEdition};
        mailbox.changes |= DailyNewsChanged;
      }
      const bool hasNews = newsMailbox->article;
      xSemaphoreGive(snapshotLock);
      if (result.manual) {
        const char* message = !result.success ? "Could not load news" :
                              unread ? nullptr : hasNews ? "No unread news today" : "No matching news";
        finishNewsRefresh(message);
      }
      return;
    }
    auto& cached = network.weather;
    const bool forecast = result.kind == InternetPoll::Weather;
    if (!result.success) {
      polls[forecast ? 0 : 1] = millis() + InternetRetry;
      return;
    }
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

  bool requestInternet(const InternetRequest& request) {
    if (internetBusy || githubCheckPending || githubInstallPending || !internetRequests) return false;
    internetBusy = xQueueSend(internetRequests, &request, 0) == pdTRUE;
    return internetBusy;
  }

  bool pollDailyNews() {
    const bool manual = newsRefreshPending;
    if (!newsMailbox || !newsCache || (!manual && pollingActivity != DisplayActivity::Visible)) return false;
    const uint32_t now = millis();
    if (!manual && !due(now, nextDailyNewsCheck)) return false;
    nextDailyNewsCheck = now + Second;
    const auto date = currentNewsEdition();
    if (!date.year) {
      if (manual) {
        newsRefreshPending = false;
        finishNewsRefresh("Wait for network time to sync");
      }
      return false;
    }
    if (manual && selectUnreadNews(date)) {
      newsRefreshPending = false;
      finishNewsRefresh(nullptr);
      return true;
    }
    if (internetBusy) return false;
    const bool sameEdition = lastNewsEdition == date;
    const bool hasNews = newsMailbox->edition == date && newsMailbox->article;
    InternetRequest request{InternetPoll::DailyNews, date, {}, manual};
    xSemaphoreTake(snapshotLock, portMAX_DELAY);
    request.readHistory = newsReadHistory;
    xSemaphoreGive(snapshotLock);
    const bool limitReached = request.readHistory.limitReached(date);
    if (sameEdition && (limitReached || !due(now, nextNewsFetch))) {
      if (manual) {
        newsRefreshPending = false;
        finishNewsRefresh(hasNews || limitReached ? "No unread news today" :
                          newsFetchSucceeded ? "No matching news" : "Could not load news");
      }
      return false;
    }
    if (!manual && newsCache->edition == date &&
        newsCache->nextUnread(request.readHistory, hasNews ? newsMailbox->article : 0)) return false;
    if (!requestInternet(request)) return false;
    newsFetchInProgress = true;
    newsRefreshPending = false;
    return true;
  }

  template<typename State, typename Read>
  void readLight(State& state, Read&& read) {
    auto next = state;
    next.ok = read(next);
    if (!next.ok && !state.ok) return;
    state = next;
    publish(LightsChanged);
  }

  void pollLight(unsigned device) {
    switch (device) {
      case 0: readLight(network.bulb, tuyaGetBulb); break;
      case 1: readLight(network.switches[0], [](SwitchState& s) { return tuyaGetSwitch(0, s); }); break;
      case 2: readLight(network.switches[1], [](SwitchState& s) { return tuyaGetSwitch(1, s); }); break;
      case 3: {
        PlugState next;
        tuyaGetPlug(next);
        if (next.ok || network.plug.ok) {
          network.plug = next;
          publish(LightsChanged);
        }
        break;
      }
    }
  }

  PurifierData readPurifier() {
    PurifierData sample;
    sample.configured = sample.sampled = true;
    strlcpy(sample.name, network.purifier.name, sizeof(sample.name));
    sample.online = fetchPurifier(sample);
    return sample;
  }

  uint32_t purifierPollInterval() const {
    if (!network.purifier.online) return PurifierRetry;
    return pollingActivity == DisplayActivity::Visible ? PurifierInterval : DarkPurifierInterval;
  }

  bool pollOne() {
    const uint32_t now = millis();
    const auto activity = displayActivity.load(std::memory_order_relaxed);
    if (activity != pollingActivity) {
      if (activity == DisplayActivity::Visible) {
        polls[2] = polls[3] = polls[4] = now;
        nextTuya = 3;
      } else if (activity == DisplayActivity::Dark) {
        polls[3] = now + DarkTuyaInterval;
        polls[4] = now + DarkPurifierInterval;
      } else {
        // Keep the printer's smart plug sampled without polling the lights.
        nextTuya = 3;
      }
      pollingActivity = activity;
    }
    if (printerReadback || due(now, polls[2])) {
      printerReadback = false;
      pollPrinter();
      polls[2] = millis() + PrinterInterval;
      return true;
    }
    if (lightReadbacks) {
      for (unsigned device = 0; device < 4; ++device) {
        if (!(lightReadbacks & (1U << device))) continue;
        const uint32_t readAt = millis();
        if (device == 0 && bulbTimerRetry && !due(readAt, bulbTimerRetryAt)) continue;
        lightReadbacks &= ~(1U << device);
        pollLight(device);
        finishTuyaReadback(device, readAt);
        return true;
      }
    }
    const auto& bulb = network.bulb;
    if (!(lightReadbacks & 1) && bulb.ok && bulb.countdownSeconds > 0 &&
        now - lastBulbExpiryPoll >= TuyaInterval &&
        now - bulb.sampledMs >= static_cast<uint32_t>(bulb.countdownSeconds) * Second) {
      lastBulbExpiryPoll = now;
      const bool expectedOff = bulb.on;
      pollLight(0);
      if (expectedOff && bulb.ok && bulb.on && bulb.countdownSeconds == 0)
        notify("Timer ended; bulb still on");
      return true;
    }
    if (purifierConfirmLeft && due(now, purifierConfirmAt)) {
      const auto sample = readPurifier();
      --purifierConfirmLeft;
      const bool confirmed = sample.online && sample.on == static_cast<int>(purifierTargetOn);
      if (confirmed || !purifierConfirmLeft) {
        purifierConfirmLeft = 0;
        network.purifier = sample;
        polls[4] = millis() + purifierPollInterval();
        publish(PurifierChanged | PurifierCommandDone);
        if (!confirmed) notify("Purifier power not confirmed");
      } else purifierConfirmAt = millis() + PurifierConfirmDelay;
      return true;
    }
    const bool clockValid = clockReady();
    if (clockValid && !clockWasValid) {
      Serial.println("Clock synchronized");
      polls[0] = polls[1] = now;
      publish(WifiChanged);
    }
    clockWasValid = clockValid;
    const uint32_t tuyaInterval = activity == DisplayActivity::Visible ? TuyaInterval :
                                  activity == DisplayActivity::Dark ? DarkTuyaInterval : 4 * DarkTuyaInterval;
    const uint32_t intervals[] = {WeatherInterval, AirInterval, PrinterInterval, tuyaInterval, purifierPollInterval()};
    constexpr unsigned count = sizeof(intervals) / sizeof(intervals[0]);
    for (unsigned offset = 0; offset < count; ++offset) {
      const unsigned index = (nextPoll + offset) % count;
      if (index == 2 || !due(now, polls[index])) continue;
#ifndef DESKBUDDY_WOKWI
      if (index < 2 && !clockValid) continue;
#endif
      if (index < 2) {
        const auto kind = index == 0 ? InternetPoll::Weather : InternetPoll::AirQuality;
        if (!requestInternet({kind, {}, {}})) continue;
      } else if (index == 3) {
        pollLight(nextTuya);
        if (activity != DisplayActivity::ExtendedDark) nextTuya = (nextTuya + 1) % 4;
      } else {
        if (activity == DisplayActivity::ExtendedDark || !network.purifier.configured || purifierConfirmLeft) continue;
        network.purifier = readPurifier();
        publish(PurifierChanged);
      }
      nextPoll = (index + 1) % count;
      polls[index] = millis() + (index == 4 ? purifierPollInterval() : intervals[index]);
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
      if (!confirmed && !bulbTimerRetry) {
        bulbTimerRetry = true;
        bulbTimerRetryAt = millis() + 400;
        lightReadbacks |= bit;
        return;
      }
      if (bulb.ok && !confirmed) notify("Off timer not confirmed");
      bulbTimerTarget = -1;
      bulbTimerRetry = false;
    }
    if (!onlineNow[device]) notify("Device did not respond");
    else if ((powerTargetsKnown & bit) && on[device] != bool(powerTargetsOn & bit))
      notify("Power change not confirmed");
    tuyaInFlight &= ~bit;
    powerTargetsKnown &= ~bit;
    publish((TuyaDoneBase << device) | LightsChanged);
  }

  void handle(const Command& command) {
    const int device = tuyaCommandDevice(command.action, command.a);
    handleAction(command);
    if (device < 0) return;
    const uint8_t bit = 1U << device;
    if (!(lightReadbacks & bit)) {
      publish((TuyaDoneBase << device) | LightsChanged);
      return;
    }
    tuyaInFlight |= bit;
    const bool isSwitch = command.action == NetworkAction::SwitchPower;
    if (isSwitch || command.action == NetworkAction::BulbPower || command.action == NetworkAction::PlugPower) {
      powerTargetsKnown |= bit;
      if (isSwitch ? command.b : command.a) powerTargetsOn |= bit;
      else powerTargetsOn &= ~bit;
    }
  }

  void handleAction(const Command& command) {
    using Action = NetworkAction;
    if (command.action == Action::RefreshDailyNews) {
      const auto date = currentNewsEdition();
      if (newsMailbox && date.year && selectUnreadNews(date)) finishNewsRefresh(nullptr);
      else if (!online || portalActive()) finishNewsRefresh("Wi-Fi offline");
      else if (!newsMailbox || !newsCache || !internetRequests) finishNewsRefresh("Could not load news");
      else newsRefreshPending = true;
      return;
    }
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
      if (command.action == Action::PurifierPower) publish(PurifierCommandDone);
      if (command.action == Action::GithubCheckUpdate || command.action == Action::GithubInstallUpdate ||
          command.action == Action::EnableWebUpdate) updateStatus("Connect to Wi-Fi first.");
      else notify("Wi-Fi offline");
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
          notify("Off timer request expired or invalid");
          return;
        }
        pollLight(0);
        if (!network.bulb.ok) {
          notify("Bulb did not respond");
          return;
        }
        if (network.bulb.countdownSeconds < 0 || (command.a > 0 && !network.bulb.on)) {
          notify(network.bulb.countdownSeconds < 0 ? "Bulb timer unavailable" : "Turn on the bulb first");
          return;
        }
        if (millis() - command.queuedAt >= 5 * Second) {
          notify("Off timer request expired");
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
      case Action::PlugPower:
        if (plugCommandExpired(millis(), command.queuedAt)) {
          notify("Plug command expired");
          return;
        }
        if (command.a == 0) {
          const bool fresh = pollPrinter();
          if (!canTurnPlugOff(network.printer, fresh)) {
            notify("Power kept on: idle and cool readings required");
            return;
          }
          if (plugCommandExpired(millis(), command.queuedAt)) {
            notify("Plug command expired");
            return;
          }
        }
        success = tuyaSetPlug(command.a != 0);
        light = 3;
        break;
      case Action::PrinterIdlePowerReply: {
        if (!command.idlePowerPrompt || command.idlePowerPrompt != network.idlePowerPrompt) {
          if (command.a) notify("Plug stays on: idle status changed");
          return;
        }
        if (!command.a) {
          idlePower.defer(command.idlePowerPrompt, millis());
          refreshIdlePowerPrompt(millis());
          notify("Will remind again after 30 min idle");
          return;
        }
        if (plugCommandExpired(millis(), command.queuedAt)) {
          idlePower.defer(command.idlePowerPrompt, millis());
          refreshIdlePowerPrompt(millis());
          notify("Plug command expired");
          return;
        }
        const bool fresh = pollPrinter();
        const auto now = millis();
        refreshIdlePowerPrompt(now);
        if (!fresh || !idlePower.defer(command.idlePowerPrompt, now)) {
          notify("Plug stays on: printer not idle or still hot");
          return;
        }
        refreshIdlePowerPrompt(now);
        if (plugCommandExpired(now, command.queuedAt)) {
          notify("Plug command expired");
          return;
        }
        success = tuyaSetPlug(false);
        if (success) notify("Printer power off requested");
        light = 3;
        break;
      }
      case Action::PurifierPower:
        if (!network.purifier.configured) {
          publish(PurifierCommandDone);
          notify("Purifier not configured");
          return;
        }
        if (setPurifierPower(command.a != 0)) {
          purifierTargetOn = command.a != 0;
          purifierConfirmLeft = PurifierConfirmAttempts;
          purifierConfirmAt = millis() + PurifierConfirmDelay;
        } else {
          polls[4] = millis() + PurifierConfirmDelay;
          publish(PurifierCommandDone);
          notify("Purifier did not accept the command");
        }
        return;
      case Action::PrinterPause:
        if (!validatePause(command)) {
          notify("Pause expired or print job changed");
          return;
        }
        printerResponse = printerPost("/printer/print/pause");
        printer = true;
        break;
      case Action::PrinterResume:
        if (!validatePrinterJob(command) || strcmp(network.printer.state, "paused") != 0) {
          notify("Resume expired or paused job changed");
          return;
        }
        printerResponse = printerPost("/printer/print/resume");
        printer = true;
        break;
      case Action::PrinterCancel:
        if (!validatePrinterJob(command)) {
          notify("Cancel expired or print job changed");
          return;
        }
        printerResponse = printerPost("/printer/print/cancel");
        printer = true;
        break;
      case Action::GithubCheckUpdate:
        if (!githubInstallPending) githubCheckPending = true;
        return;
      case Action::GithubInstallUpdate:
        if (deviceConfigAllowsGithubOta() && signedFirmwareAvailable() && !githubCheckPending && githubCandidate.url.length()) {
          githubInstallPending = true;
        }
        return;
      case Action::EnableWebUpdate: web.open(); return;
      case Action::WifiSetup: case Action::WifiCancelSetup: case Action::RefreshDailyNews: return;
    }
    if (printer) {
      if (printerResponse == HTTP_CODE_UNAUTHORIZED || printerResponse == HTTP_CODE_FORBIDDEN)
        notify("Moonraker authorization failed");
      else if (printerResponse < 200 || printerResponse >= 300) notify("Printer did not accept the command");
    } else if (!success) notify("Device did not accept the command");
    if (light >= 0) lightReadbacks |= 1U << light;
    if (printer) printerReadback = true;
  }
};

void networkLoop(void*) {
  static NetworkService services;
  services.run();
}
}  // namespace

void rememberDailyNewsRead(const DailyNews& news) {
  if (!snapshotLock || !news.article) return;
  xSemaphoreTake(snapshotLock, portMAX_DELAY);
  const bool firstRead = !newsReadHistory.contains(news.edition, news.article);
  if (firstRead) newsReadHistory.mark(news.edition, news.article);
  xSemaphoreGive(snapshotLock);
  if (firstRead) persistUserState();
}

bool networkRequest(NetworkAction action, int a, int b, int c) {
  if (action == NetworkAction::PrinterPause || action == NetworkAction::PrinterCancel ||
      action == NetworkAction::PrinterResume || action == NetworkAction::PrinterIdlePowerReply) return false;
  const Command command{action, a, b, c, millis()};
  return commands && xQueueSend(commands, &command, 0) == pdTRUE;
}
bool networkRequestForPrint(NetworkAction action, uint32_t session) {
  if (action != NetworkAction::PrinterPause && action != NetworkAction::PrinterCancel &&
      action != NetworkAction::PrinterResume) return false;
  const Command command{action, 0, 0, 0, millis(), session};
  return session && commands && xQueueSend(commands, &command, 0) == pdTRUE;
}

bool networkReplyToIdlePower(bool turnOff, uint32_t prompt) {
  const Command command{NetworkAction::PrinterIdlePowerReply, turnOff, 0, 0, millis(), 0, prompt};
  return prompt && commands && xQueueSend(commands, &command, 0) == pdTRUE;
}

namespace {
uint32_t lastSecond = 0;
#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
void updateNightSleep(DisplayActivity activity, time_t wallTime, uint32_t now, bool periodic) {
  static NightSleepPlan plan;
  static uint32_t retryAt = 0;
  const bool canSleep = activity == DisplayActivity::ExtendedDark ||
                        (activity == DisplayActivity::Dark && resumingSleepAfterAlarm(wallTime));
  if (!nightSleepSettings.enabled || !canSleep || uiModalBusy() ||
      g_timer.cdLeftSec > 0 || g_timer.cdDone || g_timer.swRunning || (retryAt && !due(now, retryAt))) {
    sleepRequested.store(false);
    return;
  }
  retryAt = 0;
  if (periodic) {
    plan = planNightSleep(wallTime);
    sleepRequested.store(plan.wakeAt != 0);
  }
  if (sleepRequested.load() && sleepGranted.load()) {
    persistUserState(true);
    enterNightSleep(plan);
    sleepRequested.store(false);
    retryAt = millis() + 30 * Second;
  }
}
#endif

void updateReminders(bool keepAlarmClear) {
  if (!uiModalBusy() || uiQuietPrinterReminderShowing() || uiIdlePowerReminderShowing()) {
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
  }
  switch (workTick1s(keepAlarmClear || (uiModalBusy() && !uiIdlePowerReminderShowing()))) {
    case 1:
      uiShowReminder(1, -1, "Drink water", "1 glass - 250 ml");
      break;
    case 2:
      uiShowReminder(2, -1, "Move break", "Walk 5 min - stand up, stretch");
      break;
    case 3:
      uiShowReminder(3, -1, "Rest eyes", "Look far away for 20 seconds");
      break;
    case 4: {
      const int i = g_work.medEventSlot;
      if (i < 0 || i >= WORK_MED_MAX) break;
      char label[40];
      snprintf(label, sizeof(label), tr("Dose %d - %02d:%02d"),
               i + 1, g_work.meds[i].hour, g_work.meds[i].minute);
      uiShowReminder(g_work.medEventMissed ? MissedMedicineReminder : 4, i,
                     g_work.medEventMissed ? "Missed reminder" : "Medicine", label);
      break;
    }
  }
}
}  // namespace

void setup() {
  Serial.begin(115200);
  const auto resetReason = esp_reset_reason();
  brownoutRecovery = resetReason == ESP_RST_BROWNOUT;
  const bool watchdogReset = resetReason == ESP_RST_TASK_WDT ||
                             resetReason == ESP_RST_INT_WDT || resetReason == ESP_RST_WDT;
  Serial.printf("DeskBuddy " DESKBUDDY_VERSION " reset=%d watchdog=%s\n",
                static_cast<int>(resetReason), watchdogReset ? "yes" : "no");
  Serial.println(firmwareBoardMarker());
  deviceConfigBegin();
  if (!printerConfigured()) network.printer.issue = PrinterIssue::NotConfigured;
  network.purifier.configured = purifierConfigured();
  if (*purifierConfig().name)
    strlcpy(network.purifier.name, purifierConfig().name, sizeof(network.purifier.name));
  setenv("TZ", deviceConfig().timeZone, 1);
  tzset();
  loadUserState();
#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
  const bool nightWake = restoreNightSleep();
#else
  const bool nightWake = false;
#endif
  uiBegin();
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
  uiTick();
  if (!brownoutRecovery && !nightWake) beepTouch();

  snapshotLock = xSemaphoreCreateMutex();
  newsMailbox = new (std::nothrow) DailyNews;
  newsCache = new (std::nothrow) DailyNewsList;
  commands = xQueueCreate(8, sizeof(Command));
  newsLanguage.store(uiLanguage, std::memory_order_relaxed);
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
  static uint32_t lastDarkPaint = 0;
#ifdef DESKBUDDY_WOKWI
  simButtonsTick();
#endif
#ifdef DESKBUDDY_PROFILE
  const auto uiStarted = profileClock();
#endif
  uiTick();
  newsLanguage.store(uiLanguage, std::memory_order_relaxed);
#ifdef DESKBUDDY_PROFILE
  profileUiTick(profileClock() - uiStarted);
  profileUiReport();
#endif
  verifyFirmwareBoot(deviceConfigReady() && networkStarted.load() && internetRequests && uiFlushCount());
  const uint32_t now = millis();
  const auto activity = uiDisplayActivity(now);
  const bool becameVisible = activity == DisplayActivity::Visible && activity != previousActivity;
  if (activity != previousActivity) {
    displayActivity.store(activity, std::memory_order_relaxed);
    previousActivity = activity;
    lastDarkPaint = now;
  }
  const bool screenVisible = activity == DisplayActivity::Visible;
  const bool periodic = now - lastSecond >= Second;
  const bool darkPaint = activity == DisplayActivity::Dark && now - lastDarkPaint >= DarkUiInterval;
  if (darkPaint) lastDarkPaint = now;
  const time_t wallTime = time(nullptr);
#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
  const bool keepAlarmClear = nightAlarmImminent(wallTime) || (!screenVisible && resumingSleepAfterAlarm(wallTime));
#else
  const bool keepAlarmClear = false;
#endif
  if (wallTime != lastQuietCheck) {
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
    updateReminders(keepAlarmClear);
    persistUserState();
  }
  if (becameVisible || (screenVisible && periodic) || darkPaint) {
    uiUpdateClock();
    uiUpdateTimer();
    uiUpdateWork();
  }
  if (snapshotLock) paintNetwork(screenVisible || darkPaint, screenVisible, quietHours, keepAlarmClear);
#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
  updateNightSleep(uiDisplayActivity(millis()), wallTime, now, periodic);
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
  delay(5);
}
