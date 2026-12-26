#pragma once
#include <lvgl.h>
#include <algorithm>
#include <initializer_list>

namespace aod {
// Centre lines in the original 47 x 70 design space. An x,y pair draws a
// line. 253 introduces a cubic (two controls, endpoint), 254 moves the pen.
inline constexpr uint8_t strokes[][62] = {
  {23,0,253,9,0,2,10,2,25,2,45,253,2,60,9,70,23,70,253,37,70,44,60,44,45,44,25,253,44,10,37,0,23,0,255}, // 0
  {6,14,27,1,27,69,255}, // 1
  {2,17,253,4,5,12,0,23,0,253,36,0,44,7,44,18,253,44,28,38,34,27,44,2,68,45,68,255}, // 2
  {4,2,42,2,19,31,24,31,253,38,31,45,38,45,50,253,45,62,36,70,23,70,253,13,70,5,66,1,58,255}, // 3
  {35,69,35,1,31,1,0,47,0,49,47,49,255}, // 4
  {42,2,8,2,5,32,253,10,28,16,26,23,26,253,36,26,45,35,45,47,253,45,61,35,70,22,70,253,13,70,6,66,1,60,255}, // 5
  {39,6,253,35,2,30,0,24,0,253,8,0,1,14,1,37,1,46,253,1,60,10,70,23,70,253,36,70,45,61,45,48,253,45,35,36,26,23,26,253,10,26,1,35,1,48,255}, // 6
  {2,2,45,2,15,69,255}, // 7
  {23,33,253,35,33,42,26,42,16,253,42,6,34,0,23,0,253,12,0,4,6,4,16,253,4,26,11,33,23,33,254,23,33,253,10,33,1,40,1,51,253,1,63,10,70,23,70,253,36,70,45,63,45,51,253,45,40,36,33,23,33,255}, // 8
  {7,64,253,11,68,16,70,22,70,253,38,70,45,56,45,33,45,24,253,45,10,36,0,23,0,253,10,0,1,9,1,22,253,1,35,10,44,23,44,253,36,44,45,35,45,22,255}, // 9
  {9,35,37,35,255}, // unsynced
};

// Each segment contributes coverage to the same mask. Taking the maximum,
// instead of drawing overlapping round caps, keeps the outside edge smooth.
// Only the visible rows of one digit are needed, never a full-screen buffer.
struct DigitStrip {
  static constexpr int width = 60, rows = 4;
  uint8_t mask[rows][width];
  int top;

  void segment(float x0, float y0, float x1, float y1) {
    const int first = std::max(0, int(std::min(y0,y1)) - 6 - top);
    const int last = std::min(rows - 1, int(std::max(y0,y1)) + 6 - top);
    if (first > last) return;
    const int left = std::max(0, int(std::min(x0,x1)));
    const int right = std::min(width - 1, int(std::max(x0,x1)) + 12);
    const float dx = x1-x0, dy = y1-y0;
    const float len2 = dx*dx + dy*dy;
    const float inverse = len2 > 0 ? 1.f/len2 : 0.f;
    for (int j = first; j <= last; ++j) {
      const float y = top+j+0.5f-y0;
      for (int i = left; i <= right; ++i) {
        auto& opacity = mask[j][i];
        if (opacity == 31) continue;
        const float x = i-5.5f-x0;
        const float t = std::clamp((x*dx+y*dy)*inverse, 0.f, 1.f);
        const float u = x-t*dx, v = y-t*dy;
        // 9.6 px stroke, with a one-pixel ramp between radii 4.3 and 5.3.
        const float d2 = u*u + v*v;
        if (d2 < 28.09f) {
          const uint8_t alpha = d2 <= 18.49f ? 31 : uint8_t((28.09f-d2)*(31.f/9.6f)+0.5f);
          opacity = std::max(opacity, alpha);
        }
      }
    }
  }

  void rasterize(const uint8_t* p) {
    float x = *p++, y = *p++;
    while (*p != 255) {
      if (*p == 254) {
        ++p; x = *p++; y = *p++;
      } else if (*p == 253) {
        ++p;
        // The current cubics are monotone in y.
        const float sx = x, sy = y;
        if (std::min(sy,float(p[5])) <= top+rows+6 && std::max(sy,float(p[5])) >= top-6) {
          for (int i = 1; i <= 12; ++i) {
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
  }
};

struct Digits {
  lv_obj_t* layer = nullptr;
  lv_color_t accent{};
  uint8_t value[4]{};
  static constexpr int x[4] = {34,95,179,240};

  void update(int left, int right) {
    for (int i = 0; i < 4; ++i) {
      const int n = i < 2 ? left : right;
      const int v = n < 0 ? 10 : (i & 1) ? n % 10 : n / 10;
      if (value[i] == v) continue;
      value[i] = v;
      const lv_area_t part{lv_coord_t(x[i]-6),60,lv_coord_t(x[i]+53),144};
      lv_obj_invalidate_area(layer, &part);
    }
  }

  static void draw(lv_event_t* event) {
    const auto& clock = *static_cast<Digits*>(lv_event_get_user_data(event));
    auto* ctx = lv_event_get_draw_ctx(event);
    const auto& clip = *ctx->clip_area;
    if (clip.y2 < 60 || clip.y1 > 144) return;
    lv_color_t shades[32];
    for (int k=0; k<32; ++k) shades[k] = lv_color_make(246*k/31,238*k/31,226*k/31);
    lv_draw_img_dsc_t style;
    lv_draw_img_dsc_init(&style);
    for (int i = 0; i < 4; ++i) {
      if (clip.x2 < x[i]-6 || clip.x1 > x[i]+53) continue;
      const int end = std::min(144, int(clip.y2));
      for (int y = std::max(60, int(clip.y1)); y <= end; y += DigitStrip::rows) {
        DigitStrip strip{};
        strip.top = y - 67;
        strip.rasterize(strokes[clock.value[i]]);
        const int count = std::min(DigitStrip::rows, end-y+1);
        lv_color_t pixels[DigitStrip::rows * DigitStrip::width];
        for (int j=0; j<count; ++j)
          for (int col=0; col<DigitStrip::width; ++col)
            pixels[j*DigitStrip::width+col] = shades[strip.mask[j][col]];
        lv_area_t area;
        lv_area_set(&area, x[i]-6, y, x[i]+53, y+count-1);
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
      const lv_point_t a{160,lv_coord_t(y)}, b{160,lv_coord_t(y+1)};
      lv_draw_line(ctx, &pen, &a, &b);
    }
  }
};
}
