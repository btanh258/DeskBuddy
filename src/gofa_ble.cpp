#ifdef DESKBUDDY_GOFA
#include "gofa.h"
#include "gofa_wire.h"
#include "gofa_profile.h"
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <esp_mac.h>
#include <mutex>
#include <new>
#include "version.h"
#if __has_include("gofa.local.h")
#include "gofa.local.h"
#endif
#ifndef GOFA_UUID_PREFIX
#define GOFA_UUID_PREFIX "00002a60-0000-1000-8000"
#endif

// setup() releases the controller pool on a normal DeskBuddy boot.
extern "C" bool bleInUse(void) { return true; }

namespace gofa {
namespace {
Data current;
// One bit per characteristic. No speed, address or route data retained.
PacketStatus packets;
uint32_t lastPacket = 0, lastSpeed = 0;
uint16_t peer = BLE_HS_CONN_HANDLE_NONE;
bool retryRequested = false, reconnecting = false;
std::mutex guard;
bool running = false;
char uuid[37]{};
constexpr char name[] = "HUD_DeskBuddy";
constexpr uint16_t inputs[] = {0x3030, 0x3031, 0x3032, 0x3033, 0x3038, 0x3039};

class Callbacks final : public NimBLEServerCallbacks, public NimBLECharacteristicCallbacks {
  void onConnect(NimBLEServer*, NimBLEConnInfo& info) override {
    std::lock_guard<std::mutex> lock(guard);
    peer = info.getConnHandle();
    retryRequested = reconnecting = false;
    current.reset(Link::Connected);
    current.speedAt = millis();  // Also bound the wait for the very first sample.
  }
  void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int) override {
    std::lock_guard<std::mutex> lock(guard);
    current.reset(reconnecting ? Link::Waiting : Link::Lost);
    retryRequested = reconnecting = false;
    peer = BLE_HS_CONN_HANDLE_NONE;
  }
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo&) override {
    auto v = c->getValue();
    std::lock_guard<std::mutex> lock(guard);
    if (current.link != Link::Connected) return;
    for (auto id : inputs) if (c->getUUID() == NimBLEUUID(id)) {
      lastPacket = millis();
      ++packets.packets;
      const bool accepted = decode(current, id, v.data(), v.size(), lastPacket);
      if (accepted && id == 0x3031) {
        ++packets.speeds;
        lastSpeed = lastPacket;
      }
      packets.flags |= 1u << ((id - 0x3030) + (accepted ? 0 : 16));
      if (!accepted) {
        // Diagnostic only. Never print route text, coordinates or full packets.
        static uint32_t previous = 0;
        if (!previous || millis() - previous >= 5000) {
          previous = millis();
          Serial.printf("GOFA unsupported id=%04x size=%u key=%02x\n", id,
                        unsigned(v.size()), v.size() ? unsigned(v.data()[0]) : 0);
        }
      }
      break;
    }
  }
} callbacks;

bool serve(const char* uuid) {
  if (!NimBLEDevice::init(name)) return false;
  running = true;
  if (!NimBLEDevice::setMTU(185) ||
      strcasecmp(NimBLEDevice::getAddress().toString().c_str(), current.mac) != 0) return false;
  auto* server = NimBLEDevice::createServer();
  if (!server) return false;
  server->setCallbacks(&callbacks, false);
  server->advertiseOnDisconnect(true);
  auto* info = server->createService("180A");
  auto* hud = server->createService("2A60");
  if (!info || !hud) return false;
  const struct { const char *uuid, *value; } details[] = {
      {"2A26", DESKBUDDY_VERSION}, {"2A27", "JC2432W328C"}, {"2A24", "DeskBuddy"}, {"2A3F", "0x00"}};
  for (auto& field : details) {
    auto* ch = info->createCharacteristic(field.uuid, NIMBLE_PROPERTY::READ);
    if (!ch) return false;
    ch->setValue(field.value);
  }
  for (auto id : inputs) {
    auto* ch = hud->createCharacteristic(NimBLEUUID(id), NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR, 182);
    if (!ch) return false;
    ch->setCallbacks(&callbacks);
  }
  if (!info->start() || !hud->start()) return false;
  auto* adv = NimBLEDevice::getAdvertising();
  NimBLEAdvertisementData ad, scan;
  adv->enableScanResponse(true);
  return ad.setFlags(0x06) && ad.addServiceUUID(uuid) && scan.setName(name) &&
         adv->setAdvertisementData(ad) && adv->setScanResponseData(scan) && adv->start();
}
} // namespace

void stop() {
  {
    std::lock_guard<std::mutex> lock(guard);
    const auto now = millis();
    if (packets.packets) packets.idleSeconds = uint32_t(now - lastPacket) / 1000;
    if (packets.speeds) packets.speedIdleSeconds = uint32_t(now - lastSpeed) / 1000;
  }
  if (running) {
    if (auto* server = NimBLEDevice::getServer()) server->advertiseOnDisconnect(false);
    NimBLEDevice::stopAdvertising();
    // Only destroy callbacks and GATT objects after the host task stops.
    if (NimBLEDevice::deinit(false)) {
      NimBLEDevice::deinit(true);
      running = false;
    }
  }
  std::lock_guard<std::mutex> lock(guard);
  current = {};
}
bool prepare() {
  std::lock_guard<std::mutex> lock(guard);
  current = {};
  uint8_t addr[6]{};
  if (esp_read_mac(addr, ESP_MAC_BT) != ESP_OK || !identity(addr, GOFA_UUID_PREFIX, current.mac, uuid)) {
    current.link = Link::Error;
    return false;
  }
  current.link = Link::Waiting;
  return true;
}
bool start() {
  try {
    if (!running && serve(uuid)) return true;
  } catch (const std::bad_alloc&) {
    Serial.println("GOFA low heap");
  }
  stop();
  std::lock_guard<std::mutex> lock(guard);
  current.link = Link::Error;
  return false;
}
Data snapshot() {
  std::lock_guard<std::mutex> lock(guard);
  return current;
}
PacketStatus packetStatus() {
  std::lock_guard<std::mutex> lock(guard);
  return packets;
}
void requestReconnect() {
  std::lock_guard<std::mutex> lock(guard);
  retryRequested = !reconnecting && current.stale(millis());
}
void pollReconnect() {
  // Only the worker that owns the server may disconnect or stop it.
  if (!running) return;
  static uint32_t lastCheck = 0;
  uint16_t handle = BLE_HS_CONN_HANDLE_NONE;
  {
    std::lock_guard<std::mutex> lock(guard);
    const auto now = millis();
    if (peer == BLE_HS_CONN_HANDLE_NONE) {
      if (uint32_t(now - lastCheck) < 2000) return;
      lastCheck = now;
    } else {
      // Missing GPS updates alone must never tear down a connected phone.
      if (!retryRequested) return;
      retryRequested = false;
      if (!current.stale(now)) return;
      handle = peer;
      reconnecting = true;
    }
  }
  // The normal disconnect callback restarts advertising. Never call NimBLE
  // while holding guard, since a host callback may need the same mutex.
  auto* server = NimBLEDevice::getServer();
  if (handle == BLE_HS_CONN_HANDLE_NONE) {
    // Back up advertiseOnDisconnect if the controller was briefly busy.
    if (server && !server->getConnectedCount()) {
      auto* adv = NimBLEDevice::getAdvertising();
      if (adv && !adv->isAdvertising()) adv->start();
    }
    return;
  }
  if (!server || !server->disconnect(handle)) {
    std::lock_guard<std::mutex> lock(guard);
    reconnecting = false;
  }
}
} // namespace gofa
#endif
