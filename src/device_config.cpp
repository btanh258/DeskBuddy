#include "device_config.h"

#include <Preferences.h>
#include <atomic>
#include <memory>
#include <new>

#include "deskbuddy_config.h"
#if DESKBUDDY_CUSTOM_CONFIG
#include <esp_crc.h>
#endif

namespace {

constexpr char storageNamespace[] = "desk-config";
constexpr char storageKey[] = "v1";
constexpr char legacyPurifierKey[] = "purifier-v1";
constexpr char configKey[] = "v2";

constexpr DeviceConfig buildConfig{
    WEATHER_LAT, WEATHER_LON, PRINTER_PORT, PIN_BACKLIGHT, PIN_SPEAKER,
    WIFI_SSID, WIFI_PASS, TZ_INFO, NTP_SERVER, WEATHER_LOCATION, PRINTER_HOST,
    GITHUB_OWNER, GITHUB_REPO,
    {{TUYA_BULB_IP, TUYA_BULB_KEY},
     {TUYA_TERRARIUM_IP, TUYA_TERRARIUM_KEY},
     {TUYA_FISHTANK_IP, TUYA_FISHTANK_KEY},
     {TUYA_PLUG_IP, TUYA_PLUG_KEY}},
    {},
};

constexpr PurifierConfig buildPurifier{
    PURIFIER_DEVICE_ID, PURIFIER_NAME, PURIFIER_IP, PURIFIER_TOKEN, PURIFIER_MODEL, {}
};
constexpr IntegrationConfig buildIntegrations{
    WEATHER_TZ, PRINTER_API_KEY, PRINTER_CA_CERT, PRINTER_TLS != 0,
    *buildConfig.printerHost != '\0', *buildPurifier.token != '\0' && *buildPurifier.address != '\0'
};

struct StoredConfig {
  DeviceConfig device;
  PurifierConfig purifier;
  IntegrationConfig integrations;
  uint32_t buildId;
};
static_assert(sizeof(StoredConfig) == 3632, "Keep the v2 storage layout");

StoredConfig current{buildConfig, buildPurifier, buildIntegrations, 0};
std::atomic<bool> storageReady{false}, writesDeferred{false};
bool migrationPending = false;

template <typename T>
bool load(Preferences& storage, const char* key, T& value) {
  return storage.getBytesLength(key) == sizeof(value) &&
         storage.getBytes(key, &value, sizeof(value)) == sizeof(value);
}

template <size_t N>
bool terminated(const char (&text)[N]) {
  return text[N - 1] == '\0';
}

bool valid(const DeviceConfig& config) {
  for (const auto& tuya : config.tuya) {
    if (!terminated(tuya.address) || !terminated(tuya.key)) return false;
  }
  return terminated(config.wifiSsid) && terminated(config.wifiPassword) &&
         terminated(config.timeZone) && terminated(config.ntpServer) &&
         terminated(config.weatherLocation) && terminated(config.printerHost) &&
         terminated(config.githubOwner) && terminated(config.githubRepo);
}

bool valid(const PurifierConfig& config) {
  return terminated(config.name) && terminated(config.address) &&
         terminated(config.token) && terminated(config.model);
}

bool valid(const IntegrationConfig& config) {
  return terminated(config.weatherTimezone) && terminated(config.printerApiKey) &&
         terminated(config.printerCa) && config.printerTls <= 1 &&
         config.printerEnabled <= 1 && config.purifierEnabled <= 1;
}

bool writeConfig(Preferences& storage, const StoredConfig& config) {
  return storage.putBytes(configKey, &config, sizeof(config)) == sizeof(config);
}

#if DESKBUDDY_CUSTOM_CONFIG
uint32_t buildId() {
  uint32_t crc = esp_crc32_le(0, reinterpret_cast<const uint8_t*>(&buildConfig), sizeof(buildConfig));
  crc = esp_crc32_le(crc, reinterpret_cast<const uint8_t*>(&buildPurifier), sizeof(buildPurifier));
  crc = esp_crc32_le(crc, reinterpret_cast<const uint8_t*>(&buildIntegrations), sizeof(buildIntegrations));
  return crc ? crc : 1;
}
#endif

}  // namespace

void deviceConfigBegin(bool trialBoot) {
  writesDeferred.store(trialBoot);
  storageReady.store(false);
  migrationPending = false;
  Preferences storage;
  if (!storage.begin(storageNamespace, false)) return;

  const bool hasCurrent = storage.isKey(configKey);
  const bool loaded = hasCurrent && load(storage, configKey, current) && valid(current.device) &&
                      valid(current.purifier) && valid(current.integrations);
  bool migrated = false;
  bool readable = true;
  if (!loaded) {
    current = {buildConfig, buildPurifier, buildIntegrations, 0};
    if (hasCurrent) {
      // Retain an unreadable record for recovery, and keep OTA disabled.
      readable = false;
    } else {
      DeviceConfig legacy{};
      PurifierConfig legacyPurifier{};
      if (load(storage, storageKey, legacy) && valid(legacy)) {
        current.device = legacy;
        current.integrations.printerEnabled = *legacy.printerHost != '\0';
        migrated = true;
      } else if (storage.isKey(storageKey)) {
        readable = false;
      }
      if (load(storage, legacyPurifierKey, legacyPurifier) && valid(legacyPurifier)) {
        current.purifier = legacyPurifier;
        current.integrations.purifierEnabled = *legacyPurifier.address && *legacyPurifier.token;
        migrated = true;
      } else if (storage.isKey(legacyPurifierKey)) {
        readable = false;
      }
    }
  }
#if DESKBUDDY_CUSTOM_CONFIG
  const auto id = buildId();
  if (readable && (!loaded || current.buildId != id)) {
    current.device = buildConfig;
    const auto purifierEnabled = current.integrations.purifierEnabled;
    current.integrations = buildIntegrations;
    if (buildIntegrations.purifierEnabled) current.purifier = buildPurifier;
    else current.integrations.purifierEnabled = purifierEnabled;
    current.buildId = id;
    migrated = true;
  }
#endif
  // Keep the last confirmed app's NVS record intact during a trial boot.
  migrationPending = trialBoot && readable && migrated;
  storageReady.store(readable && (trialBoot || !migrated || writeConfig(storage, current)));
}

bool deviceConfigReadyForBoot() { return storageReady.load(); }

bool deviceConfigFinishTrialBoot() {
  bool saved = storageReady.load();
  if (migrationPending) {
    Preferences storage;
    saved = storage.begin(storageNamespace, false) && writeConfig(storage, current);
    migrationPending = false;
    storageReady.store(saved);
  }
  writesDeferred.store(false);
  return saved;
}

const DeviceConfig& deviceConfig() {
  return current.device;
}

const PurifierConfig& purifierConfig() {
  return current.purifier;
}

const IntegrationConfig& integrationConfig() {
  return current.integrations;
}

bool saveDeviceConfig(const DeviceConfig& device, const PurifierConfig& purifier,
                      const IntegrationConfig& integrations) {
  if (writesDeferred.load() || !valid(device) || !valid(purifier) || !valid(integrations)) return false;
  const auto next = std::unique_ptr<StoredConfig>(new (std::nothrow) StoredConfig{
      device, purifier, integrations, current.buildId});
  Preferences storage;
  // The network and weather tasks keep using the immutable boot snapshot until reboot.
  return next && storage.begin(storageNamespace, false) && writeConfig(storage, *next);
}

bool deviceConfigReady() { return !writesDeferred.load() && storageReady.load(); }

bool deviceConfigAllowsGithubOta() {
#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
  return deviceConfigReady();
#else
  return false;
#endif
}
