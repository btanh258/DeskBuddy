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
  collected = remaining = written = 0;
  format = Format::Unknown;
  headerSize = firmware::PrefixSize;
  failure = nullptr;
}

bool SignedFirmware::verifyManifest(size_t signatureSize) {
  if (!authentic(header, signatureSize)) return fail("Firmware signature invalid");
  if (read32(header + 8) != firmware::CydBoard) return fail("Firmware for a different board");
  const firmware::Version incoming{{read32(header + 12), read32(header + 16), read32(header + 20)}};
  firmware::Version current;
  if (!current.parse(DESKBUDDY_VERSION) || !incoming.newerThan(current) ||
      (hasExpectedVersion && !(incoming == expectedVersion))) return fail("Firmware version rejected");
  return true;
}

bool SignedFirmware::beginLegacy() {
  if (!verifyManifest(headerSize - firmware::PrefixSize)) return false;
  remaining = read32(header + 24);
  const auto* partition = esp_ota_get_next_update_partition(nullptr);
  if (!partition || !remaining || remaining > partition->size ||
      (trustedSize && trustedSize != headerSize + remaining)) {
    Serial.printf("Signed OTA size rejected: image=%u header=%u expected=%u slot=%u\n",
                  static_cast<unsigned>(remaining), static_cast<unsigned>(headerSize),
                  static_cast<unsigned>(trustedSize), partition ? static_cast<unsigned>(partition->size) : 0U);
    return fail("Firmware size rejected");
  }
  if (!Update.begin(remaining)) {
    Serial.printf("Signed OTA cannot start: error=%u running=%d largest heap block=%lu\n",
                  static_cast<unsigned>(Update.getError()), Update.isRunning(),
                  static_cast<unsigned long>(ESP.getMaxAllocHeap()));
    return fail("Firmware size rejected");
  }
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
  if (!size) return true;
  if (format == Format::Unknown) {
    if (bytes[0] == firmware::Magic[0]) format = Format::Legacy;
    else if (bytes[0] == 0xe9) format = Format::Universal;
    else return fail("Signed firmware is required");
  }
  if (format == Format::Universal) return writeUniversal(bytes, size);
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
    if (collected == headerSize && !beginLegacy()) return false;
  }
  if (size > remaining) return fail("Unexpected data after firmware");
  if (size && Update.write(bytes, size) != size) return fail("Firmware write failed");
  remaining -= size;
  return true;
}

bool SignedFirmware::stageBytes(uint8_t* bytes, size_t size) {
  if (!size) return true;
  if (!started) {
    const auto* partition = esp_ota_get_next_update_partition(nullptr);
    if (!partition || partition->size <= firmware::TrailerSize ||
        (trustedSize && trustedSize > partition->size)) return fail("Firmware size rejected");
    remaining = partition->size - firmware::TrailerSize;
    if (!Update.begin(remaining)) return fail("Firmware size rejected");
    started = true;
    mbedtls_sha256_init(&digest);
    if (mbedtls_sha256_starts(&digest, 0) != 0) return fail("Could not verify firmware hash");
  }
  if (size > remaining) return fail("Firmware size rejected");
  if (mbedtls_sha256_update(&digest, bytes, size) != 0) return fail("Could not verify firmware hash");
  if (Update.write(bytes, size) != size) return fail("Firmware write failed");
  written += size;
  remaining -= size;
  return true;
}

bool SignedFirmware::writeUniversal(uint8_t* bytes, size_t size) {
  // Keep the last TrailerSize bytes in RAM. Update holds the bootable image
  // header back until end(), which is called only after signature verification.
  const size_t pending = collected + size;
  if (pending > firmware::TrailerSize) {
    size_t imageBytes = pending - firmware::TrailerSize;
    const size_t buffered = min(imageBytes, collected);
    if (!stageBytes(header, buffered)) return false;
    collected -= buffered;
    memmove(header, header + buffered, collected);
    imageBytes -= buffered;
    if (!stageBytes(bytes, imageBytes)) return false;
    bytes += imageBytes;
    size -= imageBytes;
  }
  memcpy(header + collected, bytes, size);
  collected += size;
  return true;
}

bool SignedFirmware::finishUniversal() {
  if (!started || collected != firmware::TrailerSize ||
      memcmp(header, firmware::TrailerMagic, sizeof(firmware::TrailerMagic) - 1) != 0)
    return fail("Signed firmware is required");
  const size_t signatureSize = (size_t(header[firmware::ManifestSize]) << 8) | header[firmware::ManifestSize + 1];
  if (signatureSize < firmware::MinSignature || signatureSize > firmware::MaxSignature)
    return fail("Invalid signature encoding");
  for (size_t i = firmware::PrefixSize + signatureSize; i < firmware::TrailerSize; ++i)
    if (header[i] != 0) return fail("Invalid signed firmware trailer");
  if (!verifyManifest(signatureSize)) return false;
  if (written <= 24 || written != read32(header + 24) ||
      (trustedSize && trustedSize != written + collected)) return fail("Firmware size rejected");
  uint8_t actual[32];
  if (mbedtls_sha256_finish(&digest, actual) != 0 || memcmp(actual, header + 28, sizeof(actual)) != 0)
    return fail("Firmware SHA-256 rejected");
  if (!Update.end(true)) return fail("Firmware image rejected");
  abort();
  return true;
}

bool SignedFirmware::finish() {
  if (failure) return false;
  if (format == Format::Universal) return finishUniversal();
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
  mbedtls_sha256_free(&digest);
  started = false;
}

#if CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
// Arduino otherwise marks a trial image valid before setup() runs.
extern "C" bool verifyRollbackLater() { return true; }
#elif defined(ST7789_2_DRIVER) && __has_include("ota_public_key.local.h")
#error "Signed CYD OTA requires a rollback-enabled ESP32 configuration"
#endif

namespace {
bool& pendingBoot() {
  static bool pending = [] {
    esp_ota_img_states_t state;
    const auto* running = esp_ota_get_running_partition();
    const bool trial = esp_ota_get_state_partition(running, &state) == ESP_OK &&
                       state == ESP_OTA_IMG_PENDING_VERIFY;
    if (trial) Serial.printf("OTA trial boot: %s, %s\n", DESKBUDDY_VERSION, running->label);
    return trial;
  }();
  return pending;
}
}

bool firmwareBootPending() { return pendingBoot(); }

FirmwareBootResult verifyFirmwareBoot(bool configReady, bool displayReady, bool wifiReady) {
  auto& pending = pendingBoot();
  if (!pending) return FirmwareBootResult::Running;
  const bool healthy = configReady && displayReady && wifiReady;
  const auto confirmation = healthy ? esp_ota_mark_app_valid_cancel_rollback() : ESP_ERR_INVALID_STATE;
  if (healthy && confirmation == ESP_OK) {
    pending = false;
    Serial.println("OTA boot verified");
    return FirmwareBootResult::Confirmed;
  }
  if (millis() >= 20000) {
    pending = false;
    Serial.printf("OTA boot check failed: config=%d display=%d wifi=%d confirm=%s; requesting rollback\n",
                  configReady, displayReady, wifiReady, esp_err_to_name(confirmation));
    Serial.flush();
    const auto result = esp_ota_mark_app_invalid_rollback_and_reboot();
    Serial.printf("OTA rollback returned: %s\n", esp_err_to_name(result));
    // Leave normal operation available if rollback is unavailable.
  }
  return pending ? FirmwareBootResult::Pending : FirmwareBootResult::Running;
}
