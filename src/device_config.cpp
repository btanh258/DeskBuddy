#include "device_config.h"

#include <Preferences.h>
#include <cstring>

#include "deskbuddy_config.h"

namespace {

constexpr char storageNamespace[] = "desk-config";
constexpr char storageKey[] = "v1";
constexpr char purifierKey[] = "purifier-v1";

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

DeviceConfig current = buildConfig;
constexpr PurifierConfig buildPurifier{
    PURIFIER_DEVICE_ID, PURIFIER_NAME, PURIFIER_IP, PURIFIER_TOKEN, PURIFIER_MODEL, {}
};
PurifierConfig purifier = buildPurifier;
bool storageReady = false;

}  // namespace

void deviceConfigBegin() {
  Preferences storage;
  if (!storage.begin(storageNamespace, false)) return;

  DeviceConfig saved{};
  const bool loaded = storage.getBytesLength(storageKey) == sizeof(saved) &&
                      storage.getBytes(storageKey, &saved, sizeof(saved)) == sizeof(saved);
#if DESKBUDDY_CUSTOM_CONFIG
  storageReady = (loaded && std::memcmp(&saved, &buildConfig, sizeof(saved)) == 0) ||
                 storage.putBytes(storageKey, &buildConfig, sizeof(buildConfig)) == sizeof(buildConfig);
#else
  if (loaded) current = saved;
  storageReady = loaded || !storage.isKey(storageKey);
#endif
  PurifierConfig savedPurifier{};
  const bool loadedPurifier = storage.getBytesLength(purifierKey) == sizeof(savedPurifier) &&
                              storage.getBytes(purifierKey, &savedPurifier, sizeof(savedPurifier)) ==
                                  sizeof(savedPurifier) &&
                              savedPurifier.name[sizeof(savedPurifier.name) - 1] == '\0' &&
                              savedPurifier.address[sizeof(savedPurifier.address) - 1] == '\0' &&
                              savedPurifier.token[sizeof(savedPurifier.token) - 1] == '\0' &&
                              savedPurifier.model[sizeof(savedPurifier.model) - 1] == '\0';
  if (*buildPurifier.address && *buildPurifier.token) {
    const bool saved = (loadedPurifier && std::memcmp(&savedPurifier, &buildPurifier,
                                                       sizeof(savedPurifier)) == 0) ||
                       storage.putBytes(purifierKey, &buildPurifier, sizeof(buildPurifier)) ==
                           sizeof(buildPurifier);
    storageReady = storageReady && saved;
  } else if (loadedPurifier) {
    purifier = savedPurifier;
  } else if (storage.isKey(purifierKey)) {
    storageReady = false;
  }
  storage.end();
}

const DeviceConfig& deviceConfig() {
  return current;
}

const PurifierConfig& purifierConfig() {
  return purifier;
}

bool deviceConfigAllowsGithubOta() {
#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
  return storageReady;
#else
  return false;
#endif
}
