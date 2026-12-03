#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace firmware {
constexpr char SignedAsset[] = "firmware-config-v1-cyd.signed.bin";
constexpr char Magic[] = "DBOTA001";
constexpr char TrailerMagic[] = "DBOTA002";
constexpr uint32_t CydBoard = 1;  // JC2432W328C, 4 MB, ST7789
constexpr size_t ManifestSize = 60;
constexpr size_t PrefixSize = ManifestSize + 2;  // followed by DER signature and exact image bytes
constexpr size_t MinSignature = 8, MaxSignature = 72;
constexpr size_t TrailerSize = PrefixSize + MaxSignature;

// The GitHub asset metadata supplies the size of an HTTP/1.0 body sent without Content-Length.
constexpr size_t downloadSize(size_t assetSize, int contentLength, size_t slotSize) {
  const size_t responseSize = contentLength > 0 ? static_cast<size_t>(contentLength) : 0;
  if (assetSize && responseSize && assetSize != responseSize) return 0;
  const size_t size = assetSize ? assetSize : responseSize;
  return slotSize && size > PrefixSize + MinSignature && size <= slotSize + TrailerSize ? size : 0;
}

inline bool matchesResumeRange(const char* range, size_t received, size_t total, int contentLength) {
  if (!received || received >= total ||
      (contentLength >= 0 && static_cast<size_t>(contentLength) != total - received)) return false;
  char expected[80];
  std::snprintf(expected, sizeof(expected), "bytes %zu-%zu/%zu", received, total - 1, total);
  return range && std::strcmp(range, expected) == 0;
}

struct Version {
  uint32_t part[3] = {};

  bool parse(const char* version) {
    if (*version == 'v') ++version;
    for (int i = 0; i < 3; ++i) {
      if (*version < '0' || *version > '9') return false;
      uint32_t value = 0;
      do {
        if (value > 99999) return false;
        value = value * 10 + (*version++ - '0');
      } while (*version >= '0' && *version <= '9');
      part[i] = value;
      if (i < 2 && *version++ != '.') return false;
    }
    return *version == '\0';
  }

  bool newerThan(const Version& other) const {
    for (int i = 0; i < 3; ++i) {
      if (part[i] != other.part[i]) return part[i] > other.part[i];
    }
    return false;
  }

  bool operator==(const Version& other) const {
    return part[0] == other.part[0] && part[1] == other.part[1] && part[2] == other.part[2];
  }
};
}  // namespace firmware
