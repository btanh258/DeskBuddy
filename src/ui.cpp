// Desk Buddy — LVGL UI. 320x240 landscape, warm light theme ("warm
// weather" style, cream/beige cards, amber accent — v0.2.1 redesign).
// Home tile = clock + weather together (decor page).
#include "ui.h"
#include "config.h"
#include <esp_arduino_version.h>
#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>  // fallback only; see touchCap probe below
#include <Wire.h>
#include <SPI.h>
#include <time.h>

// Corner radius helper. v0.3.10 set every radius to 0 in the sim
// (v0.3.9 proved hiding the rounded-rect AQI card unblocks chunk 3);
// v0.3.18 restored rounded corners everywhere (sim + real board).
// The heap fix (draw buffer 320x12 + LV_MEM_SIZE 56K) leaves enough
// headroom for the corner-mask allocation that stalled v0.3.0-0.3.9
// on the 99%-full 48K heap.
#define R(x) (x)
static TFT_eSPI tft;
// Touch bus: the CYD's XPT2046 is on its own SPI bus (VSPI), the
// display on HSPI — same assignment on the real board and in the sim
// (the integrated CYD part in Wokwi hardwires the display to the
// CYD's HSPI pins 13/14/15/2, so the sim uses HSPI too).
#ifdef DESKBUDDY_WOKWI
// Sim (v0.3.17): try the touch on HSPI, shared with the display.
// The VSPI reads in v0.3.14-16 returned only garbage (floating MISO:
// all-0 one run, all-1 the next), i.e. no touch chip answers on VSPI
// in the sim — the Wokwi part may wire its touch to the display's
// HSPI bus instead. Data pins are the display's (SCK 14 / MISO 12 /
// MOSI 13), CS stays 33. Real board keeps VSPI (25/39/32/33).
static SPIClass touchSPI(HSPI);
#else
static SPIClass touchSPI(VSPI);
#endif
static XPT2046_Touchscreen ts(33, 36);  // CS 33, IRQ 36 (resistive fallback)
// JC2432W328C default: CST816/CST820 capacitive touch on I2C.
// SDA 33 / SCL 32 / RST 25, address 0x15. Probed first at boot; if no
// chip answers, the firmware falls back to the XPT2046 resistive panel.
#define CST816_ADDR 0x15
#define CST816_SDA 33
#define CST816_SCL 32
#define CST816_RST 25
static bool touchCap = false;
static lv_disp_draw_buf_t drawBuf;
static lv_color_t buf1[320 * 12];
static lv_disp_drv_t dispDrv;
static lv_indev_drv_t indevDrv;
static uint32_t flushCount = 0;
static uint32_t maxFlushY = 0;

// Touch calibration (raw XPT2046). If touch is mirrored / offset on your
// unit, adjust these four numbers — see README "Cam ung lech".
#define TOUCH_X_MIN 200
#define TOUCH_X_MAX 3900
#define TOUCH_Y_MIN 200
#define TOUCH_Y_MAX 3900

static lv_obj_t *tv;
static lv_obj_t *tileHome, *tileTimer, *tileLights, *tilePrinter, *tileSettings, *tileWork;
// Work
static lv_obj_t *lblWorkState, *lblSitTime, *btnWorkStart, *btnWorkPause;
static lv_obj_t *lblWater, *lblWaterNext, *lblMoveNext, *lblEyeNext;
static lv_obj_t *lblMedCount, *medTimeBtn[WORK_MED_MAX], *medTimeLbl[WORK_MED_MAX];
static lv_obj_t *medSw[WORK_MED_MAX], *medNumLbl[WORK_MED_MAX], *medDoneLbl[WORK_MED_MAX];
// Reminder overlay (one at a time; eye reminders are a quiet toast instead)
static lv_obj_t *remOverlay = nullptr; static int remKind = 0, remSlot = -1;
// Home — warm weather-app style (see docs/HOME_STYLE.md)
static lv_obj_t *lblWxUpdated, *lblTemp, *lblCond, *lblMeta;
static lv_obj_t *aqiCard, *lblAqi, *lblAqiText;
static lv_obj_t *hourCard, *pillTemp, *pillRain;
static lv_obj_t *barObj[8], *lblBarVal[8], *lblBarHour[8];
static int hourMode = 0;  // 0 = temperature °C, 1 = rain mm
static WeatherData lastWx;
static lv_obj_t *dayCard[7], *lblDayName[7], *lblDayIcon[7], *lblDayMax[7];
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
static unsigned long cancelArmedAt = 0;  // v0.3.21: auto-disarm timestamp
// Settings
static lv_obj_t *lblWifi, *lblVer, *lblStatus, *sldBacklight;
static lv_obj_t *toast = nullptr; static unsigned long toastUntil = 0;
void buildHome(); void buildTimer(); void buildLights(); void buildPrinter(); void buildSettings(); void buildWork();
extern PrinterData g_printerCache;

// Warm weather-app palette (docs/HOME_STYLE.md): cream background,
// beige cards, near-white pills, dark warm-brown text, amber accent
// (warm hours), green accent (cool hours / today / good air).
static uint32_t colBg = 0xF7F1E6, colCard = 0xEFE4CE, colText = 0x2E2620,
                colMuted = 0x8A7B6A, colAccent = 0xC07A1A, colGreen = 0x2E7D5B,
                colBlue = 0x3B82A0;
static uint32_t colWhite = 0xFDFAF3, colMint = 0xD9EFE2, colBorder = 0xE2D5BC;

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
  lv_obj_set_style_radius(o, R(12), 0);
  lv_obj_set_style_border_width(o, 0, 0);
  lv_obj_set_style_pad_all(o, 6, 0);
  return o;
}
static void flushCb(lv_disp_drv_t* d, const lv_area_t* a, lv_color_t* c) {
  flushCount++;
  if ((uint32_t)a->y2 > maxFlushY) maxFlushY = (uint32_t)a->y2;
#ifdef DESKBUDDY_WOKWI
  // Sim diagnostics: log every flush with its area, so the log shows
  // exactly how many chunks LVGL pushed and where (10 chunks of
  // 320x24 = full screen; 1 chunk = LVGL stopped after the first).
  Serial.print("flush #"); Serial.print(flushCount);
  Serial.print(" ("); Serial.print(a->x1); Serial.print(",");
  Serial.print(a->y1); Serial.print(")-("); Serial.print(a->x2);
  Serial.print(","); Serial.print(a->y2); Serial.println(")");
#endif
  uint32_t w = a->x2 - a->x1 + 1, h = a->y2 - a->y1 + 1;
  tft.startWrite();
  tft.setAddrWindow(a->x1, a->y1, w, h);
  tft.pushColors((uint16_t*)&c->full, w * h, true);
  tft.endWrite();
  lv_disp_flush_ready(d);
}
uint32_t uiFlushCount() { return flushCount; }
uint32_t uiFlushMaxY() { return maxFlushY; }
// Sim workaround (v0.3.1: LVGL only ever flushed the top strip — the
// initial full-screen invalidate was lost before the first refresh).
// Re-invalidating the screen forces a fresh full-screen render.
void uiForceRedraw() { lv_obj_invalidate(lv_scr_act()); }
void uiTouchDebugLog() {
#ifdef DESKBUDDY_WOKWI
  // Sim diagnostics (v0.3.15): read the raw XPT2046 values even when
  // touched() is false, and report touched() too — so we can tell
  // "SPI returns no data" (z=4095, x=y=0, touched=1 = MISO stuck low,
  // chip not answering) from "LVGL never polls touchCb" (touched=1
  // here but no touchCb log lines). z=4095 + x=y=0 is the no-chip
  // signature: with MISO reading 0, z = z1+4095-z2 = 0+4095-0.
  TS_Point p = ts.getPoint();
  bool t = ts.touched();
  Serial.print("touch raw x="); Serial.print(p.x);
  Serial.print(" y="); Serial.print(p.y);
  Serial.print(" z="); Serial.print(p.z);
  Serial.print(" touched="); Serial.println(t ? 1 : 0);
#endif
}
#ifdef DESKBUDDY_WOKWI
// Sim diagnostics (v0.3.3): LVGL calls wait_cb while spinning in the
// "wait until the draw buffer is free" loop at the start of each
// refresh chunk. If this prints, the refresh is stuck waiting for a
// flush that never signalled ready — i.e. the hang is in the flush
// handshake, not in rendering. (Without a wait_cb the loop spins
// with no yield at all.)
static void waitCb(lv_disp_drv_t* d) {
  (void)d;
  static uint32_t n = 0;
  n++;
  if (n % 1000 == 1) { Serial.print("wait_cb spinning, n="); Serial.println(n); }
  delay(1);
}
#endif
static bool cst816Probe();
static bool cst816Read(int &sx, int &sy);
static void touchCb(lv_indev_drv_t* d, lv_indev_data_t* data) {
  if (touchCap) {
    int sx, sy;
    if (cst816Read(sx, sy)) {
      data->point.x = sx; data->point.y = sy;
      data->state = LV_INDEV_STATE_PR;
    } else data->state = LV_INDEV_STATE_REL;
    return;
  }
  if (ts.touched()) {
    TS_Point p = ts.getPoint();
    // Portrait raw -> landscape screen: swap axes, invert Y.
    int sx = map(p.y, TOUCH_Y_MIN, TOUCH_Y_MAX, 0, 319);
    int sy = map(p.x, TOUCH_X_MIN, TOUCH_X_MAX, 239, 0);
    data->point.x = constrain(sx, 0, 319);
    data->point.y = constrain(sy, 0, 239);
    data->state = LV_INDEV_STATE_PR;
#ifdef DESKBUDDY_WOKWI
    // Sim diagnostics (v0.3.13): log each touch so Bạch can verify
    // taps register and where they land (throttled to 1 line / 500 ms).
    static unsigned long lastTouchLog = 0;
    if (millis() - lastTouchLog > 500) {
      lastTouchLog = millis();
      Serial.print("touch raw x="); Serial.print(p.x);
      Serial.print(" y="); Serial.print(p.y);
      Serial.print(" -> screen x="); Serial.print(data->point.x);
      Serial.print(" y="); Serial.println(data->point.y);
    }
#endif
  } else data->state = LV_INDEV_STATE_REL;
}
// ---- CST816/CST820 capacitive touch (I2C, polled, no IRQ) ----
static bool cst816WriteReg(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(CST816_ADDR);
  Wire.write(reg); Wire.write(val);
  return Wire.endTransmission() == 0;
}
static bool cst816Probe() {
  pinMode(CST816_RST, OUTPUT);
  digitalWrite(CST816_RST, LOW); delay(10);   // reset pulse
  digitalWrite(CST816_RST, HIGH); delay(100);
  Wire.begin(CST816_SDA, CST816_SCL, 400000);
  Wire.beginTransmission(CST816_ADDR);
  if (Wire.endTransmission() != 0) return false;  // nobody on 0x15
  // Keep the chip awake and responsive (CST816 family registers).
  cst816WriteReg(0xFE, 0x01);  // DisAutoSleep
  cst816WriteReg(0xEC, 0x01);  // MotionMask
  cst816WriteReg(0xFA, 0x70);  // IrqCtl: all IRQ sources
  return true;
}
static bool cst816Read(int &sx, int &sy) {
  Wire.beginTransmission(CST816_ADDR);
  Wire.write(0x00);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(CST816_ADDR, (uint8_t)7) < 7) return false;
  uint8_t b[7];
  for (int i = 0; i < 7; i++) b[i] = Wire.read();
  if (b[1] == 0) return false;             // no finger
  if ((b[2] >> 6) == 1) return false;      // event 01 = lift
  int x = ((b[2] & 0x0F) << 8) | b[3];     // 0..239, panel portrait
  int y = ((b[4] & 0x0F) << 8) | b[5];     // 0..319
  // Rotation 1 (landscape 320x240): swap axes, mirror X-after-swap.
  // Same transform as the resistive path above.
  sx = constrain(y, 0, 319);
  sy = constrain(239 - x, 0, 239);
  return true;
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
  if (strcmp(g_printerCache.state, "paused") == 0) printerPost("/printer/print/resume");
  else printerPost("/printer/print/pause");
}
static void evCancel(lv_event_t* e) {
  if (!cancelArmed) { cancelArmed = true; cancelArmedAt = millis(); lv_label_set_text(lv_obj_get_child((lv_obj_t*)lv_event_get_target(e), 0), "Sure?"); return; }
  cancelArmed = false; cancelArmedAt = 0;
  printerPost("/printer/print/cancel");
  lv_label_set_text(lv_obj_get_child((lv_obj_t*)lv_event_get_target(e), 0), "Cancel");
}
static void evBacklight(lv_event_t* e) {
  uiBacklight(lv_slider_get_value((lv_obj_t*)lv_event_get_target(e)));
}
static void evBeep(lv_event_t* e) { beepAlarm(); }
static void evOta(lv_event_t* e);
static void evReboot(lv_event_t* e) { ESP.restart(); }
static void evWorkStart(lv_event_t* e) {
  beepTouch();
  if (g_work.running) workStop(); else workStart();
}
static void evWorkPause(lv_event_t* e) { beepTouch(); workPauseToggle(); }
static void evWaterPlus(lv_event_t* e) { beepTouch(); workAddGlass(); }
static void evMedCount(lv_event_t* e) {
  beepTouch();
  workSetMedCount(g_work.medCount + (int)(intptr_t)lv_event_get_user_data(e));
}
static void evMedTime(lv_event_t* e) {
  beepTouch();
  workBumpMedTime((int)(intptr_t)lv_event_get_user_data(e));
}
static void evMedToggle(lv_event_t* e) {
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  g_work.meds[i].enabled = lv_obj_has_state((lv_obj_t*)lv_event_get_target(e), LV_STATE_CHECKED);
}
static void remHide() {
  if (remOverlay) { lv_obj_del(remOverlay); remOverlay = nullptr; remKind = 0; remSlot = -1; }
}
static void evRemPrimary(lv_event_t* e) {
  beepTouch();
  if (remKind == 1) workAddGlass();          // water: "Drank it" logs a glass
  else if (remKind == 4) workMedTaken(remSlot);
  remHide();
}
static void evRemSnooze(lv_event_t* e) {
  beepTouch();
  if (remKind == 1) workSnoozeWater();
  else if (remKind == 2) workSnoozeMove();
  else if (remKind == 4) workMedSnooze(remSlot);
  remHide();
}

static lv_obj_t* btn(lv_obj_t* p, const char* t, int x, int y, int w, int h, lv_event_cb_t cb, void* ud = nullptr) {
  auto* b = lv_btn_create(p);
  lv_obj_set_pos(b, x, y); lv_obj_set_size(b, w, h);
  lv_obj_set_style_bg_color(b, lv_color_hex(colWhite), 0);
  lv_obj_set_style_border_color(b, lv_color_hex(colBorder), 0);
  lv_obj_set_style_border_width(b, 1, 0);
  lv_obj_set_style_radius(b, R(8), 0);
  auto* l = lv_label_create(b); lv_label_set_text(l, t);
  lv_obj_set_style_text_color(l, lv_color_hex(colText), 0);
  lv_obj_center(l);
  if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, ud);
  return b;
}

void uiBegin() {
  // BambuHelper does a 500 ms pre-init delay on every board: the panel
  // needs time to power up before it accepts init commands.
  delay(500);
  tft.init();
  // Clear the whole GRAM at rotation 0 first, then switch to landscape
  // (BambuHelper: rotations 1/3 otherwise leave 80 px of uninitialized
  // VRAM visible as noise on the extra screen edge).
  tft.setRotation(0);
  tft.fillScreen(TFT_BLACK);
  tft.setRotation(1);
  pinMode(PIN_BACKLIGHT, OUTPUT);
#ifdef DESKBUDDY_WOKWI
  // Simulator only: drive the backlight with a steady HIGH. Wokwi's
  // LEDC simulation does not reliably light the display part's LED pin,
  // and a steady HIGH removes that variable from the display path.
  // (The real board keeps the LEDC brightness path below.)
  // The integrated CYD part in the sim is the resistive 2432S028R,
  // whose backlight is GPIO 21 (not 27 as on the capacitive C board),
  // so drive 21 as well — harmless if the part ignores it.
  digitalWrite(PIN_BACKLIGHT, HIGH);
  pinMode(21, OUTPUT); digitalWrite(21, HIGH);
#else
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(PIN_BACKLIGHT, 5000, 8);
#else
  ledcSetup(1, 5000, 8); ledcAttachPin(PIN_BACKLIGHT, 1);
#endif
  uiBacklight(90);
#endif
  // Capacitive (CST816) first; resistive (XPT2046) only if nothing
  // answers on I2C 0x15 — so one firmware serves both board variants.
#ifdef DESKBUDDY_WOKWI
  // Sim (v0.3.13): the integrated CYD part is the resistive XPT2046
  // variant, so skip the CST816 I2C probe. Probing I2C on pins 33/32
  // (the XPT2046 SPI lines) can answer spuriously, leaving the
  // firmware on the dead I2C path — which is why touch did not work.
  touchCap = false;
  Serial.println("Touch: XPT2046 (sim, CST816 probe skipped)");
#else
  touchCap = cst816Probe();
#endif
  if (!touchCap) {
#ifdef DESKBUDDY_WOKWI
    touchSPI.begin(14, 12, 13, 33);  // HSPI data pins (shared with display), CS 33
#else
    // Gemini review §5.3.1: the CST816 probe began I2C (Wire) on pins
    // 33/32, which the XPT2046 SPI bus also uses. Release the pins from
    // I2C before reconfiguring them for SPI, or the fallback bus can
    // misbehave.
    Wire.end();
    touchSPI.begin(25, 39, 32, 33);
#endif
    ts.begin(touchSPI); ts.setRotation(1);
  }

  lv_init();
  lv_disp_draw_buf_init(&drawBuf, buf1, nullptr, 320 * 12);
  lv_disp_drv_init(&dispDrv);
  dispDrv.hor_res = 320; dispDrv.ver_res = 240;
  dispDrv.flush_cb = flushCb; dispDrv.draw_buf = &drawBuf;
#ifdef DESKBUDDY_WOKWI
  dispDrv.wait_cb = waitCb;
#endif
  lv_disp_t* disp = lv_disp_drv_register(&dispDrv);
  // Warm light theme: amber primary (buttons/sliders/arcs/bars),
  // green secondary (switches) — matches the weather-app palette.
  lv_theme_t* th = lv_theme_default_init(disp, lv_color_hex(colAccent),
                                         lv_color_hex(colGreen), false,
                                         &lv_font_montserrat_14);
  lv_disp_set_theme(disp, th);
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
  tileSettings = lv_tileview_add_tile(tv, 4, 0, LV_DIR_LEFT | LV_DIR_RIGHT);
  tileWork = lv_tileview_add_tile(tv, 5, 0, LV_DIR_LEFT);
  for (auto* t : {tileHome, tileTimer, tileLights, tilePrinter, tileSettings, tileWork})
    lv_obj_set_style_bg_color(t, lv_color_hex(colBg), 0);

  buildHome(); buildTimer(); buildLights(); buildPrinter(); buildSettings(); buildWork();
#ifdef DESKBUDDY_WOKWI
  // Heap check (v0.3.18, Gemini review §5.1): LVGL heap + system DRAM
  // after building all 6 pages. Rounded corners need a mask allocation
  // bigger than the biggest free LVGL block; this line proves the 56K
  // heap leaves enough headroom (v0.3.11 on the 48K heap: free ~768,
  // biggest ~740, used 99%).
  { lv_mem_monitor_t mon; lv_mem_monitor(&mon);
    Serial.print("mem after UI build LVGL free="); Serial.print(mon.free_size);
    Serial.print(" biggest="); Serial.print(mon.free_biggest_size);
    Serial.print(" used="); Serial.print(mon.used_pct);
    Serial.print("% frag="); Serial.print(mon.frag_pct);
    Serial.print("% | sys free="); Serial.print(ESP.getFreeHeap());
    Serial.print(" maxBlock="); Serial.println(ESP.getMaxAllocHeap()); }
#endif
  // LVGL 8.3 tileview has no set_tile API; the first added tile (0,0)
  // is active by default, so nothing to do here.
#ifdef DESKBUDDY_WOKWI
  // Display self-test, simulator only: paint the whole screen red
  // straight through TFT_eSPI (bypassing LVGL) for 2 s. It runs at
  // rotation 0 (portrait) so the address window is in range no matter
  // how the part handles MADCTL. If the sim screen turns red, SPI +
  // the part all work and any remaining black screen is LVGL-side;
  // if it stays black, the display path itself is the problem.
  // The ID readback proves the SPI bus: a value containing 0x9341 =
  // the part answers, 0x00000000/0xFFFFFFFF = no SPI traffic reaches it.
  uint32_t dispId = tft.readcommand32(0xD3, 0);
  Serial.print("WOKWI display ID: 0x");
  Serial.println(dispId, HEX);
  tft.setRotation(0);
  tft.fillScreen(TFT_RED);
  Serial.println("WOKWI display test: red screen (2s)");
  delay(2000);
  // Rotation-1 write test (same path LVGL's flush uses): a green
  // rectangle in the top-left quarter, drawn straight through TFT_eSPI
  // at rotation 1. If it appears, rotation-1 writes work and any
  // remaining red screen is LVGL-side; if it does not, the part drops
  // rotation-1 address windows (it only accepts portrait windows).
  tft.setRotation(1);
  tft.fillRect(0, 0, 160, 120, TFT_GREEN);
  Serial.println("WOKWI rotation-1 test: green rect (2s)");
  delay(2000);
  // Rapid-write test: 10 small blue squares in a row, same rotation-1
  // path, back to back. If all 10 appear, rapid successive writes work
  // and any missing LVGL strip is LVGL-side; if only the first few
  // appear, the part drops rapid successive writes.
  for (int i = 0; i < 10; i++) tft.fillRect(i * 24, 130, 24, 24, TFT_BLUE);
  Serial.println("WOKWI rapid-write test: 10 blue squares (2s)");
  delay(2000);
  lv_obj_invalidate(lv_scr_act());  // force LVGL to repaint everything
#endif
}
void uiTick() {
  // LVGL needs a tick source: with LV_TICK_CUSTOM 0 the tick only
  // advances when the app calls lv_tick_inc(). Without it the display
  // refresh timer never fires and the screen stays black after the
  // initial fillScreen (found via the Wokwi simulator, 2026-11-27 —
  // this bug was latent since v0.1.0, never run on hardware before).
  static unsigned long last = 0;
  unsigned long now = millis();
  if (last == 0) last = now;
  lv_tick_inc(now - last);
  last = now;
  lv_timer_handler();
  // v0.3.21: Printer Cancel "Sure?" auto-disarms after 5 s. Without
  // this, a tap minutes later would cancel a print the user no longer
  // meant to cancel. Any future destructive confirm button should
  // use the same pattern.
  if (cancelArmed && btnCancel && millis() - cancelArmedAt >= 5000) {
    cancelArmed = false; cancelArmedAt = 0;
    lv_label_set_text(lv_obj_get_child(btnCancel, 0), "Cancel");
  }
  if (toast && millis() > toastUntil) { lv_obj_del(toast); toast = nullptr; }
  delay(5);
}
void uiBacklight(int pct) {
#ifdef DESKBUDDY_WOKWI
  // Simulator: no LEDC, backlight is a plain on/off. Drive GPIO 21
  // too — the sim's integrated CYD part is the resistive variant,
  // whose backlight is on 21, not on PIN_BACKLIGHT (27).
  digitalWrite(PIN_BACKLIGHT, pct >= 50 ? HIGH : LOW);
  digitalWrite(21, pct >= 50 ? HIGH : LOW);
#elif ESP_ARDUINO_VERSION_MAJOR >= 3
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
// Warm weather-app style (docs/HOME_STYLE.md): cream bg, beige 24h card
// with amber/green hour bars + °C/mm toggle, mint AQI card, 7-day strip.
// Layout (320x240): header 4..22, temp 26..80, meta 96, 24h card
// 112..176, day strip 180..222, footer note 226.
static const char* dayIconWord(int c) {
  if (c <= 2) return "Sunny";
  if (c == 3) return "Cloudy";
  if (c == 45 || c == 48) return "Fog";
  if (c >= 51 && c <= 67) return "Rain";
  if (c >= 71 && c <= 77) return "Snow";
  if (c >= 80 && c <= 82) return "Rain";
  if (c >= 85 && c <= 86) return "Snow";
  if (c >= 95) return "Storm";
  return "--";
}
static void refreshHourBars() {
  // Pill states: selected = near-white, other = beige (blends into card)
  lv_obj_set_style_bg_color(pillTemp, lv_color_hex(hourMode == 0 ? colWhite : colCard), 0);
  lv_obj_set_style_bg_color(pillRain, lv_color_hex(hourMode == 1 ? colWhite : colCard), 0);
  float mn = 99, mx = -99, mxMm = 0;
  for (int i = 0; i < 8; i++) {
    if (lastWx.hourlyTemp[i] < mn) mn = lastWx.hourlyTemp[i];
    if (lastWx.hourlyTemp[i] > mx) mx = lastWx.hourlyTemp[i];
    if (lastWx.hourlyPrecipMm[i] > mxMm) mxMm = lastWx.hourlyPrecipMm[i];
  }
  if (mx - mn < 1) mx = mn + 1;
  char b[16];
  // v0.3.21: bars were 6..28 tall on a 46 baseline, so the value label
  // of the hottest hour sat at y=5 — on top of the "24H FORECAST"
  // title and the Temp/Rain pills. Bars are now 6..14 on a 48 baseline,
  // so the tallest value label starts at y=22, exactly where the pill
  // row (y 4..22) ends. Hour labels stay at y=48, bar bottom at 48.
  for (int i = 0; i < 8; i++) {
    int h; uint32_t c;
    if (hourMode == 0) {
      h = 6 + (int)((lastWx.hourlyTemp[i] - mn) / (mx - mn) * 14);
      c = lastWx.hourlyTemp[i] >= 27 ? colAccent : colGreen;  // warm = amber, cool = green
      snprintf(b, sizeof(b), "%.0f°", lastWx.hourlyTemp[i]);
    } else {
      h = mxMm < 0.05f ? 6 : 6 + (int)(lastWx.hourlyPrecipMm[i] / mxMm * 14);
      c = colBlue;
      if (lastWx.hourlyPrecipMm[i] < 0.05f) snprintf(b, sizeof(b), "0");
      else snprintf(b, sizeof(b), "%.1f", lastWx.hourlyPrecipMm[i]);
    }
    lv_obj_set_size(barObj[i], 18, h);
    lv_obj_set_pos(barObj[i], 17 + i * 36, 48 - h);
    lv_obj_set_style_bg_color(barObj[i], lv_color_hex(c), 0);
    lv_label_set_text(lblBarVal[i], b);
    lv_obj_set_pos(lblBarVal[i], 8 + i * 36, 48 - h - 12);
  }
}
static void evHourTemp(lv_event_t* e) { (void)e; hourMode = 0; refreshHourBars(); }
static void evHourRain(lv_event_t* e) { (void)e; hourMode = 1; refreshHourBars(); }
void buildHome() {
  // Header: green dot + title (left), location+time pill (right)
  auto* dot = lv_obj_create(tileHome);
  lv_obj_set_pos(dot, 8, 10); lv_obj_set_size(dot, 8, 8);
  lv_obj_set_style_bg_color(dot, lv_color_hex(colGreen), 0);
  lv_obj_set_style_radius(dot, R(4), 0);
  lv_obj_set_style_border_width(dot, 0, 0);
  label(tileHome, "WEATHER & CLIMATE", &lv_font_montserrat_12, colText, 20, 6);
  auto* pill = lv_obj_create(tileHome);
  lv_obj_set_pos(pill, 206, 4); lv_obj_set_size(pill, 106, 18);
  lv_obj_set_style_bg_color(pill, lv_color_hex(colWhite), 0);
  lv_obj_set_style_radius(pill, R(9), 0);
  lv_obj_set_style_border_width(pill, 0, 0);
  lblWxUpdated = label(tileHome, "Tan Phu - --:--", &lv_font_montserrat_12, colMuted, 211, 7);
  lv_label_set_long_mode(lblWxUpdated, LV_LABEL_LONG_DOT); lv_obj_set_width(lblWxUpdated, 96);
  // Big temperature (left) + AQI card (right)
#ifdef DESKBUDDY_WOKWI
  // Sim (v0.3.12): show the big temperature label again. It was hidden
  // since v0.3.4 because it blocked chunk 2, but v0.3.10 proved the
  // real blocker was the ROUNDED CORNERS (radius 0 fixed the refresh),
  // so the label may render fine now. Font 28 in the sim (board keeps
  // font 48). If chunk 2 stalls again, the label has its own separate
  // issue and stays hidden in the sim.
  lblTemp = label(tileHome, "--", &lv_font_montserrat_28, colText, 8, 26);
#else
  lblTemp = label(tileHome, "--°", &lv_font_montserrat_48, colText, 8, 26);
#endif
  aqiCard = lv_obj_create(tileHome);
  lv_obj_set_pos(aqiCard, 212, 26); lv_obj_set_size(aqiCard, 100, 54);
  lv_obj_set_style_bg_color(aqiCard, lv_color_hex(colMint), 0);
  lv_obj_set_style_radius(aqiCard, R(12), 0);
  lv_obj_set_style_border_width(aqiCard, 0, 0);
  // Sim (v0.3.10): AQI card is visible again (it was hidden in v0.3.9);
  // its radius is 0 in the sim via R() above, so it draws as a square
  // card. If it renders, rounded corners were the chunk-3 blocker.
  lblAqi = label(aqiCard, "-- AQI", &lv_font_montserrat_16, colText, 8, 6);
  lblAqiText = label(aqiCard, "No data", &lv_font_montserrat_12, colText, 8, 30);
  // v0.3.21: AQI text is capped to the card's inner width (84 px) —
  // "Poor (sensitive)" used to run past the card edge; data.cpp now
  // shortens it to "Sensitive" and DOT is the safety net.
  lv_label_set_long_mode(lblAqiText, LV_LABEL_LONG_DOT); lv_obj_set_width(lblAqiText, 84);
  // Sim (v0.3.12): AQI text is visible again too — v0.3.9 proved the
  // chunk-3 blocker was the card's rounded corners, not this text.
  // Condition + one-line meta (feels / rain / humidity / wind)
  lblCond = label(tileHome, "--", &lv_font_montserrat_14, colText, 8, 78);
  lv_label_set_long_mode(lblCond, LV_LABEL_LONG_DOT); lv_obj_set_width(lblCond, 196);
  lblMeta = label(tileHome, "", &lv_font_montserrat_12, colMuted, 8, 96);
  lv_label_set_long_mode(lblMeta, LV_LABEL_LONG_DOT); lv_obj_set_width(lblMeta, 304);
  // 24h card: title + °C/mm toggle + hour bars
  hourCard = card(tileHome, 8, 112, 304, 64);
  label(hourCard, "24H FORECAST", &lv_font_montserrat_12, colMuted, 8, 5);
  pillTemp = btn(hourCard, "Temp °C", 148, 4, 80, 18, evHourTemp);
  pillRain = btn(hourCard, "Rain mm", 232, 4, 64, 18, evHourRain);
  lv_obj_set_style_text_font(lv_obj_get_child(pillTemp, 0), &lv_font_montserrat_12, 0);
  lv_obj_set_style_text_font(lv_obj_get_child(pillRain, 0), &lv_font_montserrat_12, 0);
  for (int i = 0; i < 8; i++) {
    barObj[i] = lv_obj_create(hourCard);
    lv_obj_set_size(barObj[i], 18, 6);
    lv_obj_set_pos(barObj[i], 17 + i * 36, 40);
    lv_obj_set_style_bg_color(barObj[i], lv_color_hex(colAccent), 0);
    lv_obj_set_style_radius(barObj[i], R(4), 0);
    lv_obj_set_style_border_width(barObj[i], 0, 0);
    lblBarVal[i] = label(hourCard, "--", &lv_font_montserrat_12, colText, 8 + i * 36, 27);
    lv_obj_set_width(lblBarVal[i], 36);
    lv_obj_set_style_text_align(lblBarVal[i], LV_TEXT_ALIGN_CENTER, 0);
    lblBarHour[i] = label(hourCard, "--", &lv_font_montserrat_12, colMuted, 8 + i * 36, 48);
    lv_obj_set_width(lblBarHour[i], 36);
    lv_obj_set_style_text_align(lblBarHour[i], LV_TEXT_ALIGN_CENTER, 0);
  }
  // 7-day strip: today has a green border
  for (int i = 0; i < 7; i++) {
    auto* dc = lv_obj_create(tileHome);
    lv_obj_set_pos(dc, 8 + i * 44, 180); lv_obj_set_size(dc, 40, 42);
    lv_obj_set_style_bg_color(dc, lv_color_hex(colWhite), 0);
    lv_obj_set_style_radius(dc, R(10), 0);
    lv_obj_set_style_border_color(dc, lv_color_hex(i == 0 ? colGreen : colBorder), 0);
    lv_obj_set_style_border_width(dc, i == 0 ? 2 : 1, 0);
    dayCard[i] = dc;
    lblDayName[i] = label(dc, "--", &lv_font_montserrat_12, colMuted, 0, 2);
    lblDayIcon[i] = label(dc, "--", &lv_font_montserrat_12, colText, 0, 15);
    lblDayMax[i] = label(dc, "--", &lv_font_montserrat_12, colText, 0, 28);
    for (int k = 0; k < 3; k++) {
      auto* l = k == 0 ? lblDayName[i] : k == 1 ? lblDayIcon[i] : lblDayMax[i];
      lv_obj_set_width(l, 40);
      lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    }
  }
  label(tileHome, "24h & 7-day forecast - Swipe to change page", &lv_font_montserrat_12, colMuted, 8, 226);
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
  label(tileLights, "Lights - Tuya LAN", &lv_font_montserrat_16, colText, 8, 4);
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
  lv_label_set_long_mode(lblPrintTime, LV_LABEL_LONG_DOT); lv_obj_set_width(lblPrintTime, 162);
  lblNozzle = label(tilePrinter, "Nozzle -- / -- C", &lv_font_montserrat_14, colText, 8, 96);
  lblBed = label(tilePrinter, "Bed -- / -- C", &lv_font_montserrat_14, colText, 170, 96);
  lblFanZ = label(tilePrinter, "Fan --%   Z -- mm", &lv_font_montserrat_12, colMuted, 8, 120);
  lblPlugLine = label(tilePrinter, "Plug: -- W", &lv_font_montserrat_12, colMuted, 8, 138);
  btnPause = btn(tilePrinter, "Pause", 8, 168, 140, 40, evPause);
  btnCancel = btn(tilePrinter, "Cancel", 164, 168, 140, 40, evCancel);
  auto* lblHint = label(tilePrinter, "Swipe: Home | Timer | Lights | Printer | Settings | Work", &lv_font_montserrat_12, colMuted, 8, 218);
  lv_label_set_long_mode(lblHint, LV_LABEL_LONG_SCROLL_CIRCULAR);
  lv_obj_set_width(lblHint, 304);
}
// ---------------- Settings tile ----------------
void buildSettings() {
  label(tileSettings, "Settings", &lv_font_montserrat_20, colText, 8, 6);
  lblWifi = label(tileSettings, "WiFi: --", &lv_font_montserrat_14, colText, 8, 36);
  lv_label_set_long_mode(lblWifi, LV_LABEL_LONG_DOT); lv_obj_set_width(lblWifi, 304);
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
// ---------------- Work tile ----------------
// Session (manual Start/Stop) + water / move / eye countdowns + medicine menu.
// Intervals are research-based — see docs/WORK.md.
void buildWork() {
  label(tileWork, "Work", &lv_font_montserrat_20, colText, 8, 6);
  lblWorkState = label(tileWork, "Off", &lv_font_montserrat_12, colMuted, 250, 10);
  lblSitTime = label(tileWork, "00:00:00", &lv_font_montserrat_28, colText, 8, 30);
  btnWorkStart = btn(tileWork, "Start", 148, 28, 80, 36, evWorkStart);
  btnWorkPause = btn(tileWork, "Pause", 234, 28, 78, 36, evWorkPause);
  // Water: 1 glass (250 ml) per hour of sitting, goal 8/day
  lblWater = label(tileWork, "Water 0/8", &lv_font_montserrat_14, colText, 8, 74);
  btn(tileWork, "+1 glass", 104, 70, 84, 28, evWaterPlus);
  lblWaterNext = label(tileWork, "next --", &lv_font_montserrat_12, colMuted, 196, 76);
  // Move: 5-min walk every 30 min sitting; Eye: 20-20-20 every 20 min
  lblMoveNext = label(tileWork, "Move in --", &lv_font_montserrat_12, colMuted, 8, 104);
  lblEyeNext = label(tileWork, "Eye in --", &lv_font_montserrat_12, colMuted, 168, 104);
  // Medicine menu: pick doses per day (1-4) + time per dose
  label(tileWork, "Medicine", &lv_font_montserrat_16, colText, 8, 126);
  lblMedCount = label(tileWork, "2x/day", &lv_font_montserrat_12, colMuted, 110, 130);
  btn(tileWork, "-", 160, 126, 34, 24, evMedCount, (void*)(intptr_t)-1);
  btn(tileWork, "+", 200, 126, 34, 24, evMedCount, (void*)(intptr_t)1);
  label(tileWork, "tap time +10m", &lv_font_montserrat_12, colMuted, 240, 130);
  for (int i = 0; i < WORK_MED_MAX; i++) {
    int y = 152 + i * 20;
    char n[4]; snprintf(n, sizeof(n), "%d.", i + 1);
    medNumLbl[i] = label(tileWork, n, &lv_font_montserrat_12, colMuted, 8, y);
    medTimeBtn[i] = btn(tileWork, "--:--", 26, y, 64, 20, evMedTime, (void*)(intptr_t)i);
    medTimeLbl[i] = lv_obj_get_child(medTimeBtn[i], 0);
    medSw[i] = lv_switch_create(tileWork);
    lv_obj_set_pos(medSw[i], 100, y); lv_obj_set_size(medSw[i], 36, 20);
    lv_obj_add_event_cb(medSw[i], evMedToggle, LV_EVENT_VALUE_CHANGED, (void*)(intptr_t)i);
    medDoneLbl[i] = label(tileWork, "done", &lv_font_montserrat_12, colGreen, 146, y);
    lv_obj_add_flag(medDoneLbl[i], LV_OBJ_FLAG_HIDDEN);
  }
}
// ---------------- Reminder overlay ----------------
bool uiReminderShowing() { return remOverlay != nullptr; }
void uiShowReminder(int kind, int slot, const char* title, const char* msg) {
  if (remOverlay) return;  // one at a time; the next fires after dismiss
  remKind = kind; remSlot = slot;
  remOverlay = lv_obj_create(lv_scr_act());
  lv_obj_set_size(remOverlay, 320, 240);
  lv_obj_set_style_bg_color(remOverlay, lv_color_hex(colBg), 0);
  lv_obj_set_style_bg_opa(remOverlay, LV_OPA_90, 0);
  lv_obj_set_style_border_width(remOverlay, 0, 0);
  lv_obj_set_style_pad_all(remOverlay, 0, 0);
  auto* c = card(remOverlay, 20, 45, 280, 150);
  label(c, title, &lv_font_montserrat_20, colAccent, 16, 10);
  auto* m = label(c, msg, &lv_font_montserrat_14, colText, 16, 44);
  lv_label_set_long_mode(m, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(m, 248);
  const char* primary = kind == 1 ? "Drank it" : kind == 4 ? "Took it" : "Done";
  btn(c, primary, 16, 104, 120, 32, evRemPrimary);
  btn(c, "Snooze 10m", 148, 104, 116, 32, evRemSnooze);
}
static void fmtHMS(long sec, char* out, size_t n);
void uiUpdateWork() {
  char b[24];
  fmtHMS(g_work.sitSec, b, sizeof(b));
  lv_label_set_text(lblSitTime, b);
  lv_label_set_text(lblWorkState, !g_work.running ? "Off" : g_work.paused ? "Paused" : "Working");
  lv_label_set_text(lv_obj_get_child(btnWorkStart, 0), g_work.running ? "Stop" : "Start");
  lv_label_set_text(lv_obj_get_child(btnWorkPause, 0), g_work.paused ? "Resume" : "Pause");
  snprintf(b, sizeof(b), "Water %d/%d", g_work.waterGlasses, WORK_WATER_GOAL);
  lv_label_set_text(lblWater, b);
  auto fmtNext = [&](long since, long every, char* out, size_t n) {
    if (!g_work.running || g_work.paused) { snprintf(out, n, "--"); return; }
    long left = every - since; if (left < 0) left = 0;
    snprintf(out, n, "%02ld:%02ld", left / 60, left % 60);
  };
  char t[16];
  fmtNext(g_work.sinceWater, WORK_WATER_EVERY_SEC, t, sizeof(t));
  snprintf(b, sizeof(b), "next %s", t); lv_label_set_text(lblWaterNext, b);
  fmtNext(g_work.sinceMove, WORK_MOVE_EVERY_SEC, t, sizeof(t));
  snprintf(b, sizeof(b), "Move in %s", t); lv_label_set_text(lblMoveNext, b);
  fmtNext(g_work.sinceEye, WORK_EYE_EVERY_SEC, t, sizeof(t));
  snprintf(b, sizeof(b), "Eye in %s", t); lv_label_set_text(lblEyeNext, b);
  snprintf(b, sizeof(b), "%dx/day", g_work.medCount);
  lv_label_set_text(lblMedCount, b);
  for (int i = 0; i < WORK_MED_MAX; i++) {
    bool vis = i < g_work.medCount;
    for (auto* o : {medNumLbl[i], medTimeBtn[i], medSw[i], medDoneLbl[i]}) {
      if (vis) lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
      else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    }
    if (!vis) continue;
    snprintf(b, sizeof(b), "%02d:%02d", g_work.meds[i].hour, g_work.meds[i].minute);
    lv_label_set_text(medTimeLbl[i], b);
    if (g_work.meds[i].enabled) lv_obj_add_state(medSw[i], LV_STATE_CHECKED);
    else lv_obj_clear_state(medSw[i], LV_STATE_CHECKED);
    if (g_work.meds[i].taken) lv_obj_clear_flag(medDoneLbl[i], LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(medDoneLbl[i], LV_OBJ_FLAG_HIDDEN);
  }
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
  char b[32];
  snprintf(b, sizeof(b), "Tan Phu - %02d:%02d", tmv.tm_hour, tmv.tm_min);
  lv_label_set_text(lblWxUpdated, b);
}
void uiUpdateWeather(const WeatherData &w) {
#ifdef DESKBUDDY_WOKWI
  // Sim diagnostics (v0.3.7): also drop '°' here — if '°' is what stalls
  // the refresh, the weather update would re-introduce it and hang the
  // next refresh. Real board keeps '°'.
  if (!w.ok) { lv_label_set_text(lblTemp, "--"); return; }
  lastWx = w;
  char b[64];
  snprintf(b, sizeof(b), "%.0f", w.temp);
  lv_label_set_text(lblTemp, b);
  lv_label_set_text(lblCond, w.cond);
  snprintf(b, sizeof(b), "Feels %.0f - Rain %.0f%% - Hum %.0f%% - Wind %.0f km/h",
           w.feels, w.precipProb, w.humidity, w.wind);
#else
  if (!w.ok) { lv_label_set_text(lblTemp, "--°"); return; }
  lastWx = w;
  char b[64];
  snprintf(b, sizeof(b), "%.0f°", w.temp);
  lv_label_set_text(lblTemp, b);
  lv_label_set_text(lblCond, w.cond);
  snprintf(b, sizeof(b), "Feels %.0f° - Rain %.0f%% - Hum %.0f%% - Wind %.0f km/h",
           w.feels, w.precipProb, w.humidity, w.wind);
#endif
  lv_label_set_text(lblMeta, b);
  // AQI card (mint when good, amber when moderate, pink when bad)
  if (w.aqi >= 0) {
    snprintf(b, sizeof(b), "%d AQI", w.aqi);
    lv_label_set_text(lblAqi, b);
    lv_label_set_text(lblAqiText, w.aqiText);
    lv_obj_set_style_bg_color(aqiCard, lv_color_hex(
      w.aqi <= 50 ? colMint : w.aqi <= 100 ? 0xFDEBC8 : 0xFADBD8), 0);
  } else {
    lv_label_set_text(lblAqi, "-- AQI");
    lv_label_set_text(lblAqiText, "No data");
    lv_obj_set_style_bg_color(aqiCard, lv_color_hex(colMint), 0);
  }
  // Hourly bars + hour labels
  for (int i = 0; i < 8; i++) {
    snprintf(b, sizeof(b), "%02dh", w.hourlyHour[i]);
    lv_label_set_text(lblBarHour[i], b);
  }
  refreshHourBars();
  // 7-day strip: "Today" today (green border), then CN/T2..T7
  time_t now = time(nullptr);
  struct tm tmv; localtime_r(&now, &tmv);
  static const char* VN[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  for (int i = 0; i < 7; i++) {
    lv_label_set_text(lblDayName[i], i == 0 ? "Today" : VN[(tmv.tm_wday + i) % 7]);
    lv_label_set_text(lblDayIcon[i], dayIconWord(w.dailyCode[i]));
    snprintf(b, sizeof(b), "%.0f°", w.dailyMax[i]);
    lv_label_set_text(lblDayMax[i], b);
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
  lv_label_set_text(lab, strcmp(p.state, "paused") == 0 ? "Resume" : "Pause");
}
void uiSetWifi(const char* ssid, const char* ip) {
  char b[64]; snprintf(b, sizeof(b), "WiFi: %s  %s", ssid, ip);
  lv_label_set_text(lblWifi, b);
}
void uiSetStatus(const String& msg) { lv_label_set_text(lblStatus, msg.c_str()); }
