#pragma once
#include "gofa.h"
#include <cstring>

namespace gofa {
// Experimental mapping in the published field order. The vendor has not
// specified all field numbers or the speed encoding. Reject unknown layouts.
struct Fields {
  uint32_t number[6]{};
  const uint8_t* bytes[6]{};
  unsigned length[6]{};
  static bool varint(const uint8_t*& p, const uint8_t* end, uint32_t& n) {
    n = 0;
    for (int shift = 0; shift <= 28 && p < end; shift += 7) {
      const uint8_t b = *p++;
      if (shift == 28 && b > 15) return false;
      n |= uint32_t(b & 127) << shift;
      if (b < 128) return true;
    }
    return false;
  }
  bool read(const uint8_t* p, size_t size, unsigned maxField, unsigned strings = 0) {
    if (!size) return true;
    if (!p || size > 182) return false;
    const auto* end = p + size;
    while (p < end) {
      uint32_t key;
      if (!varint(p, end, key)) return false;
      const unsigned id = key >> 3;
      if (!id || id > maxField) return false;
      if (strings & (1u << id)) {
        uint32_t len;
        if ((key & 7) != 2 || !varint(p, end, len) || len > 48 || len > size_t(end - p)) return false;
        bytes[id] = p;
        length[id] = len;
        p += len;
      } else if ((key & 7) || !varint(p, end, number[id])) return false;
    }
    return true;
  }
  bool road(unsigned id, char (&out)[49]) const {
    // Require complete, canonical UTF-8 before sending road labels to LVGL.
    for (unsigned i = 0; i < length[id];) {
      const auto* s = bytes[id];
      const unsigned c = s[i++];
      if (c < 32 || c == 127) return false;
      if (c < 128) continue;
      if (c < 194 || c > 244) return false;
      const unsigned count = c < 224 ? 1 : c < 240 ? 2 : 3;
      if (i + count > length[id] || (c == 224 && s[i] < 160) || (c == 237 && s[i] >= 160) ||
          (c == 240 && s[i] < 144) || (c == 244 && s[i] >= 144)) return false;
      for (unsigned j = 0; j < count; ++j) if ((s[i++] & 192) != 128) return false;
    }
    if (length[id]) memcpy(out, bytes[id], length[id]);
    out[length[id]] = 0;
    return true;
  }
};

inline bool decode(Data& data, uint16_t id, const uint8_t* p, size_t size, uint32_t now) {
  Fields f;
  const auto& v = f.number;
  switch (id) {
    case 0x3030:
      if (!f.read(p, size, 5)) return false;
      data.limitId = v[1];
      data.signs[0] = {v[2], v[3]};
      data.signs[1] = {v[4], v[5]};
      break;
    case 0x3031:
      if (!f.read(p, size, 1) || v[1] > 399) {
        // Stop any prior warning rather than holding a rejected speed.
        data.speed = -1;
        return false;
      }
      data.speed = int(v[1]);
      data.speedAt = now;
      break;
    case 0x3032: return f.read(p, size, 1); // Generic sound IDs are separate from overspeed.
    case 0x3033:
      if (!f.read(p, size, 2) || v[1] > 1 || v[2] > 3) return false;
      data.over = v[1] != 0;
      data.muted = v[2] == 3;
      data.alertAt = now;
      break;
    case 0x3038: {
      if (!f.read(p, size, 5, (1 << 2) | (1 << 3)) || v[1] > 4 || v[4] > 9) return false;
      Data updated = data;
      if (!f.road(2, updated.road) || !f.road(3, updated.next)) return false;
      updated.state = v[1];
      updated.maneuver = updated.state == 2 ? v[4] : 0;
      updated.meters = updated.state == 2 ? v[5] : 0;
      if (updated.state != 2) updated.next[0] = 0;
      data = updated;
      break;
    }
    case 0x3039: {
      Fields clock;
      if (!f.read(p, size, 1, 1 << 1) || !f.bytes[1] || !clock.read(f.bytes[1], f.length[1], 3)) return false;
      const auto& t = clock.number;
      if (t[1] > 23 || t[2] > 59 || t[3] > 59) return false;
      data.seconds = int(t[1] * 3600 + t[2] * 60 + t[3]);
      data.syncAt = now;
      break;
    }
    default: return false;
  }
  return true;
}
} // namespace gofa
