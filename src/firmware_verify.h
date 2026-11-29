#pragma once

#include "firmware_format.h"

bool signedFirmwareAvailable();
const char* firmwareBoardMarker();
void verifyFirmwareBoot(bool healthy);

class SignedFirmware {
 public:
  void begin(size_t packageSize = 0, const firmware::Version* expected = nullptr);
  bool write(uint8_t* bytes, size_t size);
  bool finish();
  void abort();
  const char* error() const { return failure; }

 private:
  bool fail(const char* reason);
  bool verifyManifest();

  uint8_t header[firmware::PrefixSize + firmware::MaxSignature] = {};
  firmware::Version expectedVersion;
  size_t trustedSize = 0, collected = 0, headerSize = firmware::PrefixSize, remaining = 0;
  bool started = false, hasExpectedVersion = false;
  const char* failure = nullptr;
};
