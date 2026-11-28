#include "device_config.h"

#include <Preferences.h>
#include <cstring>

#include "deskbuddy_config.h"

namespace {

constexpr char storageNamespace[] = "desk-config";
constexpr char storageKey[] = "v1";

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
  storage.end();
}

const DeviceConfig& deviceConfig() {
  return current;
}

bool deviceConfigAllowsGithubOta() {
#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
  return storageReady;
#else
  return false;
#endif
}
