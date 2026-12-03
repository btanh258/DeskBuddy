#include "data.h"
#include "device_config.h"

#include <ArduinoJson.h>
#include <WiFiUdp.h>
#include <esp_random.h>
#include <mbedtls/aes.h>
#include <mbedtls/md5.h>
#include <cstring>

namespace {
constexpr uint16_t port = 54321;
constexpr uint32_t responseTimeoutMs = 1000;
constexpr size_t headerSize = 32, blockSize = 16, maxPacket = 1024;

enum class Field { Power, Mode, Humidity, Pm25, Temperature, Filter };
struct Property {
  const char* key;
  int service, property;
  Field field;
};
constexpr Property properties[] = {
    {"power", 2, 1, Field::Power}, {"mode", 2, 4, Field::Mode},
    {"humidity", 3, 1, Field::Humidity}, {"pm25", 3, 4, Field::Pm25},
    {"temperature", 3, 7, Field::Temperature}, {"filter", 4, 1, Field::Filter},
};

int hexDigit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

bool decodeToken(const char* text, uint8_t (&token)[blockSize]) {
  if (strlen(text) != blockSize * 2) return false;
  for (size_t i = 0; i < blockSize; ++i) {
    const int upper = hexDigit(text[2 * i]);
    const int lower = hexDigit(text[2 * i + 1]);
    if (upper < 0 || lower < 0) return false;
    token[i] = static_cast<uint8_t>((upper << 4) | lower);
  }
  return true;
}

uint32_t readNumber(const uint8_t* source) {
  return (uint32_t(source[0]) << 24) | (uint32_t(source[1]) << 16) |
         (uint32_t(source[2]) << 8) | uint32_t(source[3]);
}

void writeNumber(uint8_t* target, uint32_t value) {
  for (int i = 3; i >= 0; --i) {
    target[i] = static_cast<uint8_t>(value);
    value >>= 8;
  }
}

bool send(WiFiUDP& udp, const IPAddress& address, const uint8_t* data, size_t size) {
  return udp.beginPacket(address, port) && udp.write(data, size) == size && udp.endPacket();
}

size_t receive(WiFiUDP& udp, const IPAddress& address, uint8_t* data) {
  const uint32_t start = millis();
  while (millis() - start < responseTimeoutMs) {
    const int size = udp.parsePacket();
    if (size >= static_cast<int>(headerSize) && size <= static_cast<int>(maxPacket) &&
        udp.remoteIP() == address && udp.remotePort() == port &&
        udp.read(data, size) == size && data[0] == 0x21 && data[1] == 0x31 &&
        (int(data[2]) << 8 | data[3]) == size) return size;
    if (size > 0) udp.clear();
    delay(3);
  }
  return 0;
}

// miIO uses AES-128-CBC with token-derived key and IV.
bool cipher(uint8_t* payload, size_t size, const uint8_t* token, bool encrypt) {
  uint8_t keyAndToken[blockSize * 2], iv[blockSize];
  if (mbedtls_md5(token, blockSize, keyAndToken) != 0) return false;
  memcpy(keyAndToken + blockSize, token, blockSize);
  if (mbedtls_md5(keyAndToken, sizeof(keyAndToken), iv) != 0) return false;
  mbedtls_aes_context context;
  mbedtls_aes_init(&context);
  const int keyResult = encrypt ? mbedtls_aes_setkey_enc(&context, keyAndToken, 128) :
                                 mbedtls_aes_setkey_dec(&context, keyAndToken, 128);
  const bool ok = keyResult == 0 &&
                  mbedtls_aes_crypt_cbc(&context, encrypt ? MBEDTLS_AES_ENCRYPT : MBEDTLS_AES_DECRYPT,
                                        size, iv, payload, payload) == 0;
  mbedtls_aes_free(&context);
  return ok;
}

bool checksum(uint8_t* packet, size_t size, const uint8_t* token, uint8_t* digest) {
  memcpy(packet + 16, token, blockSize);
  return mbedtls_md5(packet, size, digest) == 0;
}

bool parseReading(const JsonObjectConst response, PurifierData& data) {
  bool any = false;
  for (const JsonObjectConst item : response["result"].as<JsonArrayConst>()) {
    if ((item["code"] | -1) != 0) continue;
    const char* key = item["did"] | "";
    const auto value = item["value"];
    for (const auto& prop : properties) {
      if (strcmp(key, prop.key) != 0 &&
          ((item["siid"] | 0) != prop.service || (item["piid"] | 0) != prop.property)) continue;
      if (prop.field == Field::Power) {
        if (value.is<bool>()) {
          data.on = value.as<bool>() ? 1 : 0;
          any = true;
        }
      } else if (value.is<float>()) {
        const float number = value.as<float>();
        if (!isfinite(number)) break;
        switch (prop.field) {
          case Field::Mode:
            if (number >= 0 && number <= 3) { data.mode = static_cast<int>(number); any = true; }
            break;
          case Field::Humidity:
            if (number >= 0 && number <= 100) { data.humidity = lroundf(number); any = true; }
            break;
          case Field::Pm25:
            if (number >= 0 && number <= 1000) { data.pm25 = lroundf(number); any = true; }
            break;
          case Field::Temperature:
            if (number >= -30 && number <= 100) { data.temperature = number; any = true; }
            break;
          case Field::Filter:
            if (number >= 0 && number <= 100) { data.filter = lroundf(number); any = true; }
            break;
          case Field::Power: break;
        }
      }
      break;
    }
  }
  return any;
}
}  // namespace

bool purifierConfigured() {
  const auto& config = purifierConfig();
  IPAddress address;
  uint8_t token[blockSize];
  return integrationConfig().purifierEnabled && strcmp(config.model, "zhimi.airp.mb5") == 0 && *config.address &&
         address.fromString(config.address) && decodeToken(config.token, token);
}

namespace {
bool exchange(const char* method, JsonDocument& request, JsonDocument& response) {
  const auto& config = purifierConfig();
  IPAddress address;
  uint8_t token[blockSize];
  if (!address.fromString(config.address) || !decodeToken(config.token, token)) return false;

  WiFiUDP udp;
  if (!udp.begin(0)) return false;
  uint8_t packet[maxPacket];
  memset(packet, 0xff, headerSize);
  packet[0] = 0x21;
  packet[1] = 0x31;
  packet[2] = 0;
  packet[3] = headerSize;
  if (!send(udp, address, packet, headerSize) || receive(udp, address, packet) != headerSize)
    return false;
  const auto deviceId = readNumber(packet + 8);
  const auto timestamp = readNumber(packet + 12);
  if (!deviceId || (config.deviceId && config.deviceId != deviceId)) return false;

  static unsigned sequence = esp_random() % 9000;
  sequence = sequence % 9998 + 1;
  request["id"] = sequence;
  request["method"] = method;
  auto* payload = packet + headerSize;
  const size_t textSize = measureJson(request) + 1;  // miIO JSON ends with a NUL before padding.
  const size_t padding = blockSize - textSize % blockSize;
  const size_t size = headerSize + textSize + padding;
  if (size > maxPacket) return false;
  serializeJson(request, reinterpret_cast<char*>(payload), textSize);
  memset(payload + textSize, padding, padding);
  if (!cipher(payload, size - headerSize, token, true)) return false;
  packet[2] = static_cast<uint8_t>(size >> 8);
  packet[3] = static_cast<uint8_t>(size);
  memset(packet + 4, 0, 4);
  writeNumber(packet + 8, deviceId);
  writeNumber(packet + 12, timestamp + 1);
  uint8_t digest[blockSize];
  if (!checksum(packet, size, token, digest)) return false;
  memcpy(packet + 16, digest, blockSize);
  if (!send(udp, address, packet, size)) return false;

  const size_t received = receive(udp, address, packet);
  if (received <= headerSize || (received - headerSize) % blockSize ||
      readNumber(packet + 8) != deviceId) return false;
  uint8_t receivedDigest[blockSize];
  memcpy(receivedDigest, packet + 16, blockSize);
  if (!checksum(packet, received, token, digest) || memcmp(digest, receivedDigest, blockSize) != 0)
    return false;
  const size_t encryptedSize = received - headerSize;
  if (!cipher(payload, encryptedSize, token, false)) return false;
  const size_t removePadding = payload[encryptedSize - 1];
  if (!removePadding || removePadding > blockSize) return false;
  for (size_t i = 0; i < removePadding; ++i) {
    if (payload[encryptedSize - 1 - i] != removePadding) return false;
  }
  return !deserializeJson(response, payload, encryptedSize - removePadding) &&
         (response["id"] | 0U) == sequence;
}
}  // namespace

bool fetchPurifier(PurifierData& out) {
  JsonDocument request, response;
  auto params = request["params"].to<JsonArray>();
  for (const auto& prop : properties) {
    auto object = params.add<JsonObject>();
    object["did"] = prop.key;
    object["siid"] = prop.service;
    object["piid"] = prop.property;
  }
  for (unsigned attempt = 0; attempt < 2; ++attempt) {
    response.clear();
    if (exchange("get_properties", request, response) &&
        parseReading(response.as<JsonObjectConst>(), out)) return true;
  }
  return false;
}

bool setPurifierPower(bool on) {
  JsonDocument request, response;
  auto power = request["params"].to<JsonArray>().add<JsonObject>();
  const auto& prop = properties[0];
  power["did"] = prop.key;
  power["siid"] = prop.service;
  power["piid"] = prop.property;
  power["value"] = on;
  return exchange("set_properties", request, response) &&
         (response["result"][0]["code"] | -1) == 0;
}
