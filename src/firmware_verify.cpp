#include "firmware_verify.h"
#include "version.h"

#include <Arduino.h>
#include <Update.h>
#include <esp_ota_ops.h>
#include <mbedtls/pk.h>
#include <mbedtls/sha256.h>
#include <cstring>

#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI) && __has_include("ota_public_key.local.h")
#include "ota_public_key.local.h"
#else
constexpr char OtaPublicKeyPem[] = "";
#endif

namespace {
uint32_t read32(const uint8_t* bytes) {
  return (uint32_t(bytes[0]) << 24) | (uint32_t(bytes[1]) << 16) |
         (uint32_t(bytes[2]) << 8) | bytes[3];
}

bool authentic(const uint8_t* manifest, size_t signatureSize) {
  if (!signedFirmwareAvailable()) return false;
  uint8_t digest[32];
  if (mbedtls_sha256(manifest, firmware::ManifestSize, digest, 0) != 0) return false;
  mbedtls_pk_context key;
  mbedtls_pk_init(&key);
  const auto* pem = reinterpret_cast<const uint8_t*>(OtaPublicKeyPem);
  const bool valid = mbedtls_pk_parse_public_key(&key, pem, sizeof(OtaPublicKeyPem)) == 0 &&
                     mbedtls_pk_can_do(&key, MBEDTLS_PK_ECDSA) && mbedtls_pk_get_bitlen(&key) == 256 &&
                     mbedtls_pk_verify(&key, MBEDTLS_MD_SHA256, digest, sizeof(digest),
                                       manifest + firmware::PrefixSize, signatureSize) == 0;
  mbedtls_pk_free(&key);
  return valid;
}
}

bool signedFirmwareAvailable() { return *OtaPublicKeyPem != '\0'; }

const char* firmwareBoardMarker() {
#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
  return "DeskBuddy-board:JC2432W328C-ST7789:" DESKBUDDY_VERSION;
#else
  return "DeskBuddy-board:other:" DESKBUDDY_VERSION;
#endif
}

void SignedFirmware::begin(size_t packageSize, const firmware::Version* expected) {
  abort();
  trustedSize = packageSize;
  hasExpectedVersion = expected != nullptr;
  if (expected) expectedVersion = *expected;
  collected = remaining = 0;
  headerSize = firmware::PrefixSize;
  failure = nullptr;
}

bool SignedFirmware::verifyManifest() {
  const auto signatureSize = headerSize - firmware::PrefixSize;
  if (!authentic(header, signatureSize)) return fail("Firmware signature invalid");
  if (read32(header + 8) != firmware::CydBoard) return fail("Firmware for a different board");
  const firmware::Version incoming{{read32(header + 12), read32(header + 16), read32(header + 20)}};
  firmware::Version current;
  if (!current.parse(DESKBUDDY_VERSION) || !incoming.newerThan(current) ||
      (hasExpectedVersion && !(incoming == expectedVersion))) return fail("Firmware version rejected");

  remaining = read32(header + 24);
  const auto* partition = esp_ota_get_next_update_partition(nullptr);
  if (!partition || !remaining || remaining > partition->size ||
      (trustedSize && trustedSize != headerSize + remaining) || !Update.begin(remaining))
    return fail("Firmware size rejected");
  started = true;
  char expectedHash[65];
  constexpr char hex[] = "0123456789abcdef";
  for (size_t i = 0; i < 32; ++i) {
    const auto byte = header[28 + i];
    expectedHash[2 * i] = hex[byte >> 4];
    expectedHash[2 * i + 1] = hex[byte & 15];
  }
  expectedHash[64] = '\0';
  return Update.setSHA256(expectedHash, false) || fail("Could not verify firmware hash");
}

bool SignedFirmware::write(uint8_t* bytes, size_t size) {
  if (failure) return false;
  while (collected < headerSize && size) {
    const auto count = min(size, headerSize - collected);
    memcpy(header + collected, bytes, count);
    collected += count;
    bytes += count;
    size -= count;
    if (collected == firmware::PrefixSize) {
      if (memcmp(header, firmware::Magic, sizeof(firmware::Magic) - 1) != 0)
        return fail("Signed firmware is required");
      const size_t signatureSize = (size_t(header[collected - 2]) << 8) | header[collected - 1];
      if (signatureSize < firmware::MinSignature || signatureSize > firmware::MaxSignature)
        return fail("Invalid signature encoding");
      headerSize += signatureSize;
    }
    if (collected == headerSize && !verifyManifest()) return false;
  }
  if (size > remaining) return fail("Unexpected data after firmware");
  if (size && Update.write(bytes, size) != size) return fail("Firmware write failed");
  remaining -= size;
  return true;
}

bool SignedFirmware::finish() {
  if (failure) return false;
  if (!started || remaining) return fail("Firmware download incomplete");
  if (!Update.end()) return fail("Firmware image or SHA-256 rejected");
  started = false;
  return true;
}

bool SignedFirmware::fail(const char* reason) {
  abort();
  failure = reason;
  return false;
}

void SignedFirmware::abort() {
  if (started && Update.isRunning()) Update.abort();
  started = false;
}

#if CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
// Arduino otherwise marks a trial image valid before setup() runs.
extern "C" bool verifyRollbackLater() { return true; }
#elif defined(ST7789_2_DRIVER) && __has_include("ota_public_key.local.h")
#error "Signed CYD OTA requires a rollback-enabled ESP32 configuration"
#endif

void verifyFirmwareBoot(bool healthy) {
  static bool pending = [] {
    esp_ota_img_states_t state;
    return esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
           state == ESP_OTA_IMG_PENDING_VERIFY;
  }();
  if (!pending) return;
  if (healthy && esp_ota_mark_app_valid_cancel_rollback() == ESP_OK) {
    pending = false;
    Serial.println("OTA boot verified");
  } else if (millis() >= 20000) {
    pending = false;
    Serial.println("OTA boot check failed; requesting rollback");
    if (esp_ota_mark_app_invalid_rollback_and_reboot() != ESP_OK)
      Serial.println("OTA rollback unavailable; recover by USB");
  }
}
