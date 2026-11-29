#include <Arduino.h>
#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <WiFiManager.h>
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
#include "firmware_verify.h"
#include "integration_portal.h"
#include "printer_power.h"
#include "data.h"
#include "runtime.h"
#include "profile.h"
#ifdef DESKBUDDY_WOKWI
#include "sim_buttons.h"
#endif
#include "ui.h"
#include "version.h"

PrinterData g_printerCache;

namespace {
constexpr uint32_t Second = 1000;
constexpr uint32_t WeatherInterval = 15 * 60 * Second;
constexpr uint32_t AirInterval = 30 * 60 * Second;
constexpr uint32_t InternetRetry = 30 * Second;
constexpr uint32_t PrinterInterval = 5 * Second;
constexpr uint32_t TuyaInterval = 3 * Second;
constexpr uint32_t PurifierInterval = 15 * Second, PurifierRetry = 60 * Second;
constexpr uint32_t PurifierConfirmDelay = 350;
constexpr unsigned PurifierConfirmAttempts = 3;
std::atomic<bool> networkStarted{false};

struct Command {
  NetworkAction action;
  int a, b, c;
  uint32_t queuedAt;
  uint32_t printerSession = 0;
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
  char wifiMessage[80] = "";
  char updateMessage[80] = "";
  char toast[80] = "";
  char printerAlert[96] = "";
  char printerNotice[96] = "";
  char completedFilename[72] = "";
};

QueueHandle_t commands = nullptr;
QueueHandle_t internetRequests = nullptr, internetResults = nullptr;
enum class InternetPoll : uint8_t { Weather, AirQuality };
struct InternetResult {
  InternetPoll kind;
  bool success;
  WeatherData data;
};

void internetLoop(void*) {
  InternetPoll kind;
  for (;;) {
    xQueueReceive(internetRequests, &kind, portMAX_DELAY);
    InternetResult result{kind, false, {}};
#ifdef DESKBUDDY_PROFILE
    const auto started = profileClock();
#endif
    result.success = kind == InternetPoll::Weather ? fetchWeather(result.data) : fetchAirQuality(result.data);
#ifdef DESKBUDDY_PROFILE
    profileNetworkPoll(kind == InternetPoll::Weather ? "weather" : "aqi", profileClock() - started);
    profileInternetReport();
#endif
    xQueueSend(internetResults, &result, portMAX_DELAY);
  }
}
SemaphoreHandle_t snapshotLock = nullptr;
// Only the network task mutates network; only the UI loop reads mailbox copies.
Snapshot network;
Snapshot mailbox;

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

void paintNetwork() {
  static Snapshot view;
  static char pendingError[96], pendingCompletion[72], pendingNotice[96];

  if (xSemaphoreTake(snapshotLock, 0) != pdTRUE) return;
  const uint32_t changes = mailbox.changes;
  if (changes) {
    view = mailbox;
    mailbox.changes = 0;
  }
  xSemaphoreGive(snapshotLock);
  if (changes & WeatherChanged) uiUpdateWeather(view.weather);
  if (changes & PurifierChanged) uiUpdatePurifier(view.purifier);
  if (changes & PurifierCommandDone) uiPurifierPowerDone();
  if (changes & (PrinterChanged | LightsChanged)) {
    g_printerCache = view.printer;
    uiUpdatePrinter(g_printerCache, view.plug);
  }
  if (changes & LightsChanged) uiUpdateLights(view.bulb, view.switches, view.plug);
  if (changes & WifiChanged) uiSetWifi(view.ssid, view.ip, view.setupPassword);
  if (changes & WifiStatusChanged) uiSetWifiStatus(view.wifiMessage);
  if (changes & UpdateStatusChanged) uiSetUpdateStatus(view.updateMessage);
  if (changes & UpdateAvailableChanged) uiSetUpdateAvailable(view.updateAvailable);
  if (changes & ToastChanged) uiShowToast(view.toast);
  if (changes & PrinterAlert) strlcpy(pendingError, view.printerAlert, sizeof(pendingError));
  if (changes & PrintCompleted) strlcpy(pendingCompletion, view.completedFilename, sizeof(pendingCompletion));
  if (changes & PrinterNotice) strlcpy(pendingNotice, view.printerNotice, sizeof(pendingNotice));

  if (*pendingError && uiShowReminder(7, -1, "Printer error", pendingError)) {
    pendingError[0] = 0;
  } else if (!*pendingError && *pendingCompletion &&
             uiShowReminder(PrintCompleteReminder, -1, "Print complete", pendingCompletion)) {
    pendingCompletion[0] = 0;
  }
  if (!uiModalBusy() && *pendingNotice) {
    uiShowToast(pendingNotice);
    pendingNotice[0] = 0;
  }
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
    snprintf(message, sizeof(message), "Web update code: %s (5 min)", code);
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
  WebServer server{80};
  SignedFirmware image;
  uint32_t deadline = 0;
  bool windowOpen = false;
  bool sawFile = false, writing = false, complete = false;
  char code[17] = "";
  char token[17] = "";

  bool unlocked() const {
    return windowOpen && !due(millis(), deadline);
  }

  bool authorized() {
    return unlocked() && localClient() && server.header("Authorization").startsWith("Digest ") &&
           server.authenticate("deskbuddy", code);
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
};

int githubGet(WiFiClientSecure& client, HTTPClient& http, const String& url) {
  if (!url.startsWith("https://")) return 0;
  client.useBuiltinCACertBundle();
  client.setHandshakeTimeout(10);
  http.useHTTP10(true);
  http.setConnectTimeout(4000);
  http.setTimeout(8000);
  http.setUserAgent("DeskBuddy/" DESKBUDDY_VERSION);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setRedirectLimit(4);
  return http.begin(client, url) ? http.GET() : 0;
}

ReleaseAsset githubAsset(String& version) {
  WiFiClientSecure client;
  HTTPClient http;
  const auto& config = deviceConfig();
  String api = String("https://api.github.com/repos/") + config.githubOwner + "/" +
               config.githubRepo + "/releases/latest";
  const int responseCode = githubGet(client, http, api);
  if (responseCode != HTTP_CODE_OK) {
    updateStatus(responseCode == HTTP_CODE_NOT_FOUND ? "No public GitHub release" : "GitHub release unavailable");
    return {};
  }
  JsonDocument filter;
  filter["tag_name"] = true;
  filter["assets"][0]["name"] = true;
  filter["assets"][0]["browser_download_url"] = true;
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
      return {String(asset["browser_download_url"] | ""), latest};
    }
  }
  updateStatus("No compatible firmware in this release");
  return {};
#endif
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

void installGithubUpdate(const ReleaseAsset& asset) {
  updateStatus("Downloading firmware...");
  WiFiClientSecure client;
  HTTPClient http;
  if (githubGet(client, http, asset.url) != HTTP_CODE_OK) {
    updateStatus("Firmware download failed");
    return;
  }
  const int length = http.getSize();
  if (length <= 0) {
    updateStatus("Firmware size rejected");
    return;
  }
  auto& stream = http.getStream();
  uint8_t buffer[1024];
  int remaining = length;
  SignedFirmware image;
  image.begin(length, &asset.version);
  const uint32_t deadline = millis() + 3 * 60 * Second;
  uint32_t idleDeadline = millis() + 10 * Second;
  while (remaining && !due(millis(), deadline) && !due(millis(), idleDeadline)) {
    const int available = stream.available();
    if (!available) {
      if (!stream.connected()) break;
      delay(10);
      continue;
    }
    const int limit = min(remaining, min(available, static_cast<int>(sizeof(buffer))));
    const int count = stream.read(buffer, limit);
    if (count <= 0 || !image.write(buffer, count)) break;
    remaining -= count;
    idleDeadline = millis() + 10 * Second;
    delay(1);
  }
  if (remaining || !image.finish()) {
    image.abort();
    updateStatus(image.error() ? image.error() : "Firmware download incomplete");
    return;
  }
  updateStatus("Update installed. Rebooting...");
  delay(500);
  ESP.restart();
}
class NetworkService {
 public:
  void run() {
    web.begin();
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    tuyaBegin();
    dailyEnergyBegin();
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
    networkStarted.store(true);
    for (;;) {
      maintainConnection();
      const uint32_t now = millis();
      if (now - lastEnergyRefresh >= Second) {
        lastEnergyRefresh = now;
        if (dailyEnergyRefresh(network.plug)) publish(LightsChanged);
      }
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
      delay(10);
    }
  }

 private:
  WebUpdate web;
  bool online = false, observedPrint = false;
  bool lastPrinterError = false;
  char lastPrinterMessage[sizeof(network.printer.message)] = "";
  bool timeStarted = false, clockWasValid = false, mdns = false;
  uint32_t polls[5] = {};
  uint32_t lastEnergyRefresh = 0;
  unsigned nextPoll = 0, nextTuya = 0;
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
  uint8_t lightReadbacks = 0;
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
    githubCheckPending = githubInstallPending = printerReadback = false;
    githubCandidate = {};
    setUpdateAvailable(false);
    lightReadbacks = 0;
    web.stop();
    updateStatus("");
    if (mdns) {
      MDNS.end();
      mdns = false;
    }
    network.printer.ok = false;
    network.printer.issue = printerConfigured() ? PrinterIssue::None : PrinterIssue::NotConfigured;
    network.bulb.ok = network.switches[0].ok = network.switches[1].ok = network.plug.ok = false;
    dailyEnergySample(network.plug);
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
    if (!timeStarted) {
      const auto& config = deviceConfig();
      configTzTime(config.timeZone, config.ntpServer);
      timeStarted = true;
    }
    wifiStatus("Connected");
  }

  void maintainConnection() {
#ifndef DESKBUDDY_WOKWI
    if (portalActive()) {
      manager.process();
      if (portalActive()) return;
      network.setupPassword[0] = '\0';
      if (WiFi.status() != WL_CONNECTED) {
        strlcpy(network.ssid, "Offline", sizeof(network.ssid));
        strlcpy(network.ip, "--", sizeof(network.ip));
        publish(WifiChanged);
        wifiStatus("Wi-Fi setup ended. Open Settings to retry.");
        WiFi.reconnect();
      }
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
    if (observedPrint && strcmp(current.state, "complete") == 0) {
      strlcpy(network.completedFilename, strcmp(current.filename, "--") != 0
                 ? current.filename : "Print complete", sizeof(network.completedFilename));
      changes |= PrintCompleted;
    }
    observedPrint = current.jobActive;
    if (current.jobActive && file.path.length()) {
      const auto& previous = network.printer;
      if (!previous.session || file.path != printerFile.path || file.size != printerFile.size ||
          (file.eventTime >= 0 && printerFile.eventTime >= 0 && file.eventTime < printerFile.eventTime) ||
          current.totalDuration + 1.0f < previous.totalDuration) {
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
      changes |= PrinterAlert;
    } else if (!current.error && *current.message && (messageChanged || lastPrinterError)) {
      snprintf(network.printerNotice, sizeof(network.printerNotice), "Printer: %.85s", current.message);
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
#ifdef DESKBUDDY_PROFILE
    const auto started = profileClock();
#endif
    const bool success = fetchPrinter(current, file);
#ifdef DESKBUDDY_PROFILE
    profileNetworkPoll("printer_poll", profileClock() - started);
#endif
    if (success) {
      acceptPrinter(current, std::move(file));
      return true;
    }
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
    if (!data.session || now - data.updatedMs > PrinterFreshMs) return;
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
           millis() - network.printer.updatedMs <= PrinterFreshMs;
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

  void collectInternet() {
    if (!internetBusy) return;
    InternetResult result;
    if (xQueueReceive(internetResults, &result, 0) != pdTRUE) return;
    internetBusy = false;
    auto& cached = network.weather;
    const bool forecast = result.kind == InternetPoll::Weather;
    if (!online) return;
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
        dailyEnergySample(next);
        if (next.ok || network.plug.ok || next.todayKwh != network.plug.todayKwh) {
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

  bool pollOne() {
    if (printerReadback) {
      printerReadback = false;
      pollPrinter();
      polls[2] = millis() + PrinterInterval;
      return true;
    }
    if (lightReadbacks) {
      for (unsigned device = 0; device < 4; ++device) {
        if (!(lightReadbacks & (1U << device))) continue;
        lightReadbacks &= ~(1U << device);
        pollLight(device);
        return true;
      }
    }
    const uint32_t now = millis();
    if (purifierConfirmLeft && due(now, purifierConfirmAt)) {
      const auto sample = readPurifier();
      --purifierConfirmLeft;
      const bool confirmed = sample.online && sample.on == static_cast<int>(purifierTargetOn);
      if (confirmed || !purifierConfirmLeft) {
        purifierConfirmLeft = 0;
        network.purifier = sample;
        polls[4] = millis() + (network.purifier.online ? PurifierInterval : PurifierRetry);
        publish(PurifierChanged | PurifierCommandDone);
        if (!confirmed) notify("Purifier power not confirmed");
      } else purifierConfirmAt = millis() + PurifierConfirmDelay;
      return true;
    }
    const bool clockValid = clockReady();
    if (clockValid && !clockWasValid) polls[0] = polls[1] = now;
    clockWasValid = clockValid;
    constexpr uint32_t intervals[] = {WeatherInterval, AirInterval, PrinterInterval, TuyaInterval, PurifierInterval};
    constexpr unsigned count = sizeof(intervals) / sizeof(intervals[0]);
    for (unsigned offset = 0; offset < count; ++offset) {
      const unsigned index = (nextPoll + offset) % count;
      if (!due(now, polls[index])) continue;
#ifndef DESKBUDDY_WOKWI
      if (index < 2 && !clockValid) continue;
#endif
      if (index < 2) {
        if (internetBusy || githubCheckPending || githubInstallPending || !internetRequests) continue;
        const auto request = index == 0 ? InternetPoll::Weather : InternetPoll::AirQuality;
        if (xQueueSend(internetRequests, &request, 0) != pdTRUE) continue;
        internetBusy = true;
      } else if (index == 2) {
        pollPrinter();
      } else if (index == 3) {
        pollLight(nextTuya);
        nextTuya = (nextTuya + 1) % 4;
      } else {
        if (!network.purifier.configured || purifierConfirmLeft) continue;
        network.purifier = readPurifier();
        publish(PurifierChanged);
      }
      nextPoll = (index + 1) % count;
      polls[index] = millis() + (index == 4 && !network.purifier.online ? PurifierRetry : intervals[index]);
      return true;
    }
    return false;
  }

  void handle(const Command& command) {
    using Action = NetworkAction;
    if (command.action == Action::WifiSetup) {
      openPortal();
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
          const auto state = plugOffState(network.printer, fresh);
          if (!canTurnPlugOff(state, command.b != 0)) {
            notify(state == PlugOffState::Offline ? "Printer offline. Confirm again to cut power." :
                                                    "Plug stays on: printer not confirmed idle");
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
      case Action::WifiSetup: return;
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

bool networkRequest(NetworkAction action, int a, int b, int c) {
  if (action == NetworkAction::PrinterPause || action == NetworkAction::PrinterCancel ||
      action == NetworkAction::PrinterResume) return false;
  const Command command{action, a, b, c, millis()};
  return commands && xQueueSend(commands, &command, 0) == pdTRUE;
}
bool networkRequestForPrint(NetworkAction action, uint32_t session) {
  if (action != NetworkAction::PrinterPause && action != NetworkAction::PrinterCancel &&
      action != NetworkAction::PrinterResume) return false;
  const Command command{action, 0, 0, 0, millis(), session};
  return session && commands && xQueueSend(commands, &command, 0) == pdTRUE;
}

namespace {
class LocalPreferences {
 public:
  void load() {
    ready = state.begin("deskbuddy", false);
    if (!ready) return;
    uiLoadAwakeSeconds(state.getInt("display_awake", 0));
    awakeSeconds = uiAwakeSeconds();

    for (int i = 0; i < 2; ++i) {
      auto& alarm = g_timer.alarms[i];
      alarm.hour = constrain(state.getInt(key("al", i, "h"), i == 0 ? 7 : 22), 0, 23);
      alarm.minute = constrain(state.getInt(key("al", i, "m"), 0), 0, 59);
      alarm.enabled = state.getBool(key("al", i, "en"), false);
      alarm.firedDay = state.getInt(key("al", i, "day"), -1);
      snprintf(alarm.label, sizeof(alarm.label), "Alarm %d", i + 1);
      alarms[i] = alarm;
    }

    g_work.running = state.getBool("wk_run", false);
    g_work.paused = g_work.running && state.getBool("wk_pause", false);
    g_work.sitSec = max<int32_t>(0, state.getInt("wk_sit", 0));
    g_work.sinceWater = max<int32_t>(0, state.getInt("wk_sw", 0));
    g_work.sinceMove = max<int32_t>(0, state.getInt("wk_sm", 0));
    g_work.sinceEye = max<int32_t>(0, state.getInt("wk_se", 0));
    g_work.waterGlasses = max<int32_t>(0, state.getInt("wk_wtr", 0));
    g_work.waterYday = state.getInt("wk_wyd", -1);
    g_work.medCount = constrain(state.getInt("wk_medn", 2), 1, WORK_MED_MAX);
    for (int i = 0; i < WORK_MED_MAX; ++i) {
      auto& dose = g_work.meds[i];
      dose.hour = constrain(state.getInt(key("md", i, "h"), (8 + i * 6) % 24), 0, 23);
      dose.minute = constrain(state.getInt(key("md", i, "m"), 0), 0, 59);
      dose.enabled = state.getBool(key("md", i, "e"), i < 2);
      dose.firedYday = state.getInt(key("md", i, "f"), -1);
      dose.dismissedDay = state.getInt(key("md", i, "d"), -1);
      dose.taken = state.getBool(key("md", i, "t"), false);
      dose.snoozeUntil = state.getLong64(key("md", i, "s"), 0);
    }
    work = g_work;
  }

  void save(uint32_t now) {
    if (!ready) return;
    saveInt("display_awake", uiAwakeSeconds(), awakeSeconds);
    for (int i = 0; i < 2; ++i) {
      const auto& alarm = g_timer.alarms[i];
      auto& saved = alarms[i];
      saveInt(key("al", i, "h"), alarm.hour, saved.hour);
      saveInt(key("al", i, "m"), alarm.minute, saved.minute);
      saveBool(key("al", i, "en"), alarm.enabled, saved.enabled);
      saveInt(key("al", i, "day"), alarm.firedDay, saved.firedDay);
    }

    const bool sessionChanged = work.running != g_work.running || work.paused != g_work.paused;
    if (sessionChanged || now - lastWorkSave >= 30 * Second) {
      lastWorkSave = now;
      saveLong("wk_sit", g_work.sitSec, work.sitSec);
      saveLong("wk_sw", g_work.sinceWater, work.sinceWater);
      saveLong("wk_sm", g_work.sinceMove, work.sinceMove);
      saveLong("wk_se", g_work.sinceEye, work.sinceEye);
    }
    saveBool("wk_run", g_work.running, work.running);
    saveBool("wk_pause", g_work.paused, work.paused);
    saveInt("wk_wtr", g_work.waterGlasses, work.waterGlasses);
    saveInt("wk_wyd", g_work.waterYday, work.waterYday);
    saveInt("wk_medn", g_work.medCount, work.medCount);
    for (int i = 0; i < WORK_MED_MAX; ++i) {
      const auto& dose = g_work.meds[i];
      auto& saved = work.meds[i];
      saveInt(key("md", i, "h"), dose.hour, saved.hour);
      saveInt(key("md", i, "m"), dose.minute, saved.minute);
      saveBool(key("md", i, "e"), dose.enabled, saved.enabled);
      saveInt(key("md", i, "f"), dose.firedYday, saved.firedYday);
      saveInt(key("md", i, "d"), dose.dismissedDay, saved.dismissedDay);
      saveBool(key("md", i, "t"), dose.taken, saved.taken);
      if (dose.snoozeUntil != saved.snoozeUntil &&
          state.putLong64(key("md", i, "s"), dose.snoozeUntil)) {
        saved.snoozeUntil = dose.snoozeUntil;
      }
    }
  }

 private:
  Preferences state;
  bool ready = false;
  char keyBuffer[12];
  int awakeSeconds = 0;
  TimerMgr::Alarm alarms[2];
  WorkMgr work;
  uint32_t lastWorkSave = 0;

  const char* key(const char* prefix, int slot, const char* field) {
    snprintf(keyBuffer, sizeof(keyBuffer), "%s%d%s", prefix, slot, field);
    return keyBuffer;
  }

  void saveInt(const char* name, int value, int& saved) {
    if (value != saved && state.putInt(name, value)) saved = value;
  }

  void saveLong(const char* name, long value, long& saved) {
    if (value != saved && state.putInt(name, value)) saved = value;
  }

  void saveBool(const char* name, bool value, bool& saved) {
    if (value != saved && state.putBool(name, value)) saved = value;
  }
};

LocalPreferences preferences;
uint32_t lastSecond = 0;
void updateReminders() {
  if (!uiModalBusy()) {
    bool missed = false;
    int day = -1;
    const int slot = dueAlarm(missed, day);
    if (slot >= 0) {
      auto& alarm = g_timer.alarms[slot];
      char label[24], timeStr[8];
      snprintf(label, sizeof(label), missed ? "Missed alarm %d" : "Alarm %d", slot + 1);
      snprintf(timeStr, sizeof(timeStr), "%02d:%02d", alarm.hour, alarm.minute);
      if (uiShowReminder(6, slot, label, timeStr)) alarm.firedDay = day;
    }
  }
  switch (workTick1s(uiModalBusy())) {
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
      snprintf(label, sizeof(label), "Dose %d - %02d:%02d",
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
  preferences.load();
  soundBegin();
  uiBegin();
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
  beepTouch();

  snapshotLock = xSemaphoreCreateMutex();
  commands = xQueueCreate(8, sizeof(Command));
  internetRequests = xQueueCreate(1, sizeof(InternetPoll));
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
#ifdef DESKBUDDY_WOKWI
  simButtonsTick();
#endif
#ifdef DESKBUDDY_PROFILE
  const auto uiStarted = profileClock();
#endif
  uiTick();
#ifdef DESKBUDDY_PROFILE
  profileUiTick(profileClock() - uiStarted);
  profileUiReport();
#endif
  verifyFirmwareBoot(deviceConfigReady() && networkStarted.load() && internetRequests && uiFlushCount());
  soundTick();
  if (snapshotLock) paintNetwork();
  const uint32_t now = millis();
  g_timer.tick(now);

  if (g_timer.cdDone) {
    // Keep cdDone until the dialog is actually up, so a countdown that
    // finishes while another dialog is showing is not lost.
    if (uiShowReminder(5, -1, "Countdown done", "Time is up")) g_timer.cdDone = false;
  }
  if (now - lastSecond >= Second) {
    lastSecond = now;
    updateReminders();
    uiUpdateClock();
    uiUpdateTimer();
    uiUpdateWork();
    preferences.save(now);
  }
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
