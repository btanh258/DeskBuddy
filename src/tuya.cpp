#include "data.h"
#include "device_config.h"
#include "runtime.h"

#include <ArduinoJson.h>
#include <WiFiClient.h>
#include <memory>

#define LYNKTUYA_DEBUG 0
#include <LynkTuya.h>

namespace {

enum DeviceIndex { Bulb, Terrarium, FishTank, PowerPlug, DeviceCount };
using Device = LynkTuyaDevice<TUYA_V35>;

WiFiClient clients[DeviceCount];
std::unique_ptr<Device> devices[DeviceCount];

bool readStatus(DeviceIndex index, const char* switchDps, JsonDocument& result) {
  auto& device = devices[index];
  String json;
  return device && device->getStatus(json) &&
         !deserializeJson(result, json) && result["dps"][switchDps].is<bool>();
}

bool setSwitch(DeviceIndex index, const char* dps, bool on) {
  auto& device = devices[index];
  return device && device->setDps(dps, on);
}

DeviceIndex switchIndex(int index) {
  if (index == 0) return Terrarium;
  if (index == 1) return FishTank;
  return DeviceCount;
}

int temperatureValue(int percent) { return constrain(percent, 0, 100) * 10; }

bool setBulbMode(Device& device, const char* mode) {
  if (device.setDps("21", mode, false)) return true;
  device.closeConnection();
  return false;
}

}  // namespace

void tuyaBegin() {
  for (int i = 0; i < DeviceCount; ++i) {
    const auto& config = deviceConfig().tuya[i];
    IPAddress address;
    if (devices[i] || strlen(config.key) != 16 ||
        strncmp(config.key, "YOUR_", 5) == 0 || !address.fromString(config.address)) {
      continue;
    }

    clients[i].setConnectionTimeout(1500);
    devices[i].reset(new Device(address, config.key, clients[i]));
    devices[i]->setTimeout(1500);
  }
}

bool tuyaPlugConfigured() { return devices[PowerPlug] != nullptr; }

bool tuyaGetBulb(BulbState& out) {
  JsonDocument doc;
  if (!readStatus(Bulb, "20", doc)) return false;

  const auto dps = doc["dps"].as<JsonObjectConst>();
  BulbState result;
  result.on = dps["20"].as<bool>();
  result.bright = dps["22"] | -1;
  result.temp = dps["23"] | -1;
  const int countdown = dps["26"].is<int>() ? dps["26"].as<int>() : -1;
  if (countdown >= 0 && countdown <= 86400) result.countdownSeconds = countdown;
  result.sampledMs = millis();
  strlcpy(result.mode, dps["21"] | "", sizeof(result.mode));
  const char* hsv = dps["24"] | "";
  if (strlen(hsv) == 12) strlcpy(result.hsv, hsv, sizeof(result.hsv));
  result.ok = true;
  out = result;
  return true;
}

bool tuyaSetBulb(bool on) { return setSwitch(Bulb, "20", on); }

bool tuyaSetBulbOffTimer(int seconds) {
  auto& device = devices[Bulb];
  return device && validBulbOffDelay(seconds) && device->setDps("26", seconds);
}

bool tuyaSetBulbBright(int percent) {
  auto& device = devices[Bulb];
  const int value = 10 + constrain(percent, 0, 100) * 990 / 100;
  return device && device->setDps("22", value);
}

bool tuyaSetBulbTemp(int percent) {
  return tuyaSetBulbWhite(percent);
}

bool tuyaSetBulbWhite(int percent) {
  auto& device = devices[Bulb];
  return device && setBulbMode(*device, "white") &&
         device->setDps("23", temperatureValue(percent));
}

bool tuyaSetBulbColour(int hue, int saturation, int value) {
  auto& device = devices[Bulb];
  if (!device || !setBulbMode(*device, "colour")) return false;

  // This bulb does NOT use the JSON object {"h":..,"s":..,"v":..} from the
  // generic Tuya docs. Its live status reports DPS 24 as a 12-hex-digit
  // string, e.g. "000003e803e8" = h 0, s 1000, v 1000, so the JSON form
  // was ignored and the bulb stayed on its last colour (green). Send
  // h/s/v as 4 hex digits each, zero-padded.
  char hsv[16];
  snprintf(hsv, sizeof(hsv), "%04x%04x%04x",
           constrain(hue, 0, 360), constrain(saturation, 0, 1000),
           constrain(value, 0, 1000));
  return device->setDps("24", hsv);
}

bool tuyaGetSwitch(int index, SwitchState& out) {
  const DeviceIndex device = switchIndex(index);
  JsonDocument doc;
  if (device == DeviceCount || !readStatus(device, "1", doc)) return false;

  out = {doc["dps"]["1"].as<bool>(), true, millis()};
  return true;
}

bool tuyaSetSwitch(int index, bool on) {
  const DeviceIndex device = switchIndex(index);
  return device != DeviceCount && setSwitch(device, "1", on);
}

bool tuyaGetPlug(PlugState& out) {
  const uint32_t requestedAt = millis();
  JsonDocument doc;
  if (!readStatus(PowerPlug, "1", doc)) return false;

  const auto dps = doc["dps"].as<JsonObjectConst>();
  PlugState result;
  result.on = dps["1"].as<bool>();
  const float milliamps = dps["18"] | -1.0f;
  const float deciwatts = dps["19"] | -1.0f;
  if (milliamps >= 0 && milliamps <= 80000) result.amps = milliamps / 1000.0f;
  if (deciwatts >= 0 && deciwatts <= 200000) result.watts = deciwatts / 10.0f;
  result.sampledMs = requestedAt;
  result.ok = true;
  out = result;
  return true;
}

bool tuyaSetPlug(bool on) { return setSwitch(PowerPlug, "1", on); }
