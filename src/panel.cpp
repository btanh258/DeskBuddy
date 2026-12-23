#include "panel.h"
#include "cst_touch.h"
#include "profile.h"
#include "ui.h"
#include "device_config.h"
#include <Preferences.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <Wire.h>
#ifdef DESKBUDDY_GOFA
#include <driver/gpio.h>
#endif
#include <XPT2046_Touchscreen.h>

namespace {
constexpr int width = 320, height = 240;
#ifdef DESKBUDDY_WOKWI
constexpr uint8_t touchAddress = 0x38;
constexpr bool defaultFlipped = true;
#else
constexpr uint8_t touchAddress = 0x15;
constexpr bool defaultFlipped = false;
#endif
bool flipped = defaultFlipped;
bool backlightOn = true;
constexpr char preferenceNamespace[] = "deskbuddy";
constexpr char rotationKey[] = "display_flip";
TFT_eSPI tft;
#ifndef DESKBUDDY_WOKWI
SPIClass touchSpi(VSPI);
XPT2046_Touchscreen resistive(33, 36);
bool capacitive = false;
int backlightPin;
#ifdef ST7789_2_DRIVER
uint32_t sleepOutAt = 0;
uint8_t pendingBacklight = 0;
constexpr uint32_t sleepCommandSettleMs = 5;
constexpr uint32_t minimumAwakeMs = 120;
#endif
#endif
// The CYD sends pixels synchronously over SPI. Ten rows fit in RTC slow RAM
// alongside deep-sleep state, leaving the regular DRAM free for TLS.
#if defined(CONFIG_IDF_TARGET_ESP32) && !defined(DESKBUDDY_WOKWI)
RTC_NOINIT_ATTR lv_color_t pixels[width * 10];
#elif defined(DESKBUDDY_WOKWI)
// Leave room in simulator DRAM for the decoded weather icon.
lv_color_t pixels[width * 8];
#else
lv_color_t pixels[width * 12];
#endif
lv_disp_draw_buf_t drawBuffer;
lv_disp_drv_t display;
lv_indev_drv_t pointer;
uint32_t flushes = 0, maxY = 0;

#ifdef DESKBUDDY_WOKWI
uint32_t touchPresses = 0, touchErrors = 0, touchSwipes = 0;
#endif

void flush(lv_disp_drv_t* driver, const lv_area_t* area, lv_color_t* colors) {
  ++flushes;
  if (area->y2 > static_cast<int>(maxY)) maxY = area->y2;
#ifdef DESKBUDDY_WOKWI
  if (flushes <= 24) Serial.printf("flush #%lu\n", static_cast<unsigned long>(flushes));
#endif
  const int w = area->x2 - area->x1 + 1;
  const int h = area->y2 - area->y1 + 1;
#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
  if (pendingBacklight) {
    // Defer any remaining LCD setup time to rendering so a wake never holds up the alarm.
    const uint32_t awakeMs = millis() - sleepOutAt;
    if (awakeMs < sleepCommandSettleMs) delay(sleepCommandSettleMs - awakeMs);
  }
#endif
  tft.startWrite();
  tft.setAddrWindow(area->x1, area->y1, w, h);
  tft.pushColors(&colors->full, w * h, true);
  tft.endWrite();
#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
  if (pendingBacklight && lv_disp_flush_is_last(driver)) {
    ledcWrite(backlightPin, pendingBacklight);
    pendingBacklight = 0;
  }
#endif
#ifdef DESKBUDDY_PROFILE
  profileFlush();
#endif
  lv_disp_flush_ready(driver);
}

#ifndef DESKBUDDY_WOKWI
void touchRegister(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(touchAddress);
  Wire.write(reg);
  Wire.write(value);
  Wire.endTransmission();
}

bool probeTouch() {
  pinMode(25, OUTPUT);
  digitalWrite(25, LOW);
  delay(10);
  digitalWrite(25, HIGH);
  delay(100);
  if (!Wire.begin(33, 32, 400000)) return false;
  Wire.setTimeOut(8);
  // CST may answer late after a cold start. Bound retries before switching
  // GPIOs to the XPT2046 SPI fallback.
  for (int attempt = 0; attempt < 8; ++attempt) {
    if (attempt) delay(25);
    Wire.beginTransmission(touchAddress);
    if (Wire.endTransmission() != 0) continue;
    touchRegister(0xFE, 0x01);
    touchRegister(0xEC, 0x01);
    touchRegister(0xFA, 0x70);
    return true;
  }
  return false;
}

TouchSample getCapacitivePoint(int& x, int& y) {
  Wire.beginTransmission(touchAddress);
  Wire.write(0x00);
  if (Wire.endTransmission(false) != 0 || Wire.requestFrom(touchAddress, uint8_t{7}) != 7) return TouchSample::ReadError;
  uint8_t bytes[7];
  for (auto& byte : bytes) byte = Wire.read();
  return decodeCstTouch(bytes, width, height, x, y);
}
#endif

#ifdef DESKBUDDY_WOKWI
TouchSample getSimulatorPoint(int& x, int& y) {
  // Read a complete FT6206 report beginning at register 0.
  Wire.beginTransmission(touchAddress);
  Wire.write(0x00);
  if (Wire.endTransmission(false) != 0 || Wire.requestFrom(touchAddress, uint8_t{16}) != 16)
    return TouchSample::ReadError;
  uint8_t bytes[16];
  for (auto& byte : bytes) byte = Wire.read();
  const int contacts = bytes[2] & 0x0F;
  if (contacts == 0 || (bytes[3] >> 6) == 1) return TouchSample::Released;
  const int rawX = ((bytes[3] & 0x0F) << 8) | bytes[4];
  const int rawY = ((bytes[5] & 0x0F) << 8) | bytes[6];
  if (contacts > 2 || rawX >= height || rawY >= width) return TouchSample::ReadError;
  x = rawY;
  y = height - 1 - rawX;
  return TouchSample::Pressed;
}
#endif

TouchSample readPanelPoint(int& x, int& y) {
#ifdef DESKBUDDY_WOKWI
  return getSimulatorPoint(x, y);
#else
  if (capacitive) return getCapacitivePoint(x, y);
  if (!resistive.touched()) return TouchSample::Released;
  const TS_Point raw = resistive.getPoint();
  if (raw.x < 100 || raw.x > 4000 || raw.y < 100 || raw.y > 4000)
    return TouchSample::ReadError;
  x = constrain(map(raw.y, 200, 3900, 0, width - 1), 0, width - 1);
  y = constrain(map(raw.x, 200, 3900, height - 1, 0), 0, height - 1);
  return TouchSample::Pressed;
#endif
}

void readTouch(lv_indev_drv_t*, lv_indev_data_t* data) {
  static lv_point_t last{};
  static bool pressed = false;
  static uint32_t lastRead = 0;
  auto* input = lv_indev_get_act();
  int x = 0, y = 0;
  const auto sample = readPanelPoint(x, y);
#ifdef DESKBUDDY_WOKWI
  if (sample == TouchSample::Pressed && !pressed) ++touchPresses;
  if (sample == TouchSample::ReadError) ++touchErrors;
#endif
  if (sample == TouchSample::Pressed) {
    last.x = flipped ? width - 1 - x : x;
    last.y = flipped ? height - 1 - y : y;
    lastRead = millis();
    pressed = true;
  } else if (sample == TouchSample::Released) {
    pressed = false;
  } else if (pressed && millis() - lastRead >= 60) {
    // An I2C error is not a finger release. Abort a prolonged dropout.
    lv_indev_reset(input, nullptr);
    uiCancelSwipe();
    pressed = false;
  }
  data->point = last;
  data->state = pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
  if (uiTrackSwipe(input, *data)) {
#ifdef DESKBUDDY_WOKWI
    ++touchSwipes;
#endif
  }
}

void loadRotation() {
  Preferences state;
  if (state.begin(preferenceNamespace, false)) {
    flipped = state.getBool(rotationKey, defaultFlipped);
    state.end();
  }
}

bool saveRotation() {
  Preferences state;
  if (!state.begin(preferenceNamespace, false)) return false;
  const bool saved = state.putBool(rotationKey, flipped) != 0;
  state.end();
  return saved;
}
}
#ifdef DESKBUDDY_GOFA
void panelPrepareHudRestart() {
  // Hold the backlight low even while the CPU reboots to reclaim BLE memory.
  panelBacklight(0);
  gpio_hold_en(static_cast<gpio_num_t>(backlightPin));
}
#endif

void panelBegin() {
#ifndef DESKBUDDY_WOKWI
  // ST7789 init briefly enables inversion and DISPON before TFT_INVERSION_OFF.
  // Hide retained LCD pixels until LVGL has flushed the first complete frame.
#ifdef ILI9341_2_DRIVER
  backlightPin = 21;
#else
  backlightPin = deviceConfig().backlightPin;
#endif
  ledcAttach(backlightPin, 5000, 8);
  ledcWrite(backlightPin, 0);
#ifdef DESKBUDDY_GOFA
  gpio_hold_dis(static_cast<gpio_num_t>(backlightPin));
#endif
#endif
  delay(150);
  tft.init();
  tft.setRotation(0);
  tft.fillScreen(TFT_BLACK);
  loadRotation();
  tft.setRotation(flipped ? 3 : 1);
#ifdef DESKBUDDY_WOKWI
  Wire.begin(33, 32, 400000);
  Wire.setTimeOut(8);
#else
  capacitive = probeTouch();
  if (!capacitive) {
    Wire.end();
    touchSpi.begin(25, 39, 32, 33);
    resistive.begin(touchSpi);
    resistive.setRotation(1);
  }
#endif
  lv_init();
  lv_disp_draw_buf_init(&drawBuffer, pixels, nullptr, sizeof(pixels) / sizeof(pixels[0]));
  lv_disp_drv_init(&display);
  display.hor_res = width;
  display.ver_res = height;
  display.draw_buf = &drawBuffer;
#ifdef DESKBUDDY_PROFILE
  display.monitor_cb = [](lv_disp_drv_t*, uint32_t ms, uint32_t pixels) { profileFrame(ms, pixels); };
#endif
  display.flush_cb = flush;
  lv_disp_t* disp = lv_disp_drv_register(&display);
  lv_disp_set_theme(disp, nullptr);
  lv_indev_drv_init(&pointer);
  pointer.type = LV_INDEV_TYPE_POINTER;
  pointer.read_cb = readTouch;
  lv_indev_drv_register(&pointer);
  lv_timer_set_period(pointer.read_timer, TouchReadScreenOnMs);
}

void panelBacklight(int percent) {
  const bool on = percent > 0;
#ifndef DESKBUDDY_WOKWI
  const uint8_t duty = map(constrain(percent, 0, 100), 0, 100, 0, 255);
#ifdef ST7789_2_DRIVER
  if (on && (!flushes || !backlightOn || pendingBacklight)) {
    pendingBacklight = duty;
  } else {
    pendingBacklight = 0;
    ledcWrite(backlightPin, duty);
  }
#else
  ledcWrite(backlightPin, duty);
#endif
#endif
  if (backlightOn == on) return;
  backlightOn = on;
  lv_timer_set_period(pointer.read_timer, on ? TouchReadScreenOnMs : TouchReadScreenOffMs);
  // LVGL invalidations resume the refresh timer, so pause both while dark.
  lv_disp_enable_invalidation(nullptr, on);
  auto* refresh = _lv_disp_get_refr_timer(nullptr);
  if (on) {
#if defined(ST7789_2_DRIVER) && !defined(DESKBUDDY_WOKWI)
    tft.writecommand(TFT_SLPOUT);
    sleepOutAt = millis();
#endif
    uiForceRedraw();
    lv_timer_resume(refresh);
    lv_timer_ready(refresh);
  } else {
    lv_timer_pause(refresh);
#ifdef DESKBUDDY_WOKWI
    // The simulated ILI9341 has no controllable backlight.
    tft.fillScreen(TFT_BLACK);
#elif defined(ST7789_2_DRIVER)
    // Also finish this sequence before the ESP32 itself enters deep sleep.
    const uint32_t awakeMs = millis() - sleepOutAt;
    if (awakeMs < minimumAwakeMs) delay(minimumAwakeMs - awakeMs);
    tft.writecommand(TFT_SLPIN);
    delay(sleepCommandSettleMs);
#endif
  }
}

bool panelFlipped() {
  return flipped;
}

void panelSetFlipped(bool enabled) {
  if (flipped == enabled) return;
  flipped = enabled;
  tft.setRotation(flipped ? 3 : 1);
  uiForceRedraw();
  if (!saveRotation()) uiShowToast("Could not save rotation", ToastSound::Silent);
}
uint32_t uiFlushCount() { return flushes; }
uint32_t uiFlushMaxY() { return maxY; }
void uiForceRedraw() { lv_obj_invalidate(lv_scr_act()); }
void uiTouchDebugLog() {
#ifdef DESKBUDDY_WOKWI
  Serial.printf("Touch presses=%lu swipes=%lu read_errors=%lu\r\n",
                static_cast<unsigned long>(touchPresses),
                static_cast<unsigned long>(touchSwipes),
                static_cast<unsigned long>(touchErrors));
#endif
}
