// Desk Buddy — LVGL UI: 5 tiles, swipe left/right.
//   0 Home (clock + weather, decor page) | 1 Timer | 2 Lights
//   3 Printer | 4 Settings / OTA
// UI text is English (the bundled Montserrat font has no Vietnamese
// diacritics); the README is in Vietnamese.
#pragma once
#include <lvgl.h>
#include "data.h"

void uiBegin();                 // init TFT + LVGL + build all tiles
void uiTick();                  // lv_timer_handler + touch, call in loop()
void uiUpdateClock();           // every second
void uiUpdateWeather(const WeatherData &w);
void uiUpdatePrinter(const PrinterData &p, const PlugState &plug);
void uiUpdateLights(const BulbState &b, const SwitchState sw[2], const PlugState &plug);
void uiUpdateTimer();
void uiSetWifi(const char* ssid, const char* ip);
void uiSetStatus(const String& msg);  // small status line on Settings tile
void uiShowToast(const char* msg);  // brief overlay, e.g. "Print paused"
void uiBacklight(int pct);      // 10..100
