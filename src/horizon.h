#pragma once
#include <lvgl.h>

namespace horizon {
struct Palette {
  uint32_t sky, ink, secondary, far, mid, near, forest, trees, orb, halo, strip, line, action;
};
constexpr Palette day{0xF7EACE,0x243C35,0x40594B,0xC7C9A4,0xA2AF87,0x748F74,0x466A57,
                      0x385B4B,0xE6AA5C,0xEFCC92,0xF9F5E9,0xD6DBCA,0xDCE8D6};
constexpr Palette dusk{0x192B3A,0xEDF0DA,0xBECFC6,0x354955,0x3D5963,0x304E59,0x233D48,
                       0x1D343D,0xEBD3A0,0x2C3D48,0x203641,0x3E545B,0x354E57};

// All coordinates are local to the 320 x 176 landscape. LVGL clips the
// primitives to each display flush, without allocating a scene framebuffer.
inline void drawScene(lv_event_t* event) {
  const bool night = *static_cast<const bool*>(lv_event_get_user_data(event));
  const auto& palette = night ? dusk : day;
  auto* ctx = lv_event_get_draw_ctx(event);
  lv_area_t origin;
  lv_obj_get_coords(lv_event_get_target(event), &origin);
  lv_draw_rect_dsc_t paint;
  lv_draw_rect_dsc_init(&paint);
  auto disc = [&](int x, int y, int r, uint32_t rgb) {
    lv_area_t area;
    lv_area_set(&area, origin.x1+x-r, origin.y1+y-r, origin.x1+x+r, origin.y1+y+r);
    paint.bg_color = lv_color_hex(rgb);
    paint.radius = LV_RADIUS_CIRCLE;
    lv_draw_rect(ctx, &paint, &area);
  };
  disc(253,79,33,palette.halo);
  disc(253,79,24,palette.orb);
  if (night) {
    disc(262,71,21,palette.halo);
    constexpr lv_point_t stars[] = {{195,55},{216,38},{283,48},{303,77},{184,82},{291,92},{227,65}};
    for (auto star : stars) disc(star.x,star.y,1,palette.orb);
  }
  if (ctx->clip_area->y2 < origin.y1 + 100) return;
  paint.radius = 0;
  constexpr lv_point_t far[] = {{0,163},{41,155},{85,159},{132,143},{164,136},{186,124},{205,121},{232,103},{249,111},{265,124},{291,106},{320,102}};
  constexpr lv_point_t mid[] = {{0,170},{47,156},{90,162},{119,156},{151,159},{182,142},{207,135},{223,128},{243,135},{265,130},{291,119},{320,127}};
  constexpr lv_point_t nearRidge[] = {{0,158},{26,155},{58,160},{89,162},{122,157},{157,166},{179,164},{212,150},{232,151},{259,145},{282,142},{320,130}};
  constexpr lv_point_t forest[] = {{0,170},{40,165},{85,173},{119,167},{147,172},{184,167},{205,170},{238,158},{267,157},{285,152},{320,147}};
  auto ridge = [&](const auto& points, uint32_t rgb) {
    paint.bg_color = lv_color_hex(rgb);
    for (unsigned i = 1; i < sizeof(points)/sizeof(points[0]); ++i) {
      const auto a = points[i-1], b = points[i];
      lv_point_t quad[] = {a,b,{b.x,176},{a.x,176}};
      for (auto& point : quad) { point.x += origin.x1; point.y += origin.y1; }
      lv_draw_polygon(ctx, &paint, quad, 4);
    }
  };
  ridge(far,palette.far);
  ridge(mid,palette.mid);
  ridge(nearRidge,palette.near);
  ridge(forest,palette.forest);
  paint.bg_color = lv_color_hex(palette.trees);
  constexpr struct {int x,y,h;} trees[] = {{0,176,13},{12,173,10},{240,162,8},{248,161,13},
      {271,158,14},{283,157,22},{293,154,14},{305,153,29},{318,152,20}};
  for (const auto tree : trees) {
    for (int tier = 0; tier < 3; ++tier) {
      const int x = origin.x1 + tree.x, y = origin.y1 + tree.y;
      const int bottom = y - tree.h * (2-tier)/4;
      const int radius = (tier+2)*tree.h/15;
      const auto cx = static_cast<lv_coord_t>(x);
      const auto base = static_cast<lv_coord_t>(bottom);
      lv_point_t triangle[] = {{cx,static_cast<lv_coord_t>(bottom-tree.h/2)},
                               {static_cast<lv_coord_t>(x+radius),base},
                               {static_cast<lv_coord_t>(x-radius),base}};
      lv_draw_triangle(ctx, &paint, triangle);
    }
  }
}
}  // namespace horizon
