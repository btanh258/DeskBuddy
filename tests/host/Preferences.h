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

  bool begin(const char*, bool readOnly) { return !readOnly || !records.empty(); }
  void end() {}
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

  template <typename T>
  T readNumber(const char* key, T fallback) const {
    T value;
    return getBytesLength(key) == sizeof(value) && getBytes(key, &value, sizeof(value)) == sizeof(value)
             ? value : fallback;
  }
  int32_t getInt(const char* key, int32_t fallback) const { return readNumber(key, fallback); }
  bool getBool(const char* key, bool fallback) const { return readNumber(key, fallback); }
  int64_t getLong64(const char* key, int64_t fallback) const { return readNumber(key, fallback); }
  size_t putInt(const char* key, int32_t v) { return putBytes(key, &v, sizeof(v)); }
  size_t putBool(const char* key, bool v) { return putBytes(key, &v, sizeof(v)); }

  size_t putBytes(const char* key, const void* source, size_t size) {
    if (!writable) return 0;
    const auto* bytes = static_cast<const uint8_t*>(source);
    records[key].assign(bytes, bytes + size);
    return size;
  }
};
