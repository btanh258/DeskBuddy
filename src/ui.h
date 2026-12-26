// DeskBuddy — five main tabs. Tap the Home clock card to open Timer.
// English and Vietnamese use the same navigation and controls.
#pragma once
#include <lvgl.h>
#include "data.h"
#include "home_polling.h"
#include "nest_music.h"

#ifdef DESKBUDDY_WOKWI
void uiSimNextPage();
void uiSimReminderSnooze();
void uiSimReminderAction();  // sim only: tap the dialog's primary button

#endif
void uiBegin(bool startDark = false);                 // initialize the display and build Home
void uiCancelSwipe();
bool uiTrackSwipe(lv_indev_t* input, lv_indev_data_t& sample);
uint32_t uiTick();                  // lv_timer_handler + touch, call in loop()
enum class DisplayActivity { Visible, Dark, ExtendedDark };
DisplayActivity uiDisplayActivity(uint32_t now);
bool uiViewingPrinter();
bool uiViewingPrinterDetails();
bool uiViewingDevices();
void uiWakeForUser();
HomeView uiHomeView();
void uiAmbientMinute();
void uiAmbientWorkTick();
void uiCacheAmbient(const WeatherData& weather, const MusicState& current);
bool uiCanResumeAfterAlarm();
bool uiInactiveForNightSleep(uint32_t now);
bool uiBlocksScheduledSleep(bool settingsIdle = false);
void uiSetSleepBacklight(bool entering);
bool uiSleepGestureInProgress();
void uiUpdateClock();           // every second
void uiUpdateMusic(const MusicState& state);
void uiUpdateWeather(const WeatherData &w);
void uiUpdatePurifier(const PurifierData& data);
void uiPurifierPowerDone();
void uiTuyaDone(uint8_t mask);
void uiUpdatePrinter(const PrinterData &p, const PlugState &plug, bool automatic = true);
void uiUpdateLights(const BulbState &b, const SwitchState sw[2], const PlugState &plug);
void uiUpdateTimer();
void uiUpdateWork();
struct WorkNotices {
  uint8_t kinds[3]{}, finishedMask = 0;
};
WorkNotices uiWorkNotices();
void uiRestoreWorkNotices(const WorkNotices& saved);
void uiShowWorkNotice(int kind);
void uiShowMedicineNotice(int slot);
constexpr int PrinterErrorReminder = 7;
constexpr int PrintCompleteReminder = 8;
constexpr int MissedMedicineReminder = 9;
constexpr int IdlePowerReminder = 10;
constexpr int PrinterPowerOnReminder = 11;
void uiSyncPrinterPowerOn(uint32_t visit, bool requestDone, bool checkingPlug);
bool uiShowReminder(int kind, int slot, const char* title, const char* msg, bool audible = true, int day = -1);
bool uiModalBusy();              // reminder or time editor is up
bool uiStatusPopupOpen();        // also includes a brief status toast
PendingMedicine uiPendingMedicine();
void uiMutePrinterReminder();
void uiSyncIdlePowerPrompt(uint32_t prompt, uint32_t cycle);
void uiSetWifi(const char* ssid, const char* ip, const char* setupPassword);
void uiSetUpdateAvailable(bool available);
void uiSetWifiStatus(const char* message);
enum class WebOtaState { Closed, Open, Receiving };
void uiSetUpdateStatus(const char* message, WebOtaState state);
enum class ToastSound { Silent, Popup, PrinterPopup, Connection };
void uiShowToast(const char* msg, ToastSound sound = ToastSound::Popup);  // Brief, non-modal status message
void uiBacklight(int pct);      // 10..100
int uiAwakeSeconds();          // zero keeps the backlight on
void uiLoadAwakeSeconds(int seconds);
uint32_t uiFlushCount();        // LVGL flushes since boot (sim diagnostics)
uint32_t uiFlushMaxY();         // lowest (largest y2) row LVGL ever flushed
void uiForceRedraw();           // invalidate the whole screen (sim workaround)
void uiTouchDebugLog();         // sim only: log touch diagnostics
