#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace gofa {
// Kamoji's published GOFA profile uses the Bluetooth base UUID with the
// device's public Bluetooth address in place of the last six bytes.
inline bool identity(const uint8_t (&addr)[6], const char* prefix,
                     char (&mac)[18], char (&uuid)[37]) {
  if (!prefix || strlen(prefix) != 23) return false;
  for (unsigned i = 0; i < 23; ++i) {
    const char c = prefix[i];
    const bool hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    if ((i == 8 || i == 13 || i == 18) ? c != '-' : !hex) return false;
  }
  snprintf(mac, sizeof(mac), "%02X:%02X:%02X:%02X:%02X:%02X",
           addr[0], addr[1], addr[2], addr[3], addr[4], addr[5]);
  snprintf(uuid, sizeof(uuid), "%s-%02X%02X%02X%02X%02X%02X", prefix,
           addr[0], addr[1], addr[2], addr[3], addr[4], addr[5]);
  return true;
}
} // namespace gofa
