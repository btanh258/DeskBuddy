#pragma once
#include <lvgl.h>

namespace desk_ui {
enum Ink {
  canvas, surface, raised, text, muted, accent, green, amber, blue, danger, onFill,
  greenPressed, amberPressed, bluePressed, dangerPressed, activeNavigation,
  activeNavigationPressed, selectedSurface, selectedPressed, disabledSurface,
  warmWhite, coolWhite, purple, gold, sky, coral, shadow, aqiOrange, aqiPurple, aqiMaroon
};

struct Tone { uint32_t day, night; };
constexpr Tone tones[] = {
  {0xfbf3e1, 0x18232e}, // canvas
  {0xeee3cb, 0x273744}, // surface
  {0xbdb6a2, 0x52616a}, // raised, pressed
  {0x252d29, 0xf6e8cd}, // text
  {0x605c50, 0xc0bfb4}, // secondary text
  {0xa93621, 0xffb58a}, // interface accent
  {0xa93621, 0xf0bd75}, // positive
  {0x995126, 0xf0bd75}, // timer
  {0x12666a, 0x9ed8cd}, // water, network
  {0x9d3326, 0xf6a08e}, // destructive
  {0xfff6e6, 0x212b32}, // lettering on filled buttons
  {0x832b1b, 0xd8a259}, {0x7d4221, 0xcc9a59},
  {0x114f52, 0x82b5af}, {0x7b2d24, 0xdb8e81},
  {0xa93621, 0xf0bd75}, {0x882b1b, 0xd8a259},
  {0xf1cd89, 0x344957}, {0xe6bb73, 0x405666},
  {0xeae4d7, 0x26333c}, {0xF0CA93, 0xD7B288}, {0xC3DDE9, 0xA9BCCF},
  {0x735389, 0xCBB2D8}, {0xC08025, 0xEEC38E}, {0x387398, 0xA7C2D6},
  {0xB54640, 0xECA6A0}, {0x100D0B, 0x09070B},
  {0xE69B60, 0xDFA079}, {0x77528A, 0x6C4D7C}, {0x7A374F, 0x673C50}
};
static_assert(sizeof(tones) / sizeof(tones[0]) == aqiMaroon + 1);
inline lv_color_t paint(Ink ink, bool night) {
  return lv_color_hex(night ? tones[ink].night : tones[ink].day);
}

// Shared foreground colors chosen for contrast against both card palettes.
constexpr uint32_t iconRgb(Ink ink) {
  switch (ink) {
    case accent: return 0x438869;
    case green: return 0x458B63;
    case amber: return 0xA46B30;
    case blue: return 0x437FA8;
    case danger: return 0xBE554D;
    case muted: return 0x847D78;
    case greenPressed: return 0x2D7B53;
    case purple: return 0x9871AA;
    case gold: return 0xAD771D;
    case sky: return 0x4B7EA2;
    default: return tones[ink].day;
  }
}
}  // namespace desk_ui
