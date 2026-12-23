#include "gofa_view.h"
#include "ui_theme.h"
#include "gofa_wire.h"
#include <initializer_list>
#include <cstdio>
#include <cstring>
#include <cassert>
using namespace gofa;
static lv_color_t pixels[240][320], stripe[320 * 12];
static void flush(lv_disp_drv_t* drv, const lv_area_t* a, lv_color_t* p) {
  for (int y = a->y1; y <= a->y2; y++) for (int x = a->x1; x <= a->x2; x++) pixels[y][x] = *p++;
  lv_disp_flush_ready(drv);
}
static bool night;
static void frame(const Data& d, const char* path, uint32_t now = 1000) {
  render(d, now);
  lv_refr_now(nullptr);
  assert(pixels[0][0].full == desk_ui::paint(desk_ui::canvas, night).full);
  assert(pixels[12][245].full == desk_ui::paint(desk_ui::surface, night).full);
  char name[64];
  snprintf(name, sizeof name, "%s%s", night ? "" : "day-", path);
  auto* file = fopen(name, "wb");
  assert(file);
  fprintf(file, "P6\n320 240\n255\n");
  for (const auto& row : pixels) for (auto c : row) {
    lv_color32_t x;
    x.full = lv_color_to32(c);
    fputc(x.ch.red, file); fputc(x.ch.green, file); fputc(x.ch.blue, file);
  }
  fclose(file);
}
static void checkHud() {
  auto* page = lv_scr_act();
  lv_obj_remove_style_all(page);
  static unsigned retries;
  retries = 0;
  auto* exit = build(page, true, night, [](lv_event_t*) { ++retries; });
  Data d;
  strcpy(d.mac, "AA:BB:CC:DD:EE:FF");
  frame(d, "setup.ppm");
  d.reset(Link::Waiting);
  frame(d, "wait.ppm");
  d.reset(Link::Connected);
  auto receive = [&](uint16_t id, std::initializer_list<uint8_t> bytes) {
    return decode(d, id, bytes.begin(), bytes.size(), 0);
  };
  assert(receive(0x3031, {8, 58}));
  assert(receive(0x3030, {8, 6, 16, 36, 24, 222, 2, 32, 12, 40, 216, 4}));
  assert(receive(0x3039, {10, 4, 8, 14, 16, 35}));
  assert(receive(0x3032, {8, 1}));
  assert(d.speed == 58 && d.limit() == 60 && d.signs[0].meters == 350 && d.signs[1].meters == 600);
  assert(d.seconds == 14*3600 + 35*60);
  assert(receive(0x3038, {8, 2, 18, 14, 'N','g','u','y',225,187,133,'n',' ','T','r',195,163,'i',
                          26, 9, 'L',195,170,' ','L',225,187,163,'i', 32, 4, 40, 150, 1}));
  assert(!strcmp(d.road, "Nguyễn Trãi") && !strcmp(d.next, "Lê Lợi") && d.meters == 150);
  assert(!receive(0x3038, {8, 2, 18, 2, 0xE1, 0xBB}));
  assert(!receive(0x3038, {26, 49, 1}));
  assert(!receive(0x3031, {8, 255, 255, 255, 255, 31}));
  assert(d.speed == -1 && !d.speeding(0));
  assert(receive(0x3031, {8, 58}));
  assert(!receive(0x3039, {10, 2, 8, 24}));
  assert(!receive(0x3030, {8, 2, 16, 128}));
  assert(d.speed == 58 && d.limit() == 60 && d.state == 2 && !strcmp(d.next, "Lê Lợi"));
  frame(d, "drive.ppm");
  d.speed = 108;
  d.limitId = 10;
  assert(receive(0x3033, {8, 1}));
  d.maneuver = 3;
  strcpy(d.next, "Điện Biên Phủ");
  d.meters = 1250;
  frame(d, "over.ppm");
  frame(d, "stale.ppm", 5000);
  lv_point_t retryPoint = {220, 190};
  auto* retryButton = lv_indev_search_obj(page, &retryPoint);
  assert(retryButton && retryButton != exit);
  lv_event_send(retryButton, LV_EVENT_SHORT_CLICKED, nullptr);
  assert(retries == 1);
  assert(d.stale(5000) && !d.stale(4999));
  const uint8_t resumed[] = {8, 60};
  assert(decode(d, 0x3031, resumed, sizeof resumed, 65000));
  assert(!d.stale(65000) && !d.speeding(65000));
  render(d, 65000);
  lv_refr_now(nullptr);
  assert(lv_indev_search_obj(page, &retryPoint) != retryButton);
  assert(receive(0x3038, {8, 4}));
  assert(!d.next[0] && !d.road[0] && !d.maneuver && !d.meters);
  d.speedAt = UINT32_MAX - 999;
  assert(d.stale(4000) && !d.stale(3999));
  d.reset(Link::Lost);
  assert(d.speed == -1 && d.limit() == -1 && !d.next[0] && !d.signs[0].id);
  frame(d, "lost.ppm");
  lv_point_t at = {270, 24};
  assert(lv_indev_search_obj(page, &at) == exit);
  for (int i = 0; i < 100; i++) {
    lv_obj_clean(page);
    build(page, i % 2, (i / 2) % 2);
    render(d, 1000);
    lv_refr_now(nullptr);
    assert(lv_mem_test() == LV_RES_OK);
  }
}

int main() {
  lv_init();
  lv_disp_draw_buf_t buf;
  lv_disp_draw_buf_init(&buf, stripe, nullptr, 320 * 12);
  lv_disp_drv_t dr;
  lv_disp_drv_init(&dr);
  dr.draw_buf = &buf; dr.flush_cb = flush; dr.hor_res = 320; dr.ver_res = 240;
  lv_disp_drv_register(&dr);
  night = true;
  checkHud();
  lv_obj_clean(lv_scr_act());
  night = false;
  checkHud();
}
