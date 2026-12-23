#ifdef DESKBUDDY_GOFA
#include "gofa_view.h"
#include "ui_theme.h"
#include <cstdio>
#include <cstring>

extern "C" {
LV_FONT_DECLARE(desk_font_vi_14)
LV_FONT_DECLARE(desk_font_vi_16)
LV_FONT_DECLARE(desk_font_vi_20)
}

namespace gofa {
namespace {
struct Palette {
  uint32_t bg, card, ink, secondary, accent, speeding, notice, divider, pressed;
};
constexpr Palette hudPalette(bool night) {
  constexpr auto tone = [](desk_ui::Ink ink, bool dark) {
    return dark ? desk_ui::tones[ink].night : desk_ui::tones[ink].day;
  };
  return {tone(desk_ui::canvas, night), tone(desk_ui::surface, night),
          tone(desk_ui::text, night), tone(desk_ui::muted, night),
          night ? 0x60E8BFu : 0x7A175Bu, night ? 0xFF574Fu : 0xB11120u,
          night ? 0xFFCE79u : 0x183A71u, night ? 0x574A59u : 0xB89E7Fu,
          tone(desk_ui::raised, night)};
}
constexpr Palette dark = hudPalette(true), light = hudPalette(false);
const auto* small = &desk_font_vi_14;
const auto* normal = &desk_font_vi_16;
const auto* big = &desk_font_vi_20;
const auto* number = &lv_font_montserrat_28_compressed;
struct Widgets {
  bool vi;
  const Palette* colors;
  lv_obj_t *dot, *clock, *wait, *message, *hint, *mac, *live, *speed, *limit, *street, *arrow, *turn, *next;
  lv_obj_t *sign[2], *range[2];
  lv_obj_t *retry, *alerts;
  Sign shown[2];
  uint32_t direction;
} w;

lv_obj_t* panel(lv_obj_t* p, int x, int y, int width, int height, uint32_t fill, int r = 0) {
  auto* obj = lv_obj_create(p);
  lv_obj_remove_style_all(obj);
  lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_pos(obj, x, y);
  lv_obj_set_size(obj, width, height);
  lv_obj_set_style_bg_color(obj, lv_color_hex(fill), 0);
  lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(obj, r, 0);
  return obj;
}
lv_obj_t* text(lv_obj_t* p, int x, int y, int width, const lv_font_t* font, uint32_t color,
               const char* value = "", lv_text_align_t align = LV_TEXT_ALIGN_CENTER) {
  auto* obj = lv_label_create(p);
  lv_obj_set_pos(obj, x, y);
  lv_obj_set_size(obj, width, font->line_height);
  lv_obj_set_style_text_align(obj, align, 0);
  lv_obj_set_style_text_font(obj, font, 0);
  lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
  lv_label_set_long_mode(obj, LV_LABEL_LONG_DOT);
  lv_label_set_text(obj, value);
  return obj;
}
void put(lv_obj_t* obj, const char* s) {
  if (strcmp(lv_label_get_text(obj), s)) lv_label_set_text(obj, s);
}
void visible(lv_obj_t* obj, bool show) {
  if (show) lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

void drawTurn(lv_event_t* ev) {
  auto* ctx = lv_event_get_draw_ctx(ev);
  lv_area_t bounds;
  lv_obj_get_coords(lv_event_get_target(ev), &bounds);
  lv_draw_line_dsc_t stroke;
  lv_draw_line_dsc_init(&stroke);
  stroke.width = 5;
  stroke.color = lv_color_hex(w.colors->accent);
  stroke.round_start = stroke.round_end = true;
  const auto d = w.direction;
  auto point = [&](int x, int y) -> lv_point_t {
    if (d == 3 || d == 5 || d == 7) x = 39 - x;
    return {lv_coord_t(bounds.x1 + x), lv_coord_t(bounds.y1 + y)};
  };
  auto line = [&](int x, int y, int a, int b) {
    const auto from = point(x, y), to = point(a, b);
    lv_draw_line(ctx, &stroke, &from, &to);
  };
  switch (d) {
    case 1: line(20,34,20,5); line(10,15,20,5); line(30,15,20,5); break;
    case 2: line(29,34,29,13); line(29,13,22,6); line(22,6,16,6); line(16,6,9,13);
            line(9,13,9,26); line(3,20,9,26); line(15,20,9,26); break;
    case 3: case 4: line(6,34,6,13); line(6,13,33,13); line(24,4,33,13); line(24,22,33,13); break;
    case 5: case 6: line(9,34,9,26); line(9,26,30,5); line(17,5,30,5); line(30,18,30,5); break;
    case 7: case 8: line(8,34,8,6); line(8,6,33,28); line(20,28,33,28); line(33,15,33,28); break;
    case 9: line(20,35,20,29); line(20,29,8,18); line(8,18,20,6); line(20,6,32,18);
            line(32,18,25,25); line(20,6,11,6); line(20,6,20,15); break;
    default: break;
  }
}

void distance(char* out, size_t size, uint32_t meters) {
  if (meters < 1000) snprintf(out, size, "%u m", unsigned(meters));
  else snprintf(out, size, "%u.%u km", unsigned(meters / 1000), unsigned(meters / 100 % 10));
}
const char* signTitle(uint32_t id) {
  switch (id) {
    case 12: return w.vi ? "Khu dân cư" : "Urban area";
    case 13: return w.vi ? "Hết khu dân cư" : "End urban area";
    case 14: return w.vi ? "Cấm vượt" : "No passing";
    case 15: return w.vi ? "Hết cấm vượt" : "End no passing";
    case 17: return w.vi ? "Trạm nghỉ" : "Rest stop";
    case 18: return w.vi ? "Trạm thu phí" : "Toll booth";
    case 21: return w.vi ? "Cấm rẽ trái" : "No left turn";
    case 22: return w.vi ? "Cấm rẽ phải" : "No right turn";
    case 23: return w.vi ? "Cấm trái/quay" : "No left/U-turn";
    case 24: return w.vi ? "Cấm phải/quay" : "No right/U-turn";
    case 25: case 26: return w.vi ? "Cấm quay đầu" : "No U-turn";
    case 27: return w.vi ? "Cấm đi thẳng" : "No straight";
    case 32: return "Camera";
    case 33: return w.vi ? "Camera phạt" : "Traffic camera";
    case 34: return w.vi ? "Cam đèn đỏ" : "Red light cam";
    case 36: return "Camera AI";
    default: return "";
  }
}
} // namespace

lv_obj_t* build(lv_obj_t* page, bool vi, bool night, lv_event_cb_t reconnect) {
  w = {};
  w.vi = vi;
  const auto& c = night ? dark : light;
  w.colors = &c;
  auto* root = panel(page, 0, 0, 320, 240, c.bg);
  w.dot = panel(root, 12, 19, 8, 8, c.notice, 4);
  text(root, 27, 10, 73, big, c.ink, "GOFA", LV_TEXT_ALIGN_LEFT);
  w.clock = text(root, 105, 10, 110, big, c.secondary);
  auto* exit = panel(root, 232, 2, 82, 44, c.card, 10);
  lv_obj_add_flag(exit, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_bg_color(exit, lv_color_hex(c.pressed), LV_STATE_PRESSED);
  text(exit, 7, 13, 18, &lv_font_montserrat_16, c.ink, LV_SYMBOL_LEFT);
  text(exit, 22, 10, 55, normal, c.ink, vi ? "Thoát" : "Exit");
  w.wait = panel(root, 0, 48, 320, 192, c.bg);
  text(w.wait, 0, 6, 320, number, c.accent, LV_SYMBOL_BLUETOOTH);
  w.message = text(w.wait, 4, 46, 312, big, c.ink);
  w.hint = text(w.wait, 4, 80, 312, small, c.secondary);
  auto* box = panel(w.wait, 12, 116, 296, 64, c.card, 10);
  text(box, 0, 4, 296, small, c.secondary, "Bluetooth MAC");
  w.mac = text(box, 0, 26, 296, big, c.accent);
  w.live = panel(root, 0, 48, 320, 192, c.bg);
  w.speed = text(w.live, 2, 0, 110, &lv_font_montserrat_48, c.ink);
  text(w.live, 0, 54, 113, normal, c.ink, "km/h");
  auto* ring = panel(w.live, 22, 84, 70, 70, 0xFFFFFF, 35);
  lv_obj_set_style_border_width(ring, 6, 0);
  lv_obj_set_style_border_color(ring, lv_color_hex(0xEC403A), 0);
  w.limit = text(ring, 0, 0, 58, number, 0x101722);
  lv_obj_center(w.limit);
  text(w.live, 0, 158, 114, normal, c.ink, vi ? "Giới hạn" : "Limit");
  panel(w.live, 114, 3, 1, 178, c.divider);
  w.arrow = panel(w.live, 126, 3, 40, 40, c.bg);
  lv_obj_add_event_cb(w.arrow, drawTurn, LV_EVENT_DRAW_MAIN, nullptr);
  w.turn = text(w.live, 171, 6, 143, number, c.accent, "", LV_TEXT_ALIGN_LEFT);
  w.next = text(w.live, 126, 48, 187, big, c.ink, "", LV_TEXT_ALIGN_LEFT);
  w.street = text(w.live, 126, 76, 187, normal, c.ink, "", LV_TEXT_ALIGN_LEFT);
  auto* alerts = w.alerts = panel(w.live, 123, 107, 190, 78, c.card, 10);
  panel(alerts, 9, 38, 172, 1, c.divider);
  for (int i = 0; i < 2; ++i) {
    w.sign[i] = text(alerts, 7, 8 + i*38, 108, normal, c.notice, "", LV_TEXT_ALIGN_LEFT);
    w.range[i] = text(alerts, 117, 8 + i*38, 67, normal, c.ink, "", LV_TEXT_ALIGN_RIGHT);
  }
  w.retry = panel(w.live, 123, 116, 190, 56, c.card, 10);
  lv_obj_add_flag(w.retry, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_bg_color(w.retry, lv_color_hex(c.pressed), LV_STATE_PRESSED);
  if (reconnect) lv_obj_add_event_cb(w.retry, reconnect, LV_EVENT_SHORT_CLICKED, nullptr);
  text(w.retry, 0, 16, 190, big, c.accent, vi ? "Kết nối lại" : "Reconnect");
  visible(w.retry, false);
  visible(w.live, false);
  return exit;
}

void render(const Data& data, uint32_t now) {
  const auto& c = *w.colors;
  const bool vi = w.vi;
  char buf[32]{};
  const bool linked = data.link == Link::Connected;
  const bool paused = linked && data.stale(now);
  visible(w.wait, !linked);
  visible(w.live, linked);
  visible(w.alerts, !paused);
  visible(w.retry, paused);
  const auto tint = lv_color_hex(linked && !paused ? c.accent : c.notice);
  if (lv_obj_get_style_bg_color(w.dot, 0).full != tint.full) lv_obj_set_style_bg_color(w.dot, tint, 0);
  if (linked && data.seconds >= 0) {
    const unsigned mins = (data.seconds + uint32_t(now - data.syncAt) / 1000) / 60;
    snprintf(buf, sizeof(buf), "%02u:%02u", mins / 60 % 24, mins % 60);
  }
  put(w.clock, buf);
  if (!linked) {
    const bool setup = data.link == Link::Setup, error = data.link == Link::Error;
    put(w.message, setup ? (vi ? "Chưa cấu hình GOFA" : "GOFA setup required") :
        error ? (vi ? "Lỗi Bluetooth" : "Bluetooth error") :
        data.link == Link::Waiting ? (vi ? "Chờ kết nối" : "Waiting for phone") :
        (vi ? "Mất kết nối" : "Disconnected"));
    put(w.hint, setup ? (vi ? "Đăng ký MAC và lấy cấu hình từ GOFA" : "Register MAC and request GOFA settings") :
        error ? (vi ? "Thoát và mở lại GOFA" : "Exit and reopen GOFA") :
        (vi ? "Mở GOFA trên điện thoại và kết nối HUD" : "Open GOFA on your phone and connect HUD"));
    put(w.mac, data.mac);
    return;
  }
  snprintf(buf, sizeof(buf), "%d", data.speed);
  const bool unknownSpeed = paused || data.speed < 0;
  // The compact 48 px face contains digits only.
  const auto* speedFont = unknownSpeed ? number : &lv_font_montserrat_48;
  if (lv_obj_get_style_text_font(w.speed, 0) != speedFont) {
    lv_obj_set_style_text_font(w.speed, speedFont, 0);
    lv_obj_set_y(w.speed, unknownSpeed ? 10 : 0);
  }
  put(w.speed, unknownSpeed ? "--" : buf);
  const auto speedColor = lv_color_hex(data.speeding(now) ? c.speeding : c.ink);
  if (lv_obj_get_style_text_color(w.speed, 0).full != speedColor.full) lv_obj_set_style_text_color(w.speed, speedColor, 0);
  snprintf(buf, sizeof(buf), "%d", data.limit());
  put(w.limit, paused || data.limit() < 0 ? "--" : buf);
  const auto d = !paused && data.state == 2 ? data.maneuver : 0;
  if (d != w.direction) { w.direction = d; lv_obj_invalidate(w.arrow); }
  distance(buf, sizeof(buf), data.meters);
  put(w.turn, d ? buf : "");
  if (paused) {
    put(w.next, vi ? "Chờ tốc độ" : "Waiting for speed");
    put(w.street, vi ? "Bluetooth đã kết nối" : "Bluetooth connected");
    return;
  }
  put(w.next, data.state == 2 ? data.next : data.state == 3 ? (vi ? "Đã đến nơi" : "Arrived") :
      data.state == 4 ? (vi ? "Tính lại tuyến" : "Rerouting") : (vi ? "Chưa dẫn đường" : "No route"));
  put(w.street, data.road);
  for (int i = 0; i < 2; ++i) {
    const auto& sign = data.signs[i];
    // Avoid remeasuring and invalidating unchanged rows on every HUD tick.
    if (w.shown[i].id == sign.id && w.shown[i].meters == sign.meters) continue;
    w.shown[i] = sign;
    const char* title = signTitle(sign.id);
    if (sign.id >= 3 && sign.id <= 11) {
      snprintf(buf, sizeof(buf), "%u km/h", sign.id == 11 ? 120u : unsigned(sign.id * 10));
      title = buf;
    }
    if (!*title) {
      put(w.sign[i], "");
      put(w.range[i], "");
      continue;
    }
    char meters[24];
    distance(meters, sizeof(meters), sign.meters);
    auto widthOf = [](const char* value, const lv_font_t* font) {
      return lv_txt_get_width(value, strlen(value), font, 0, LV_TEXT_FLAG_NONE);
    };
    // Reserve 7 px left, 7 px between columns and 6 px right in the 190 px card.
    constexpr int available = 170;
    const int titleWidth = widthOf(title, normal);
    const auto* rangeFace = normal;
    int space = widthOf(meters, normal);
    if (titleWidth + space > available) {
      rangeFace = small;
      space = widthOf(meters, small);
    }
    const auto* signFace = titleWidth + space > available ? small : normal;
    const int middle = 19 + i * 38;
    lv_obj_set_width(w.sign[i], available - space);
    lv_obj_set_width(w.range[i], space);
    lv_obj_set_x(w.range[i], 184 - space);
    lv_obj_set_style_text_font(w.sign[i], signFace, 0);
    lv_obj_set_style_text_font(w.range[i], rangeFace, 0);
    lv_obj_set_y(w.sign[i], middle - signFace->line_height / 2);
    lv_obj_set_y(w.range[i], middle - rangeFace->line_height / 2);
    put(w.sign[i], title);
    put(w.range[i], meters);
  }
}
} // namespace gofa
#endif
