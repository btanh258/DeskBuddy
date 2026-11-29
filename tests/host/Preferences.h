#pragma once

#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

class Preferences {
 public:
  inline static std::map<std::string, std::vector<uint8_t>> records;
  inline static bool writable = true;

  bool begin(const char*, bool) { return true; }
  bool isKey(const char* key) const { return records.count(key) != 0; }

  size_t getBytesLength(const char* key) const {
    const auto value = records.find(key);
    return value == records.end() ? 0 : value->second.size();
  }

  size_t getBytes(const char* key, void* destination, size_t size) const {
    if (!isKey(key) || getBytesLength(key) > size) return 0;
    const auto& bytes = records.at(key);
    memcpy(destination, bytes.data(), bytes.size());
    return bytes.size();
  }

  size_t putBytes(const char* key, const void* source, size_t size) {
    if (!writable) return 0;
    const auto* bytes = static_cast<const uint8_t*>(source);
    records[key].assign(bytes, bytes + size);
    return size;
  }
};
