#pragma once

#include <stdint.h>

// Persisted as the v1 record. Keep this layout when adding future config fields.
struct DeviceConfig {
  struct TuyaDevice {
    char address[16];
    char key[32];
  };

  double weatherLat;
  double weatherLon;
  uint16_t printerPort;
  uint8_t backlightPin;
  uint8_t speakerPin;
  char wifiSsid[40];
  char wifiPassword[72];
  char timeZone[128];
  char ntpServer[256];
  char weatherLocation[128];
  char printerHost[256];
  char githubOwner[64];
  char githubRepo[128];
  TuyaDevice tuya[4];
  uint8_t reserved[4];
};

static_assert(sizeof(DeviceConfig) == 1288, "Keep the v1 storage layout");

struct PurifierConfig {
  uint32_t deviceId;
  char name[32];
  char address[16];
  char token[33];
  char model[24];
  uint8_t reserved[3];
};
static_assert(sizeof(PurifierConfig) == 112, "Keep the purifier-v1 storage layout");

void deviceConfigBegin();
const DeviceConfig& deviceConfig();
const PurifierConfig& purifierConfig();
bool deviceConfigAllowsGithubOta();
