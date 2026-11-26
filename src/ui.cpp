// Desk Buddy — LVGL UI. 320x240 landscape, dark theme like the
// Google Weather screenshot the user sent: big temp, yellow hourly curve,
// 8-day strip below. Home tile = clock + weather together (decor page).
#include "ui.h"
#include "config.h"
#include <esp_arduino_version.h>
#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>
#include <SPI.h>
#include <time.h>

static TFT_eSPI tft;
static SPIClass touchSPI(VSPI);
static XPT2046_Touchscreen ts(33, 36);  // CS 33, IRQ 36
static lv_disp_draw_buf_t drawBuf;
static lv_color_t buf1[320 * 24];
static lv_disp_drv_t dispDrv;
static lv_indev_drv_t indevDrv;

// Touch calibration (raw XPT2046). If touch is mirrored / offset on your
// unit, adjust these four numbers — see README "Cam ung lech".
#define TOUCH_X_MIN 200
#define TOUCH_X_MAX 3900
#define TOUCH_Y_MIN 200
#define TOUCH_Y_MAX 3900

static lv_obj_t *tv;
static lv_obj_t *tileHome, *tileTimer, *tileLights, *tilePrinter, *tileSettings;
// Home
static lv_obj_t *lblClock, *lblDate, *lblSun, *lblTemp, *lblCond, *lblLoc;
static lv_obj_t *lblPrecip, *lblHum, *lblWind, *lblWxUpdated;
static lv_obj_t *chartHourly; static lv_chart_series_t *serHourly;
static lv_obj_t *lblHour[8]; static lv_obj_t *lblDay[8];
static lv_obj_t *lblDayTemp[8]; static lv_obj_t *lblDayCode[8];
// Timer
static lv_obj_t *lblCd, *arcCd, *lblSw, *lblAlarm[2];
static lv_obj_t *alarmBtn[2], *alarmSw[2];
// Lights
static lv_obj_t *swBulb, *sldBright, *sldTemp, *lblBulbState;
static lv_obj_t *swTerr, *swFish, *swPlug, *lblPlugPower;
// Printer
static lv_obj_t *lblPrintState, *lblFile, *barProg, *lblProg, *lblLayer;
static lv_obj_t *lblNozzle, *lblBed, *lblFanZ, *lblPrintTime, *lblPlugLine;
static lv_obj_t *btnPause, *btnCancel; static bool cancelArmed = false;
// Settings
static lv_obj_t *lblWifi, *lblVer, *lblStatus, *sldBacklight;
static lv_obj_t *toast = nullptr; static unsigned long toastUntil = 0;
void buildHome(); void buildTimer(); void buildLights(); void buildPrinter(); void buildSettings();
extern PrinterData g_printerCache;

static uint32_t colBg = 0x0F172A, colCard = 0x1E293B, colText = 0xF8FAFC,
                colMuted = 0x94A3B8, colAccent = 0xF59E0B, colGreen = 0x22C55E,
                colRed = 0xEF4444, colBlue = 0x38BDF8;

static lv_obj_t* label(lv_obj_t* p, const char* t, const lv_font_t* f, uint32_t c, int x, int y) {
  auto* o = lv_label_create(p);
  lv_label_set_text(o, t);
  lv_obj_set_style_text_font(o, f, 0);
  lv_obj_set_style_text_color(o, lv_color_hex(c), 0);
  lv_obj_set_pos(o, x, y);
  return o;
}
static lv_obj_t* card(lv_obj_t* p, int x, int y, int w, int h) {
  auto* o = lv_obj_create(p);
  lv_obj_set_pos(o, x, y); lv_obj_set_size(o, w, h);
  lv_obj_set_style_bg_color(o, lv_color_hex(colCard), 0);
  lv_obj_set_style_radius(o, 10, 0);
  lv_obj_set_style_border_width(o, 0, 0);
  lv_obj_set_style_pad_all(o, 6, 0);
  return o;
}
static void flushCb(lv_disp_drv_t* d, const lv_area_t* a, lv_color_t* c) {
  uint32_t w = a->x2 - a->x1 + 1, h = a->y2 - a->y1 + 1;
  tft.startWrite();
  tft.setAddrWindow(a->x1, a->y1, w, h);
  tft.pushColors((uint16_t*)&c->full, w * h, true);
  tft.endWrite();
  lv_disp_flush_ready(d);
}
static void touchCb(lv_indev_drv_t* d, lv_indev_data_t* data) {
  if (ts.touched()) {
    TS_Point p = ts.getPoint();
    // Portrait raw -> landscape screen: swap axes, invert Y.
    int sx = map(p.y, TOUCH_Y_MIN, TOUCH_Y_MAX, 0, 319);
    int sy = map(p.x, TOUCH_X_MIN, TOUCH_X_MAX, 239, 0);
    data->point.x = constrain(sx, 0, 319);
    data->point.y = constrain(sy, 0, 239);
    data->state = LV_INDEV_STATE_PR;
  } else data->state = LV_INDEV_STATE_REL;
}
static void onTileChange(lv_event_t* e) { beepTouch(); (void)e; }

// ---- event handlers (static, no capture) ----
static void evBright(lv_event_t* e) {
  int pct = lv_slider_get_value((lv_obj_t*)lv_event_get_target(e));
  tuyaSetBulbBright(pct);
}
static void evTemp(lv_event_t* e) {
  int pct = lv_slider_get_value((lv_obj_t*)lv_event_get_target(e));
  tuyaSetBulbTemp(pct);
}
static void evBulbSw(lv_event_t* e) {
  bool on = lv_obj_has_state((lv_obj_t*)lv_event_get_target(e), LV_STATE_CHECKED);
  tuyaSetBulb(on);
}
static void evSwitch(lv_event_t* e) {
  int idx = (int)(intptr_t)lv_event_get_user_data(e);
  bool on = lv_obj_has_state((lv_obj_t*)lv_event_get_target(e), LV_STATE_CHECKED);
  if (idx == 2) tuyaSetPlug(on); else tuyaSetSwitch(idx, on);
}
static void evColour(lv_event_t* e) {
  int preset = (int)(intptr_t)lv_event_get_user_data(e);
  // 0 warm white, 1 cool white, 2 red, 3 green, 4 blue
  if (preset == 0) tuyaSetBulbWhite(0);
  else if (preset == 1) tuyaSetBulbWhite(100);
  else {
    int h = preset == 2 ? 0 : preset == 3 ? 120 : 240;
    tuyaSetBulbColour(h, 1000, 1000);
  }
}
static void evCdPreset(lv_event_t* e) {
  int mins = (int)(intptr_t)lv_event_get_user_data(e);
  g_timer.cdStart(mins * 60L);
}
static void evCdStart(lv_event_t* e) {
  if (g_timer.cdRunning) { g_timer.cdRunning = false; }
  else if (g_timer.cdLeftSec > 0) { g_timer.cdRunning = true; g_timer.cdLastTickMs = millis(); }
  else g_timer.cdStart(5 * 60L);
}
static void evCdCancel(lv_event_t* e) { g_timer.cdStop(); }
static void evSwStart(lv_event_t* e) {
  if (g_timer.swRunning) { g_timer.swAccumMs += millis() - g_timer.swStartMs; g_timer.swRunning = false; }
  else { g_timer.swStartMs = millis(); g_timer.swRunning = true; }
}
static void evSwReset(lv_event_t* e) { g_timer.swRunning = false; g_timer.swAccumMs = 0; }
static void evAlarmToggle(lv_event_t* e) {
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  g_timer.alarms[i].enabled = lv_obj_has_state((lv_obj_t*)lv_event_get_target(e), LV_STATE_CHECKED);
}
static void evAlarmPlus(lv_event_t* e) {
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  g_timer.alarms[i].minute += 10; if (g_timer.alarms[i].minute >= 60) { g_timer.alarms[i].minute -= 60; g_timer.alarms[i].hour = (g_timer.alarms[i].hour + 1) % 24; }
}
static void evPause(lv_event_t* e) {
  if (String(g_printerCache.state) == "paused") printerPost("/printer/print/resume");
  else printerPost("/printer/print/pause");
}
static void evCancel(lv_event_t* e) {
  if (!cancelArmed) { cancelArmed = true; lv_label_set_text(lv_obj_get_child((lv_obj_t*)lv_event_get_target(e), 0), "Sure?"); return; }
  cancelArmed = false;
  printerPost("/printer/print/cancel");
  lv_label_set_text(lv_obj_get_child((lv_obj_t*)lv_event_get_target(e), 0), "Cancel");
}
static void evBacklight(lv_event_t* e) {
  uiBacklight(lv_slider_get_value((lv_obj_t*)lv_event_get_target(e)));
}
static void evBeep(lv_event_t* e) { beepAlarm(); }
static void evOta(lv_event_t* e);
static void evReboot(lv_event_t* e) { ESP.restart(); }

static lv_obj_t* btn(lv_obj_t* p, const char* t, int x, int y, int w, int h, lv_event_cb_t cb, void* ud = nullptr) {
  auto* b = lv_btn_create(p);
  lv_obj_set_pos(b, x, y); lv_obj_set_size(b, w, h);
  lv_obj_set_style_bg_color(b, lv_color_hex(colCard), 0);
  lv_obj_set_style_radius(b, 8, 0);
  auto* l = lv_label_create(b); lv_label_set_text(l, t);
  lv_obj_center(l);
  if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, ud);
  return b;
}

void uiBegin() {
  tft.init();
  tft.setRotation(1);
  tft.fillScreen(TFT_BLACK);
  pinMode(PIN_BACKLIGHT, OUTPUT);
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(PIN_BACKLIGHT, 5000, 8);
#else
  ledcSetup(1, 5000, 8); ledcAttachPin(PIN_BACKLIGHT, 1);
#endif
  uiBacklight(90);
  touchSPI.begin(25, 39, 32, 33);
  ts.begin(touchSPI); ts.setRotation(1);

  lv_init();
  lv_disp_draw_buf_init(&drawBuf, buf1, nullptr, 320 * 24);
  lv_disp_drv_init(&dispDrv);
  dispDrv.hor_res = 320; dispDrv.ver_res = 240;
  dispDrv.flush_cb = flushCb; dispDrv.draw_buf = &drawBuf;
  lv_disp_drv_register(&dispDrv);
  lv_indev_drv_init(&indevDrv);
  indevDrv.type = LV_INDEV_TYPE_POINTER; indevDrv.read_cb = touchCb;
  lv_indev_drv_register(&indevDrv);
  lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(colBg), 0);

  tv = lv_tileview_create(lv_scr_act());
  lv_obj_set_size(tv, 320, 240);
  lv_obj_set_scrollbar_mode(tv, LV_SCROLLBAR_MODE_OFF);
  lv_obj_add_event_cb(tv, onTileChange, LV_EVENT_VALUE_CHANGED, nullptr);
  tileHome = lv_tileview_add_tile(tv, 0, 0, LV_DIR_RIGHT);
  tileTimer = lv_tileview_add_tile(tv, 1, 0, LV_DIR_LEFT | LV_DIR_RIGHT);
  tileLights = lv_tileview_add_tile(tv, 2, 0, LV_DIR_LEFT | LV_DIR_RIGHT);
  tilePrinter = lv_tileview_add_tile(tv, 3, 0, LV_DIR_LEFT | LV_DIR_RIGHT);
  tileSettings = lv_tileview_add_tile(tv, 4, 0, LV_DIR_LEFT);
  for (auto* t : {tileHome, tileTimer, tileLights, tilePrinter, tileSettings})
    lv_obj_set_style_bg_color(t, lv_color_hex(colBg), 0);

  buildHome(); buildTimer(); buildLights(); buildPrinter(); buildSettings();
  // LVGL 8.3 tileview has no set_tile API; the first added tile (0,0)
  // is active by default, so nothing to do here.
}
void uiTick() {
  lv_timer_handler();
  if (toast && millis() > toastUntil) { lv_obj_del(toast); toast = nullptr; }
  delay(5);
}
void uiBacklight(int pct) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(PIN_BACKLIGHT, map(constrain(pct, 5, 100), 0, 100, 0, 255));
#else
  ledcWrite(1, map(constrain(pct, 5, 100), 0, 100, 0, 255));
#endif
}
void uiShowToast(const char* msg) {
  if (toast) lv_obj_del(toast);
  toast = label(lv_scr_act(), msg, &lv_font_montserrat_14, colText, 60, 210);
  lv_obj_set_style_bg_color(toast, lv_color_hex(colCard), 0);
  toastUntil = millis() + 2500;
}

// ---------------- Home tile ----------------
void buildHome() {
  lblLoc = label(tileHome, "Tan Phu, Dong Nai", &lv_font_montserrat_14, colMuted, 8, 6);
  lblWxUpdated = label(tileHome, "", &lv_font_montserrat_12, colMuted, 210, 8);
  lblClock = label(tileHome, "--:--", &lv_font_montserrat_48, colText, 8, 26);
  lblDate = label(tileHome, "Thursday", &lv_font_montserrat_16, colMuted, 10, 78);
  lblSun = label(tileHome, "Sunrise --:--  Sunset --:--", &lv_font_montserrat_12, colMuted, 10, 100);
  lblTemp = label(tileHome, "--°", &lv_font_montserrat_48, colText, 180, 26);
  lblCond = label(tileHome, "--", &lv_font_montserrat_14, colText, 182, 80);
  lblPrecip = label(tileHome, "Rain --%", &lv_font_montserrat_12, colBlue, 182, 100);
  lblHum = label(tileHome, "Hum --%", &lv_font_montserrat_12, colMuted, 182, 116);
  lblWind = label(tileHome, "Wind -- km/h", &lv_font_montserrat_12, colMuted, 250, 116);
  // Hourly chart (yellow curve, like the screenshot)
  chartHourly = lv_chart_create(tileHome);
  lv_obj_set_pos(chartHourly, 8, 138); lv_obj_set_size(chartHourly, 304, 52);
  lv_chart_set_type(chartHourly, LV_CHART_TYPE_LINE);
  lv_chart_set_point_count(chartHourly, 8);
  lv_chart_set_range(chartHourly, LV_CHART_AXIS_PRIMARY_Y, 15, 40);
  lv_obj_set_style_bg_color(chartHourly, lv_color_hex(colCard), 0);
  lv_obj_set_style_border_width(chartHourly, 0, 0);
  serHourly = lv_chart_add_series(chartHourly, lv_color_hex(colAccent), LV_CHART_AXIS_PRIMARY_Y);
  for (int i = 0; i < 8; i++) {
    lblHour[i] = label(tileHome, "--", &lv_font_montserrat_12, colMuted, 12 + i * 38, 192);
  }
  // Daily strip, 8 days
  for (int i = 0; i < 8; i++) {
    int x = 8 + i * 39;
    lblDay[i] = label(tileHome, "--", &lv_font_montserrat_12, colMuted, x, 208);
    lblDayCode[i] = label(tileHome, "", &lv_font_montserrat_12, colText, x, 220);
    lv_obj_add_flag(lblDayCode[i], LV_OBJ_FLAG_HIDDEN);  // code folded into temp line
    lblDayTemp[i] = label(tileHome, "--", &lv_font_montserrat_12, colText, x, 222);
  }
}
// ---------------- Timer tile ----------------
void buildTimer() {
  label(tileTimer, "Timer", &lv_font_montserrat_20, colText, 8, 6);
  arcCd = lv_arc_create(tileTimer);
  lv_obj_set_pos(arcCd, 8, 32); lv_obj_set_size(arcCd, 110, 110);
  lv_arc_set_range(arcCd, 0, 100); lv_arc_set_value(arcCd, 0);
  lblCd = label(tileTimer, "05:00", &lv_font_montserrat_28, colText, 28, 72);
  const char* presets[5] = {"5m", "10m", "15m", "30m", "60m"};
  int mins[5] = {5, 10, 15, 30, 60};
  for (int i = 0; i < 5; i++)
    btn(tileTimer, presets[i], 130 + (i % 3) * 62, 36 + (i / 3) * 42, 56, 36, evCdPreset, (void*)(intptr_t)mins[i]);
  btn(tileTimer, "Start/Pause", 130, 122, 118, 36, evCdStart);
  btn(tileTimer, "Cancel", 254, 122, 58, 36, evCdCancel);
  label(tileTimer, "Stopwatch", &lv_font_montserrat_16, colText, 8, 168);
  lblSw = label(tileTimer, "00:00", &lv_font_montserrat_20, colText, 110, 164);
  btn(tileTimer, "Start/Stop", 190, 164, 70, 30, evSwStart);
  btn(tileTimer, "Reset", 266, 164, 46, 30, evSwReset);
  label(tileTimer, "Alarms: tap time +10m, switch on/off", &lv_font_montserrat_12, colMuted, 8, 200);
  alarmBtn[0] = btn(tileTimer, "A1 --:--", 8, 216, 100, 22, evAlarmPlus, (void*)(intptr_t)0);
  alarmSw[0] = lv_switch_create(tileTimer); lv_obj_set_pos(alarmSw[0], 112, 216); lv_obj_set_size(alarmSw[0], 36, 20);
  lv_obj_add_event_cb(alarmSw[0], evAlarmToggle, LV_EVENT_VALUE_CHANGED, (void*)(intptr_t)0);
  alarmBtn[1] = btn(tileTimer, "A2 --:--", 160, 216, 100, 22, evAlarmPlus, (void*)(intptr_t)1);
  alarmSw[1] = lv_switch_create(tileTimer); lv_obj_set_pos(alarmSw[1], 264, 216); lv_obj_set_size(alarmSw[1], 36, 20);
  lv_obj_add_event_cb(alarmSw[1], evAlarmToggle, LV_EVENT_VALUE_CHANGED, (void*)(intptr_t)1);
  lblAlarm[0] = lv_obj_get_child(alarmBtn[0], 0);
  lblAlarm[1] = lv_obj_get_child(alarmBtn[1], 0);
}
// ---------------- Lights tile ----------------
void buildLights() {
  label(tileLights, "Lights — Tuya LAN", &lv_font_montserrat_16, colText, 8, 4);
  auto* c = card(tileLights, 8, 26, 304, 104);
  label(c, "Light Bedroom", &lv_font_montserrat_16, colText, 6, 4);
  lblBulbState = label(c, "off", &lv_font_montserrat_12, colMuted, 150, 8);
  swBulb = lv_switch_create(c); lv_obj_set_pos(swBulb, 260, 4);
  lv_obj_add_event_cb(swBulb, evBulbSw, LV_EVENT_VALUE_CHANGED, nullptr);
  label(c, "Bright", &lv_font_montserrat_12, colMuted, 6, 36);
  sldBright = lv_slider_create(c); lv_obj_set_pos(sldBright, 60, 34); lv_obj_set_size(sldBright, 230, 14);
  lv_slider_set_range(sldBright, 1, 100); lv_slider_set_value(sldBright, 50, LV_ANIM_OFF);
  lv_obj_add_event_cb(sldBright, evBright, LV_EVENT_VALUE_CHANGED, nullptr);
  label(c, "Warm-Cool", &lv_font_montserrat_12, colMuted, 6, 62);
  sldTemp = lv_slider_create(c); lv_obj_set_pos(sldTemp, 60, 60); lv_obj_set_size(sldTemp, 230, 14);
  lv_slider_set_range(sldTemp, 0, 100); lv_slider_set_value(sldTemp, 50, LV_ANIM_OFF);
  lv_obj_add_event_cb(sldTemp, evTemp, LV_EVENT_VALUE_CHANGED, nullptr);
  btn(c, "Warm", 6, 80, 52, 22, evColour, (void*)(intptr_t)0);
  btn(c, "White", 64, 80, 52, 22, evColour, (void*)(intptr_t)1);
  btn(c, "Red", 122, 80, 52, 22, evColour, (void*)(intptr_t)2);
  btn(c, "Green", 180, 80, 52, 22, evColour, (void*)(intptr_t)3);
  btn(c, "Blue", 238, 80, 52, 22, evColour, (void*)(intptr_t)4);
  // Switches row
  auto* c2 = card(tileLights, 8, 138, 98, 92);
  label(c2, "Terrarium", &lv_font_montserrat_14, colText, 6, 4);
  swTerr = lv_switch_create(c2); lv_obj_set_pos(swTerr, 6, 30);
  lv_obj_add_event_cb(swTerr, evSwitch, LV_EVENT_VALUE_CHANGED, (void*)(intptr_t)0);
  auto* c3 = card(tileLights, 111, 138, 98, 92);
  label(c3, "Fish Tank", &lv_font_montserrat_14, colText, 6, 4);
  swFish = lv_switch_create(c3); lv_obj_set_pos(swFish, 6, 30);
  lv_obj_add_event_cb(swFish, evSwitch, LV_EVENT_VALUE_CHANGED, (void*)(intptr_t)1);
  auto* c4 = card(tileLights, 214, 138, 98, 92);
  label(c4, "Plug i7", &lv_font_montserrat_14, colText, 6, 4);
  swPlug = lv_switch_create(c4); lv_obj_set_pos(swPlug, 6, 30);
  lv_obj_add_event_cb(swPlug, evSwitch, LV_EVENT_VALUE_CHANGED, (void*)(intptr_t)2);
  lblPlugPower = label(c4, "-- W", &lv_font_montserrat_12, colMuted, 6, 64);
}
// ---------------- Printer tile ----------------
void buildPrinter() {
  label(tilePrinter, "SPARKX i7", &lv_font_montserrat_16, colText, 8, 4);
  lblPrintState = label(tilePrinter, "unknown", &lv_font_montserrat_14, colAccent, 120, 6);
  lblFile = label(tilePrinter, "--", &lv_font_montserrat_12, colMuted, 8, 26);
  lv_label_set_long_mode(lblFile, LV_LABEL_LONG_SCROLL_CIRCULAR);
  lv_obj_set_width(lblFile, 304);
  barProg = lv_bar_create(tilePrinter);
  lv_obj_set_pos(barProg, 8, 48); lv_obj_set_size(barProg, 240, 18);
  lv_bar_set_range(barProg, 0, 100);
  lblProg = label(tilePrinter, "--%", &lv_font_montserrat_20, colText, 256, 44);
  lblLayer = label(tilePrinter, "Layer -- / --", &lv_font_montserrat_12, colMuted, 8, 72);
  lblPrintTime = label(tilePrinter, "Elapsed --  Left --", &lv_font_montserrat_12, colMuted, 150, 72);
  lblNozzle = label(tilePrinter, "Nozzle -- / -- C", &lv_font_montserrat_14, colText, 8, 96);
  lblBed = label(tilePrinter, "Bed -- / -- C", &lv_font_montserrat_14, colText, 170, 96);
  lblFanZ = label(tilePrinter, "Fan --%   Z -- mm", &lv_font_montserrat_12, colMuted, 8, 120);
  lblPlugLine = label(tilePrinter, "Plug: -- W", &lv_font_montserrat_12, colMuted, 8, 138);
  btnPause = btn(tilePrinter, "Pause", 8, 168, 140, 40, evPause);
  btnCancel = btn(tilePrinter, "Cancel", 164, 168, 140, 40, evCancel);
  label(tilePrinter, "Swipe: Home | Timer | Lights | Printer | Settings", &lv_font_montserrat_12, colMuted, 8, 218);
}
// ---------------- Settings tile ----------------
void buildSettings() {
  label(tileSettings, "Settings", &lv_font_montserrat_20, colText, 8, 6);
  lblWifi = label(tileSettings, "WiFi: --", &lv_font_montserrat_14, colText, 8, 36);
  lblVer = label(tileSettings, "DeskBuddy v" FW_VERSION, &lv_font_montserrat_12, colMuted, 8, 60);
  lblStatus = label(tileSettings, "", &lv_font_montserrat_12, colMuted, 8, 80);
  lv_label_set_long_mode(lblStatus, LV_LABEL_LONG_SCROLL_CIRCULAR); lv_obj_set_width(lblStatus, 304);
  label(tileSettings, "Backlight", &lv_font_montserrat_14, colText, 8, 106);
  sldBacklight = lv_slider_create(tileSettings); lv_obj_set_pos(sldBacklight, 100, 104); lv_obj_set_size(sldBacklight, 200, 16);
  lv_slider_set_range(sldBacklight, 10, 100); lv_slider_set_value(sldBacklight, 90, LV_ANIM_OFF);
  lv_obj_add_event_cb(sldBacklight, evBacklight, LV_EVENT_VALUE_CHANGED, nullptr);
  btn(tileSettings, "Test sound", 8, 140, 140, 36, evBeep);
  btn(tileSettings, "Check OTA", 164, 140, 140, 36, evOta);
  btn(tileSettings, "Reboot", 8, 186, 140, 36, evReboot);
  label(tileSettings, "OTA: GitHub Releases + http://<ip>/update", &lv_font_montserrat_12, colMuted, 8, 226);
}
static void evOta(lv_event_t* e) {
  extern void otaCheckGithub();
  uiSetStatus("Checking GitHub OTA...");
  otaCheckGithub();
}

// ---------------- Updates ----------------
static void fmtHMS(long sec, char* out, size_t n) {
  if (sec < 0) sec = 0;
  snprintf(out, n, "%02ld:%02ld:%02ld", sec / 3600, (sec / 60) % 60, sec % 60);
}
static void fmtMS(long sec, char* out, size_t n) {
  if (sec < 0) sec = 0;
  snprintf(out, n, "%02ld:%02ld", sec / 60, sec % 60);
}
void uiUpdateClock() {
  time_t now = time(nullptr);
  struct tm tmv; if (!localtime_r(&now, &tmv)) return;
  char b[16]; snprintf(b, sizeof(b), "%02d:%02d", tmv.tm_hour, tmv.tm_min);
  lv_label_set_text(lblClock, b);
  static const char* DOW[7] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
  static const char* MON[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  char d[40]; snprintf(d, sizeof(d), "%s, %d %s %d", DOW[tmv.tm_wday], tmv.tm_mday, MON[tmv.tm_mon], tmv.tm_year + 1900);
  lv_label_set_text(lblDate, d);
}
void uiUpdateWeather(const WeatherData &w) {
  if (!w.ok) { lv_label_set_text(lblTemp, "--°"); return; }
  char b[32];
  snprintf(b, sizeof(b), "%.0f°", w.temp);
  lv_label_set_text(lblTemp, b);
  snprintf(b, sizeof(b), "%s  %s", w.cond, wmoIcon(w.code));
  lv_label_set_text(lblCond, b);
  snprintf(b, sizeof(b), "Rain %.0f%%", w.precipProb);
  lv_label_set_text(lblPrecip, b);
  snprintf(b, sizeof(b), "Hum %.0f%%", w.humidity);
  lv_label_set_text(lblHum, b);
  snprintf(b, sizeof(b), "Wind %.0f km/h", w.wind);
  lv_label_set_text(lblWind, b);
  snprintf(b, sizeof(b), "Sunrise %s  Sunset %s", w.sunrise, w.sunset);
  lv_label_set_text(lblSun, b);
  // Hourly chart + hour labels
  for (int i = 0; i < 8; i++) {
    lv_chart_set_value_by_id(chartHourly, serHourly, i, (lv_coord_t)w.hourlyTemp[i]);
    snprintf(b, sizeof(b), "%02d", w.hourlyHour[i]);
    lv_label_set_text(lblHour[i], b);
  }
  lv_chart_refresh(chartHourly);
  // Daily strip: day / max-min (condition icon omitted here — the
  // current condition is shown at the top; columns are only 39 px wide)
  for (int i = 0; i < 8; i++) {
    lv_label_set_text(lblDay[i], w.dailyDay[i]);
    snprintf(b, sizeof(b), "%.0f°/%.0f°", w.dailyMax[i], w.dailyMin[i]);
    lv_label_set_text(lblDayTemp[i], b);
  }
}
void uiUpdateTimer() {
  char b[16];
  fmtMS(g_timer.cdLeftSec, b, sizeof(b));
  lv_label_set_text(lblCd, b);
  if (g_timer.cdTotalSec > 0)
    lv_arc_set_value(arcCd, (int)(100 * g_timer.cdLeftSec / g_timer.cdTotalSec));
  else lv_arc_set_value(arcCd, 0);
  long swMs = g_timer.swElapsedMs(millis());
  snprintf(b, sizeof(b), "%02ld:%02ld", (swMs / 1000) / 60, (swMs / 1000) % 60);
  lv_label_set_text(lblSw, b);
  for (int i = 0; i < 2; i++) {
    snprintf(b, sizeof(b), "A%d %02d:%02d", i + 1, g_timer.alarms[i].hour, g_timer.alarms[i].minute);
    lv_label_set_text(lblAlarm[i], b);
    if (g_timer.alarms[i].enabled) lv_obj_add_state(alarmSw[i], LV_STATE_CHECKED);
    else lv_obj_clear_state(alarmSw[i], LV_STATE_CHECKED);
  }
}
void uiUpdateLights(const BulbState &b, const SwitchState sw[2], const PlugState &plug) {
  if (b.ok) {
    lv_label_set_text(lblBulbState, b.on ? "on" : "off");
    if (b.on) lv_obj_add_state(swBulb, LV_STATE_CHECKED); else lv_obj_clear_state(swBulb, LV_STATE_CHECKED);
    lv_slider_set_value(sldBright, (int)(b.bright / 10), LV_ANIM_OFF);
    lv_slider_set_value(sldTemp, (int)(b.temp / 10), LV_ANIM_OFF);
  }
  if (sw[0].ok) { if (sw[0].on) lv_obj_add_state(swTerr, LV_STATE_CHECKED); else lv_obj_clear_state(swTerr, LV_STATE_CHECKED); }
  if (sw[1].ok) { if (sw[1].on) lv_obj_add_state(swFish, LV_STATE_CHECKED); else lv_obj_clear_state(swFish, LV_STATE_CHECKED); }
  if (plug.ok) {
    if (plug.on) lv_obj_add_state(swPlug, LV_STATE_CHECKED); else lv_obj_clear_state(swPlug, LV_STATE_CHECKED);
    char t[32]; snprintf(t, sizeof(t), "%.1f W  %.1f V", plug.watts, plug.volts);
    lv_label_set_text(lblPlugPower, t);
  }
}
void uiUpdatePrinter(const PrinterData &p, const PlugState &plug) {
  if (!p.ok) { lv_label_set_text(lblPrintState, "offline"); return; }
  lv_label_set_text(lblPrintState, p.state);
  lv_label_set_text(lblFile, p.filename[0] ? p.filename : "--");
  if (p.progress >= 0) {
    lv_bar_set_value(barProg, (int)(p.progress * 100), LV_ANIM_OFF);
    char b[16]; snprintf(b, sizeof(b), "%.0f%%", p.progress * 100);
    lv_label_set_text(lblProg, b);
  }
  char b[64];
  if (p.curLayer > 0 && p.totalLayer > 0) snprintf(b, sizeof(b), "Layer %d / %d", p.curLayer, p.totalLayer);
  else if (p.totalLayer > 0) snprintf(b, sizeof(b), "Layer -- / %d", p.totalLayer);
  else snprintf(b, sizeof(b), "Layer -- / --");
  lv_label_set_text(lblLayer, b);
  // Time: elapsed = printDuration, left = est - printTime (fallback: total - elapsed)
  long elapsed = (long)p.printDuration;
  long left = -1;
  if (p.estTime > 0 && p.printTime > 0) left = (long)(p.estTime - p.printTime);
  char e[16], l[16]; fmtHMS(elapsed, e, sizeof(e));
  if (left >= 0) fmtHMS(left, l, sizeof(l)); else snprintf(l, sizeof(l), "--");
  snprintf(b, sizeof(b), "Elapsed %s  Left %s", e, l);
  lv_label_set_text(lblPrintTime, b);
  if (p.nozzle > -900) snprintf(b, sizeof(b), "Nozzle %.0f / %.0f C", p.nozzle, p.nozzleTarget);
  else snprintf(b, sizeof(b), "Nozzle -- / -- C");
  lv_label_set_text(lblNozzle, b);
  if (p.bed > -900) snprintf(b, sizeof(b), "Bed %.0f / %.0f C", p.bed, p.bedTarget);
  else snprintf(b, sizeof(b), "Bed -- / -- C");
  lv_label_set_text(lblBed, b);
  char fz[48];
  if (p.fan >= 0) snprintf(fz, sizeof(fz), "Fan %.0f%%", p.fan * 100); else snprintf(fz, sizeof(fz), "Fan --%%");
  if (p.z >= 0) { char z[16]; snprintf(z, sizeof(z), "   Z %.1f mm", p.z); strncat(fz, z, sizeof(fz) - strlen(fz) - 1); }
  if (p.filamentUsedMm > 0) { char fl[20]; snprintf(fl, sizeof(fl), "   Fil %.1f m", p.filamentUsedMm / 1000.0f); strncat(fz, fl, sizeof(fz) - strlen(fz) - 1); }
  lv_label_set_text(lblFanZ, fz);
  if (plug.ok) { snprintf(b, sizeof(b), "Plug: %.1f W  %.2f kWh", plug.watts, plug.kwh); lv_label_set_text(lblPlugLine, b); }
  // Pause button label follows state
  auto* lab = lv_obj_get_child(btnPause, 0);
  lv_label_set_text(lab, String(p.state) == "paused" ? "Resume" : "Pause");
}
void uiSetWifi(const char* ssid, const char* ip) {
  char b[64]; snprintf(b, sizeof(b), "WiFi: %s  %s", ssid, ip);
  lv_label_set_text(lblWifi, b);
}
void uiSetStatus(const String& msg) { lv_label_set_text(lblStatus, msg.c_str()); }
