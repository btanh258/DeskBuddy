#pragma once
#include <cstdint>

enum class TouchSample { Pressed, Released, ReadError };

// Seven consecutive registers starting at 0x00 on CST816/CST820.
inline TouchSample decodeCstTouch(const uint8_t (&bytes)[7], int width, int height, int& x, int& y) {
  if ((bytes[2] & 0x0F) == 0 || (bytes[3] >> 6) == 1) return TouchSample::Released;
  if ((bytes[2] & 0x0F) != 1) return TouchSample::ReadError;
  const int px = ((bytes[3] & 0x0F) << 8) | bytes[4];
  const int py = ((bytes[5] & 0x0F) << 8) | bytes[6];
  if (px >= height || py >= width) return TouchSample::ReadError;
  x = py;
  y = height - 1 - px;
  return TouchSample::Pressed;
}
