// Desk Buddy â€” LVGL UI: 6 tiles, swipe left/right.
//   0 Home | 1 Lights | 2 Printer | 3 Work | 4 Timer | 5 Settings
// English and Vietnamese use the same navigation and controls.
#pragma once
#include <lvgl.h>
#include "data.h"
#include "daily_news.h"

#ifdef DESKBUDDY_WOKWI
void uiSimNextPage();
void uiSimReminderSnooze();
void uiSimReminderAction();  // sim only: tap the dialog's primary button

#endif
void uiBegin();                 // initialize the display and build Home
void uiCancelSwipe();
bool uiTrackSwipe(lv_indev_t* input, lv_indev_data_t& sample);
void uiTick();                  // lv_timer_handler + touch, call in loop()
enum class DisplayActivity { Visible, Dark, ExtendedDark };
DisplayActivity uiDisplayActivity(uint32_t now);
void uiUpdateClock();           // every second
void uiUpdateWeather(const WeatherData &w);
void uiUpdateDailyNews(const DailyNews& news);
void uiFinishNewsRefresh(const char* message);
void uiUpdatePurifier(const PurifierData& data);
void uiPurifierPowerDone();
void uiTuyaDone(uint8_t mask);
void uiUpdatePrinter(const PrinterData &p, const PlugState &plug);
void uiUpdateLights(const BulbState &b, const SwitchState sw[2], const PlugState &plug);
void uiUpdateTimer();
void uiUpdateWork();              // every second: session, water, meds
constexpr int PrinterErrorReminder = 7;
constexpr int PrintCompleteReminder = 8;
constexpr int MissedMedicineReminder = 9;
constexpr int IdlePowerReminder = 10;
bool uiShowReminder(int kind, int slot, const char* title, const char* msg, bool audible = true);
// kind: 1 water, 2 move, 4 medication (3 eye is a toast and chime, no overlay)
bool uiReminderShowing();        // true while a reminder overlay is up
bool uiModalBusy();              // reminder or time editor is up
bool uiQuietPrinterReminderShowing();
void uiMutePrinterReminder();
bool uiIdlePowerReminderShowing();
void uiSyncIdlePowerPrompt(uint32_t prompt, bool screenVisible);
void uiSetWifi(const char* ssid, const char* ip, const char* setupPassword);
void uiSetUpdateAvailable(bool available);
void uiSetWifiStatus(const char* message);
void uiSetUpdateStatus(const char* message);
void uiShowToast(const char* msg);  // brief overlay, e.g. "Print paused"
void uiBacklight(int pct);      // 10..100
int uiAwakeSeconds();          // zero keeps the backlight on
void uiLoadAwakeSeconds(int seconds);
uint32_t uiFlushCount();        // LVGL flushes since boot (sim diagnostics)
uint32_t uiFlushMaxY();         // lowest (largest y2) row LVGL ever flushed
void uiForceRedraw();           // invalidate the whole screen (sim workaround)
void uiTouchDebugLog();         // sim only: log touch diagnostics
