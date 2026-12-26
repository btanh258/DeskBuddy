#pragma once
#include <lvgl.h>
#include <initializer_list>

namespace aod {
// Sampled centre lines from the 320 x 240 preview. 254 lifts the pen, 255 ends
// a digit. Use the existing LVGL line rasterizer instead of another large font.
inline constexpr uint8_t strokes[][86] = {
  {23,0,15,1,10,4,5,10,3,17,2,25,2,45,3,53,5,60,10,66,15,69,23,70,31,69,36,66,41,60,43,53,44,45,44,25,43,17,41,10,36,4,31,1,23,0,255}, // 0
  {6,14,27,1,27,69,255}, // 1
  {2,17,4,11,7,6,11,3,17,1,23,0,30,1,36,3,40,7,43,12,44,18,43,24,41,29,38,33,33,38,27,44,2,68,45,68,255}, // 2
  {4,2,42,2,19,31,24,31,32,32,37,34,42,38,44,43,45,50,44,57,41,62,36,66,30,69,23,70,17,70,12,68,8,66,4,62,1,58,255}, // 3
  {35,69,35,1,31,1,0,47,0,49,47,49,255}, // 4
  {42,2,8,2,5,32,8,30,11,28,15,27,19,26,23,26,31,27,37,30,41,34,44,40,45,47,44,55,41,61,36,66,30,69,22,70,16,69,11,68,7,66,3,63,1,60,255}, // 5
  {39,6,36,4,34,2,31,1,27,0,24,0,15,2,9,7,4,14,2,25,1,37,1,45,2,53,5,60,9,66,15,69,23,70,30,69,36,66,41,61,44,55,45,48,44,41,41,35,37,31,31,28,24,27,17,28,11,30,7,34,3,39,1,45,255}, // 6
  {2,2,45,2,15,69,255}, // 7
  {23,33,30,32,35,30,39,26,41,22,42,16,41,10,38,6,34,3,29,1,23,0,17,1,12,3,8,6,5,10,4,16,5,22,7,26,11,30,16,32,23,33,254,23,33,16,34,10,36,5,40,2,45,1,51,2,58,5,63,10,67,16,69,23,70,30,69,36,67,41,63,44,58,45,51,44,45,41,40,36,36,30,34,23,33,255}, // 8
  {7,64,10,66,12,68,15,69,19,70,22,70,31,68,37,63,42,56,44,45,45,33,45,25,44,17,41,10,37,4,31,1,23,0,16,1,10,4,5,9,2,15,1,22,2,29,5,35,9,39,15,42,22,43,29,42,35,40,39,36,43,31,45,25,255}, // 9,
  {9,35,37,35,255}, // unsynchronized clock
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
    lv_draw_line_dsc_t pen;
    lv_draw_line_dsc_init(&pen);
    pen.width = 10;
    pen.round_start = pen.round_end = 1;
    pen.color = lv_color_hex(0xF6EEE2);
    for (int i = 0; i < 4; ++i) {
      if (clip.x2 < x[i]-6 || clip.x1 > x[i]+53) continue;
      lv_point_t previous{};
      bool move = true;
      for (const auto* p = strokes[clock.value[i]]; *p != 255;) {
        if (*p == 254) { ++p; move = true; continue; }
        const lv_point_t next{lv_coord_t(x[i]+p[0]),lv_coord_t(67+p[1])};
        if (!move) lv_draw_line(ctx, &pen, &previous, &next);
        previous = next;
        move = false;
        p += 2;
      }
    }
    pen.color = clock.accent;
    pen.width = 11;
    for (int y : {88,116}) {
      const lv_point_t a{160,lv_coord_t(y)}, b{160,lv_coord_t(y+1)};
      lv_draw_line(ctx, &pen, &a, &b);
    }
  }
};
}
