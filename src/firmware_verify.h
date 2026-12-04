#pragma once

#include "firmware_format.h"
#include <mbedtls/sha256.h>

bool signedFirmwareAvailable();
const char* firmwareBoardMarker();
bool firmwareBootPending();
enum class FirmwareBootResult { Running, Pending, Confirmed };
FirmwareBootResult verifyFirmwareBoot(bool configReady, bool displayReady, bool wifiReady);

class SignedFirmware {
 public:
  void begin(size_t packageSize = 0, const firmware::Version* expected = nullptr);
  bool write(uint8_t* bytes, size_t size);
  bool finish();
  void abort();
  const char* error() const { return failure; }

 private:
  bool fail(const char* reason);
  bool verifyManifest(size_t signatureSize);
  bool beginLegacy();
  bool writeUniversal(uint8_t* bytes, size_t size);
  bool stageBytes(uint8_t* bytes, size_t size);
  bool finishUniversal();

  uint8_t header[firmware::TrailerSize] = {};
  mbedtls_sha256_context digest{};
  enum class Format { Unknown, Legacy, Universal };
  Format format = Format::Unknown;
  size_t written = 0;
  firmware::Version expectedVersion;
  size_t trustedSize = 0, collected = 0, headerSize = firmware::PrefixSize, remaining = 0;
  bool started = false, hasExpectedVersion = false;
  const char* failure = nullptr;
};
