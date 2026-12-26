#pragma once
#include <lvgl.h>
#include <algorithm>
#include <initializer_list>

namespace aod {
// Outlines in a fixed 60 x 80 cell. Straight terminals and varying stem
// widths follow the look of the Home clock without scaling its 48 px bitmap.
// Each contour returns to its start. C = cubic, M = move, E = end.
namespace glyph {
constexpr uint8_t C = 253, M = 254, E = 255;
constexpr uint8_t zero[] = {
  30,0, C,12,0,1,15,1,40, C,1,65,12,80,30,80, C,48,80,59,65,59,40, C,59,15,48,0,30,0,
  M,30,9, C,42,9,49,20,49,40, C,49,60,42,71,30,71, C,18,71,11,60,11,40, C,11,20,18,9,30,9,E};
constexpr uint8_t one[] = {12,1,40,1,40,79,30,79,30,10,12,10,12,1,E};
constexpr uint8_t two[] = {
  3,79,3,72,34,40, C,42,32,45,27,45,21, C,45,13,39,9,29,9, C,20,9,14,12,9,18,
  2,12, C,8,4,18,0,30,0, C,46,0,55,8,55,20, C,55,29,52,35,41,46,
  17,70,58,70,58,79,3,79,E};
constexpr uint8_t three[] = {
  4,1,55,1,55,8,33,35, C,48,36,57,44,57,56, C,57,71,46,80,28,80,
  C,17,80,7,76,1,70,6,62, C,11,67,19,71,28,71, C,40,71,47,66,47,57,
  C,47,48,40,43,27,43,21,43,21,36,42,10,4,10,4,1,E};
constexpr uint8_t four[] = {
  0,60,0,53,35,1,46,1,12,51,39,51,39,33,49,33,49,51,60,51,60,60,49,60,49,79,
  39,79,39,60,0,60,E};
constexpr uint8_t five[] = {
  10,1,53,1,53,10,19,10,17,32,26,32, C,47,32,57,40,57,55, C,57,70,46,80,28,80,
  C,17,80,7,76,1,70,6,62, C,12,68,20,71,28,71, C,40,71,47,65,47,55,
  C,47,45,41,41,25,41,6,41,10,1,E};
constexpr uint8_t six[] = {
  54,6,50,14, C,46,11,41,9,34,9, C,19,9,11,20,11,40,
  C,16,33,23,30,33,30, C,48,30,59,40,59,54, C,59,69,48,80,32,80,
  C,12,80,1,66,1,41, C,1,15,14,0,34,0, C,42,0,49,2,54,6,
  M,31,39, C,20,39,13,46,13,55, C,13,64,20,71,32,71, C,42,71,49,64,49,55,
  C,49,45,42,39,31,39,E};
constexpr uint8_t seven[] = {2,1,58,1,58,8,28,79,17,79,47,10,12,10,12,24,2,24,2,1,E};
constexpr uint8_t eight[] = {
  30,0, C,46,0,56,8,56,21, C,56,29,52,35,45,38, C,54,41,59,48,59,57,
  C,59,71,48,80,30,80, C,12,80,1,71,1,57, C,1,48,6,41,15,38, C,8,35,4,29,4,21,
  C,4,8,14,0,30,0,
  M,30,9, C,20,9,14,14,14,21, C,14,29,20,34,30,34, C,40,34,46,29,46,21, C,46,14,40,9,30,9,
  M,30,42, C,18,42,11,48,11,57, C,11,66,18,71,30,71, C,42,71,49,66,49,57, C,49,48,42,42,30,42,E};
constexpr uint8_t dash[] = {13,36,47,36,47,44,13,44,13,36,E};
constexpr const uint8_t* paths[] = {zero,one,two,three,four,five,six,seven,eight,six,dash};
}  // namespace glyph

// Intersect just the visible strip with the outlines. Even-odd spans cut out
// the counters of 0, 6, 8 and 9. Coverage uses 8 vertical samples and 1/16 px
// horizontal precision. No enlarged font or full-screen canvas is allocated.
struct DigitStrip {
  static constexpr int width = 60, rows = 2, samples = 8;
  uint8_t mask[rows][width]{};
  uint16_t edges[rows*samples][6];
  uint8_t count[rows*samples]{};
  int top;

  void segment(float x, float y, float u, float v) {
    if (y > v) { std::swap(x,u); std::swap(y,v); }
    if (y >= top+rows || v <= top || y == v) return;
    const float slope = (u-x)/(v-y);
    for (int s=0; s<rows*samples; ++s) {
      const float row = top + (s+0.5f)/samples;
      if (row < y || row >= v) continue;
      const int at = int((x+(row-y)*slope)*16 + 0.5f);
      if (count[s] == 6) continue;
      int n = count[s]++;
      auto* line = edges[s];
      while (n && line[n-1] > at) { line[n] = line[n-1]; --n; }
      line[n] = at;
    }
  }

  void rasterize(unsigned digit) {
    using namespace glyph;
    const uint8_t* p = paths[digit];
    // Rotate 6 for 9 so both bowls have identical weight.
    const bool rotate = digit == 9;
    if (rotate) top = 80 - rows - top;
    float x = *p++, y = *p++;
    while (*p != E) {
      if (*p == M) {
        ++p; x = *p++; y = *p++;
      } else if (*p == C) {
        ++p;
        // The curves are monotone in y.
        const float sx=x, sy=y;
        if (std::min(sy,float(p[5])) < top+rows && std::max(sy,float(p[5])) > top) {
          for (int i=1; i<=12; ++i) {
            const float t = i/12.f, u = 1.f-t;
            const float a = u*u*u, b = 3*u*u*t, c = 3*u*t*t, d = t*t*t;
            const float nx = a*sx + b*p[0] + c*p[2] + d*p[4];
            const float ny = a*sy + b*p[1] + c*p[3] + d*p[5];
            segment(x,y,nx,ny);
            x = nx; y = ny;
          }
        }
        x = p[4]; y = p[5]; p += 6;
      } else {
        segment(x,y,p[0],p[1]);
        x = p[0]; y = p[1]; p += 2;
      }
    }
    for (int s=0; s<rows*samples; ++s) {
      auto* out = mask[rotate ? rows-1-s/samples : s/samples];
      for (int n=1; n<count[s]; n+=2) {
        const int left = edges[s][n-1], right = edges[s][n];
        for (int i=left/16; i*16<right && i<width; ++i)
          out[rotate ? width-1-i : i] += std::min(right,16*i+16)-std::max(left,16*i);
      }
    }
  }
};

struct Digits {
  lv_obj_t* layer = nullptr;
  lv_color_t accent{};
  uint8_t value[4]{};
  static constexpr int digitWidth(int digit) { return digit == 1 ? 36 : DigitStrip::width; }

  static constexpr int colonX = 160, halfSeparator = 13, gap = 5;

  // Anchor both pairs to the separator, including when a narrow 1 appears.
  int left() const {
    return colonX - halfSeparator - digitWidth(value[0]) - gap - digitWidth(value[1]);
  }

  void update(int leftTime, int rightTime) {
    int pos = left();
    bool reflow = false;
    for (int i = 0; i < 4; ++i) {
      const int n = i < 2 ? leftTime : rightTime;
      const int v = n < 0 ? 10 : (i & 1) ? n % 10 : n / 10;
      const int w = digitWidth(value[i]);
      if (value[i] != v) {
        value[i] = v;
        if (w != digitWidth(v)) reflow = true;
        else if (!reflow) {
          const lv_area_t part{lv_coord_t(pos),62,lv_coord_t(pos+w-1),141};
          lv_obj_invalidate_area(layer, &part);
        }
      }
      pos += w + (i == 1 ? 2 * halfSeparator : gap);
    }
    if (reflow) {
      const lv_area_t band{22,62,297,141};
      lv_obj_invalidate_area(layer, &band);
    }
  }

  static void draw(lv_event_t* event) {
    const auto& clock = *static_cast<Digits*>(lv_event_get_user_data(event));
    auto* ctx = lv_event_get_draw_ctx(event);
    const auto& clip = *ctx->clip_area;
    if (clip.y2 < 62 || clip.y1 > 141) return;
    lv_color_t shades[32];
    for (int k = 0; k < 32; ++k)
      shades[k] = lv_color_mix(clock.accent, lv_color_black(), k * 255 / 31);
    lv_draw_img_dsc_t style;
    lv_draw_img_dsc_init(&style);
    int pos = clock.left();
    for (int i = 0; i < 4; ++i) {
      const int x = pos, w = digitWidth(clock.value[i]);
      const int offset = clock.value[i] == 1 ? 8 : 0;
      pos += w + (i == 1 ? 2 * halfSeparator : gap);
      if (clip.x2 < x || clip.x1 >= x+w) continue;
      const int end = std::min(141, int(clip.y2));
      for (int y = std::max(62, int(clip.y1)); y <= end; y += DigitStrip::rows) {
        DigitStrip strip;
        strip.top = y - 62;
        strip.rasterize(clock.value[i]);
        const int count = std::min(DigitStrip::rows, end-y+1);
        lv_color_t pixels[DigitStrip::rows * DigitStrip::width];
        for (int j=0; j<count; ++j)
          for (int col=0; col<w; ++col)
            pixels[j*w+col] = shades[(strip.mask[j][col+offset]*31 + 64) / 128];
        lv_area_t area;
        lv_area_set(&area, x, y, x+w-1, y+count-1);
        lv_area_t visible;
        const auto* original = ctx->clip_area;
        if (_lv_area_intersect(&visible, &area, original)) {
          ctx->clip_area = &visible;
          lv_draw_img_decoded(ctx, &style, &area, reinterpret_cast<const uint8_t*>(pixels), LV_IMG_CF_TRUE_COLOR);
          ctx->clip_area = original;
        }
      }
    }
    lv_draw_line_dsc_t pen;
    lv_draw_line_dsc_init(&pen);
    pen.round_start = pen.round_end = 1;
    pen.color = clock.accent;
    pen.width = 11;
    for (int y : {88,116}) {
      const lv_point_t a{colonX,lv_coord_t(y)}, b{colonX,lv_coord_t(y+1)};
      lv_draw_line(ctx, &pen, &a, &b);
    }
  }
};
}
