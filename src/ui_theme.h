#pragma once
#include <lvgl.h>

namespace desk_ui {
enum Ink {
  canvas, surface, raised, text, muted, accent, green, amber, blue, danger, onFill,
  greenPressed, amberPressed, bluePressed, dangerPressed, activeNavigation,
  activeNavigationPressed, selectedSurface, selectedPressed, disabledSurface,
  warmWhite, coolWhite, purple, gold, sky, coral, teal, shadow, aqiOrange, aqiPurple, aqiMaroon
};

struct Tone { uint32_t day, night; };
constexpr Tone tones[] = {
  {0xF2E8D4, 0x17141E}, // canvas
  {0xE2CCAB, 0x2B2532}, // surface
  {0xD3C0A4, 0x4D4050}, // raised, pressed
  {0x302820, 0xEFE4DD}, // text
  {0x4B3D32, 0xC7B5B9}, // secondary text
  {0x29694F, 0xF3BB83}, // interface accent
  {0x2E7458, 0xB8CA9E}, // positive
  {0x895015, 0xE3B67F}, // timer
  {0x286998, 0xA4BDD7}, // water, network
  {0xA73E38, 0xEC9C93}, // destructive
  {0xFFFFFF, 0x241C26}, // lettering on filled buttons
  {0x235B43, 0x9DAC85}, {0x693D16, 0xBB956A},
  {0x215377, 0x859AB1}, {0x852F2E, 0xCB847F},
  {0x28654C, 0xE1B584}, {0x1D503A, 0xC49A71},
  {0xDCE9DD, 0x39392F}, {0xCEDDD1, 0x4D4C3E},
  {0xE1D8C8, 0x2A252C}, {0xF0CA93, 0xD7B288}, {0xC3DDE9, 0xA9BCCF},
  {0x735389, 0xCBB2D8}, {0xC08025, 0xEEC38E}, {0x387398, 0xA7C2D6},
  {0xB54640, 0xECA6A0}, {0x008075, 0x008075}, {0x100D0B, 0x09070B},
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
