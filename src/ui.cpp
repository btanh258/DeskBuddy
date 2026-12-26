#include "ui.h"
#include "aod.h"
#include "aod_clock.h"
#ifdef DESKBUDDY_GOFA
#include "gofa_view.h"
#include "gofa_alert.h"
#include "gofa_session.h"
#endif
#include "lunar_calendar.h"
#include "ui_icons.h"
#include "leaf_clock.h"
#include "ui_language.h"
#include "ui_theme.h"
#include "panel.h"
#include "local_preferences.h"
#include "night_sleep.h"
#include "printer_power.h"
#include "runtime.h"
#include "profile.h"
#include "version.h"
#include "weather_icon_assets.h"
#include <time.h>
#include <math.h>
#include <algorithm>
#include <list>
#include <string>
#include "notification_wake.h"

extern "C" {
LV_FONT_DECLARE(desk_font_vi_12)
LV_FONT_DECLARE(desk_font_vi_14)
LV_FONT_DECLARE(desk_font_vi_16)
LV_FONT_DECLARE(desk_font_vi_20)
}

namespace {
using namespace desk_ui;
bool night = true;
lv_color_t pigment(Ink ink) { return paint(ink, night); }

constexpr int width = 320, height = 240;
constexpr int margin = 8, contentWidth = width - 2 * margin;
constexpr int bodyTop = 48;
constexpr int contentTop = 60, touchHeight = 44, actionHeight = 48, footerY = 184;
constexpr int tabBarHeight = touchHeight;
constexpr int cardRadius = 10, dialogRadius = 12, rowHeight = 52;
constexpr int rowIconInset = 10, rowTextInset = 40;
constexpr int printerMetricsCenter = 122;
constexpr int layerTextWidth = 113;
constexpr int timeLeftTextWidth = 114;

enum Page { Home, Lights, Printer, Work, Timer, Settings, PageCount };
constexpr Page mainTabs[] = {Lights, Printer, Home, Work, Settings};
constexpr int tabCount = sizeof(mainTabs) / sizeof(mainTabs[0]);
static_assert(width % tabCount == 0);

Page adjacentTab(Page page, int direction) {
  const Page parent = page == Timer ? Home : page;
  const auto index = std::find(mainTabs, mainTabs + tabCount, parent) - mainTabs;
  return mainTabs[(index + tabCount + direction) % tabCount];
}

enum class View { Main, Music, Weather, Purifier, Hourly, Daily, Bulb, BulbPresets, BulbTimer, Terrarium, FishTank, Plug, PrintDetails,
#ifdef DESKBUDDY_GOFA
                  Gofa,
#endif
                  WorkReminders, Medicine, Stopwatch, Alarms, Presets, Display, Wifi, Update, SleepSettings, Awake, Schedule, Aod, AodContent, Language, ForecastModelSettings };
constexpr bool isTimerTab(View tab) {
  return tab == View::Main || tab == View::Stopwatch || tab == View::Alarms;
}
enum Device { Bedroom, Terrarium, FishTank, PrinterPlug, AirPurifier, DeviceCount };
struct DeviceTile { const char* title; Artwork icon; View options; };
constexpr DeviceTile deviceTiles[] = {
    {"Bedroom", Artwork::Lamp, View::Bulb}, {"Terrarium", Artwork::Plant, View::Terrarium},
    {"Fish Tank", Artwork::Fish, View::FishTank}, {"Plug i7", Artwork::Plug, View::Plug},
    {"Purifier", Artwork::Purifier, View::Purifier}};
static_assert(sizeof(deviceTiles) / sizeof(deviceTiles[0]) == DeviceCount);
enum Control {
  ForecastMode, CountdownPreset, CountdownToggle, CountdownClear,
  StopwatchToggle, StopwatchClear, AlarmTime, AlarmToggle, NetAction,
  LightPreset, BulbOffDelay, Brightness, Temperature, PrinterToggle, PrinterCancel,
  Backlight, FlipDisplay, SoundToggle, WorkToggle, WorkPause, WaterPlus,
  MedCount, MedTime, MedToggle, ReminderDone, ReminderSnooze,
  TimeEditHour, TimeEditMinute, TimeEditDone, TimeEditCancel, AwakeMode, CycleTheme, SetLanguage,
  SoundMenuOpen, SoundMenuClose, SamplePlay, SleepToggle, SleepTime, SleepOptions, SleepAction, SleepDismiss, AodDuration, AodToggle, AodLevel, AodPreview, SetForecastModel, MusicControl, OpenView, OpenPage
};
static_assert(OpenPage < 64 && PageCount <= 8);
enum class PrintConfirm { None, Pause, Cancel };
constexpr uint32_t PrintConfirmMs = 5000;
constexpr int bulbOffDelayCount = sizeof(BulbOffDelays) / sizeof(BulbOffDelays[0]);
constexpr int weatherContentTop = contentTop + touchHeight + margin;
constexpr int weatherContentHeight = height - margin - weatherContentTop;
constexpr int weatherTabWidth = (contentWidth - margin) / 2;
constexpr int hourColumnWidth = contentWidth / 8, dayColumnWidth = contentWidth / 7;
constexpr int HourBarBottom = 92, HourBarMaxHeight = 62;
constexpr int dayHighY = 30, dayLowY = 91, dayGlyphWidth = 34, dayGlyphHeight = 27;
constexpr int overviewHours[] = {0, 3, 7};
constexpr int overviewColumns = sizeof(overviewHours) / sizeof(overviewHours[0]);

constexpr int AwakeSeconds[] = {5, 10, 15, 30, 0};
constexpr int AwakeModeCount = sizeof(AwakeSeconds) / sizeof(AwakeSeconds[0]);
constexpr char Celsius[] = "\xC2\xB0" "C";
constexpr char TempCelsius[] = "Temp \xC2\xB0" "C";
constexpr const char* weekdays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

MusicState music;
struct Fields {
  lv_obj_t *musicBadge, *track, *artist, *playPause, *previousTrack, *nextTrack, *volume, *quieter, *louder;
  lv_obj_t *clock, *date, *temp, *weather, *weatherArt, *location, *air, *airPill, *forecastTitle;
  lv_obj_t* lunar;
  lv_obj_t *weatherValue[4];
  struct ForecastColumn { lv_obj_t *heading, *top, *bottom; };
  ForecastColumn overviewHourly[overviewColumns];
  lv_obj_t *purifierName, *purifierPm, *purifierStatus, *purifierTemp, *purifierHumidity, *purifierFilter;
  lv_obj_t *hour[8], *hourValue[8], *bar[8], *day[7], *dayHigh[7], *dayLow[7], *dayGlyph[7];
  lv_obj_t *countdown, *cdButton, *cdState, *cdClear, *stopwatch, *stopwatchFraction, *swButton, *alarm[2], *alarmToggle[2];
  lv_obj_t *device[DeviceCount], *lightStatus[DeviceCount], *switchConnection;
  lv_obj_t *bright, *tempSlider, *power, *plugReason, *plugTemps, *lightPreset[5];
  lv_obj_t *bulbTimerStatus, *bulbDelay[bulbOffDelayCount], *bulbCancelTimer;
  lv_obj_t *printerState, *file, *printProgress, *progressBar, *layer, *head, *bed;
  lv_obj_t *fan, *z, *printTime, *printLeft, *printPower, *printFinish, *printLeftIcon, *printFilament, *printMessage;
  lv_obj_t *pauseButton, *resumeButton, *cancelButton;
  lv_obj_t *wifi, *ip, *wifiDetail, *wifiSetupButton, *status, *brightnessValue, *soundLevel, *otaUrl, *githubUpdateButton, *webUpdateButton;
  lv_obj_t *workTime, *workState, *workButton, *workPause;
  lv_obj_t *water, *move, *waterReminder, *medCount, *medRow[WORK_MED_MAX];
  lv_obj_t *medTime[WORK_MED_MAX], *medToggle[WORK_MED_MAX], *medTaken[WORK_MED_MAX];
} fields;

Page active = Home;
View view = View::Main;
View timerTab = View::Main;
View bulbTimerReturn = View::Bulb;
int pendingPage = -1;
bool rain = false, rebuild = false;
bool githubUpdateAvailable = false;
WebOtaState webOtaState = WebOtaState::Closed;
bool wifiViewDirty = true, wifiClockReady = false;
int reminderKind = 0, reminderSlot = -1;
int awakeMode = 3;  // 30 seconds before preferences load.
bool backlightSleeping = false, touchDown = false, wakingTouch = false;
bool deviceTouchMoved = false;
lv_obj_t* deviceTouchOrigin = nullptr;
uint32_t lastTouchAt = 0, backlightOffAt = 0;
uint32_t lastNightActivityAt = 0;
bool interactedOutsideAlarm = false;
PlugOffState plugConfirmation = PlugOffState::Blocked;
bool printerLossStarted = false, printerLossConfirmed = false;
uint32_t printerLossAt = 0;
PrintConfirm printConfirm = PrintConfirm::None;
uint32_t printConfirmAt = 0, printConfirmSession = 0;
uint32_t plugArmedAt = 0, tickAt = 0;
uint32_t toastAt = 0;
#if defined(ARDUINO_ARCH_ESP32) && !defined(DESKBUDDY_WOKWI)
RTC_DATA_ATTR
#endif
char deferredToast[80]{};
bool printerRenderedFresh = false, weatherRenderedFresh = false, aqiRenderedFresh = false;
bool plugPowerRenderedFresh = false;
long stopwatchRenderedHundredths = -1;
uint32_t stopwatchPaintAt = 0;
WeatherData weatherData;
time_t renderedHomeMinute = -1;
int renderedHomeDate = -1;
int renderedForecastDate = 0;
int todayAtForecastLocation(const WeatherData& current, time_t now) {
  if (now < ClockValidSince) return 0;
  const time_t shifted = now + current.utcOffsetSeconds;
  tm calendar{};
#ifdef _WIN32
  if (gmtime_s(&calendar, &shifted)) return 0;
#else
  if (!gmtime_r(&shifted, &calendar)) return 0;
#endif
  return forecastDate(calendar);
}
void updateDailyForecast(const WeatherData& current, int today);
PurifierData purifierData;
PrinterData printerData;
BulbState bulbData;
SwitchState switchData[2];
PlugState plugData;
char ssid[36] = "Offline", ip[20] = "--";
char wifiStatus[80] = "", updateStatus[80] = "";
#ifdef DESKBUDDY_WOKWI
constexpr char WaitingForTime[] = "Waiting for time";
#else
constexpr char WaitingForTime[] = "Waiting for NTP";
#endif
char setupPassword[11] = "";
lv_obj_t *body = nullptr, *headerPanel = nullptr, *reminder = nullptr;
lv_obj_t* toast = nullptr;
lv_obj_t* forecastHeaderButton = nullptr;
bool purifierPowerPending = false;
uint8_t tuyaPending = 0;
// Break countdown inside the reminder dialog (eye 20 s, move 5 min).
lv_obj_t* reminderAction = nullptr;  // the dialog's primary button
lv_obj_t* idlePowerMessage = nullptr;
uint32_t idlePowerPromptShown = 0, lastIdleCycleShown = 0;
uint32_t powerOnVisit = 0, declinedPowerVisit = 0;
bool powerOnPending = false, checkingPrinterPlug = false;
struct Notice {
  int kind, slot, day;
  std::string title, message;
  bool audible;
  uint32_t ringStartedAt = 0;
  bool counting = false, finished = false, announceOnReveal = false;
  uint32_t started = 0, duration = 0;
};
// Keep only the front notice rendered. Older ones use no LVGL objects.
std::list<Notice> notices;
NotificationWake notificationWake;
constexpr uint32_t MaxRingMs = 2 * 60 * 1000;
constexpr uint32_t ReminderWakeMs = 30000;
constexpr uint32_t ToastVisibleMs = 2000;
bool alarmRinging = false;

bool alarmKind(int kind) { return kind == 5 || kind == 6; }
bool repeatingKind(int kind) {
  return (kind >= 1 && kind <= 4) || alarmKind(kind) || kind == PrinterErrorReminder;
}
bool routineKind(int kind) { return kind >= 1 && kind <= 3; }
bool medicineKind(int kind) { return kind == 4 || kind == MissedMedicineReminder; }

void startAmbient(bool preview);
void closeAmbient();
void wakeForNotice(uint32_t holdMs, uint32_t now = millis()) {
  if (holdMs) notificationWake.start(now, holdMs);
  lastTouchAt = now;
  if (backlightSleeping) {
    closeAmbient();
    backlightSleeping = false;
    panelBacklight(displayBrightness);
  }
}
void syncNoticeSound(bool arriving);
void renderNotice(bool arriving);
void clearToast();
bool breakCounting = false;          // a break countdown is running
bool workViewDirty = true;
bool breakFinished = false;          // countdown reached 0; button shows "Done"
uint32_t breakStartedAt = 0, breakDurationMs = 0;
uint32_t breakLastShown = 0;         // last whole second shown on the button

enum class TimeEdit { Alarm, Medicine };
lv_obj_t *timeEditor = nullptr, *editTimeLabel = nullptr, *editTimeSave = nullptr;
lv_obj_t* sleepActions = nullptr;
lv_obj_t* soundMenu = nullptr;
constexpr struct { SoundSample sound; const char* name; } menuSamples[] = {
  {SoundSample::Routine, "Health reminder"}, {SoundSample::Medicine, "Medicine"},
  {SoundSample::Alarm, "Alarms"}, {SoundSample::PrintDone, "Print complete"},
  {SoundSample::PrintError, "Printer error"}, {SoundSample::Popup, "Popup sound"}
};
constexpr int sampleCount = sizeof(menuSamples) / sizeof(*menuSamples);
lv_obj_t* sampleButtons[sampleCount]{};
SoundSample highlightedSample = SoundSample::Count;
TimeEdit editKind = TimeEdit::Alarm;
int editSlot = -1;
int draftMinute = 0;
bool undoRunning = false, undoPaused = false;
long undoSeconds = 0;
uint32_t undoAt = 0;
constexpr uint32_t UndoWindowMs = 5000;

void interact(lv_event_t* event);
void closeSleepActions();
void closeSoundMenu();
enum class WeatherGlyph {
  None, Sun, MostlyClear, PartlyCloudy, MostlyCloudy, Fog, Drizzle, Rain, FreezingRain, HeavyRain,
  Flurries, HeavySnow, SnowGrains, SnowShowers, Storm
};
WeatherGlyph dayGlyphs[7] = {};
WeatherGlyph homeGlyph = WeatherGlyph::None;
bool moonWeather = true;
struct ColoredIcon {
  const char* symbol = nullptr;
  Ink rgb = accent;
};

void color(lv_obj_t* object, lv_color_t value, lv_style_selector_t selector = 0) {
  lv_style_value_t previous{};
  if (lv_obj_get_local_style_prop(object, LV_STYLE_BG_COLOR, &previous, selector) != LV_STYLE_RES_FOUND ||
      previous.color.full != value.full)
    lv_obj_set_style_bg_color(object, value, selector);
  if (lv_obj_get_local_style_prop(object, LV_STYLE_BG_OPA, &previous, selector) != LV_STYLE_RES_FOUND ||
      previous.num != LV_OPA_COVER)
    lv_obj_set_style_bg_opa(object, LV_OPA_COVER, selector);
}

void color(lv_obj_t* object, Ink rgb, lv_style_selector_t selector = 0) {
  color(object, pigment(rgb), selector);
}

void textColor(lv_obj_t* object, lv_color_t value, lv_style_selector_t selector = 0) {
  lv_style_value_t previous{};
  if (lv_obj_get_local_style_prop(object, LV_STYLE_TEXT_COLOR, &previous, selector) != LV_STYLE_RES_FOUND ||
      previous.color.full != value.full)
    lv_obj_set_style_text_color(object, value, selector);
}

void textColor(lv_obj_t* object, Ink rgb, lv_style_selector_t selector = 0) {
  textColor(object, pigment(rgb), selector);
}

void position(lv_obj_t* object, lv_obj_t* parent, int x, int y) {
  lv_obj_set_pos(object, x, parent == body ? y - bodyTop : y);
}

lv_obj_t* box(lv_obj_t* parent, int x, int y, int w, int h, Ink rgb, int radius = 0) {
  auto* object = lv_obj_create(parent);
  lv_obj_remove_style_all(object);
  lv_obj_clear_flag(object, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
  position(object, parent, x, y);
  lv_obj_set_size(object, w, h);
  color(object, rgb);
  lv_obj_set_style_radius(object, radius, 0);
  return object;
}

lv_obj_t* modalBackdrop() {
  auto* backdrop = box(lv_layer_top(), 0, 0, width, height, shadow);
  lv_obj_add_flag(backdrop, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(backdrop, LV_OBJ_FLAG_GESTURE_BUBBLE);
  lv_obj_set_style_bg_opa(backdrop, LV_OPA_50, 0);
  return backdrop;
}

lv_obj_t* dialogFrame(lv_obj_t* parent, int x, int y, int w, int h, Ink accent) {
  auto* dialog = box(parent, x, y, w, h, canvas, dialogRadius);
  lv_obj_set_style_border_width(dialog, 2, 0);
  lv_obj_set_style_border_color(dialog, pigment(accent), 0);
  return dialog;
}

const lv_font_t* uiFont(const lv_font_t* font) {
  if (vietnamese()) {
    if (font == &lv_font_montserrat_12) return &desk_font_vi_12;
    if (font == &lv_font_montserrat_14) return &desk_font_vi_14;
    if (font == &lv_font_montserrat_16) return &desk_font_vi_16;
    if (font == &lv_font_montserrat_20) return &desk_font_vi_20;
  }
  return font;
}

lv_obj_t* label(lv_obj_t* parent, const char* value, int x, int y, int w,
                const lv_font_t* font = &lv_font_montserrat_16, Ink rgb = text,
                lv_text_align_t align = LV_TEXT_ALIGN_LEFT) {
  auto* object = lv_label_create(parent);
  lv_obj_clear_flag(object, LV_OBJ_FLAG_SCROLLABLE);
  position(object, parent, x, y);
  lv_obj_set_width(object, w);
  font = uiFont(font);
  lv_obj_set_style_text_font(object, font, 0);
  lv_obj_set_style_text_color(object, pigment(rgb), 0);
  lv_obj_set_style_text_align(object, align, 0);
  lv_label_set_long_mode(object, LV_LABEL_LONG_SCROLL_CIRCULAR);
  lv_obj_set_height(object, lv_font_get_line_height(font));
  lv_label_set_text(object, tr(value));
  return object;
}

lv_obj_t* wrappedLabel(lv_obj_t* parent, const char* value, int x, int y, int w,
                       const lv_font_t* font = &lv_font_montserrat_16, Ink rgb = text) {
  auto* object = label(parent, value, x, y, w, font, rgb);
  lv_label_set_long_mode(object, LV_LABEL_LONG_WRAP);
  lv_obj_set_height(object, LV_SIZE_CONTENT);
  return object;
}

void centerPrinterMetricLabel(lv_obj_t* label, int textWidth) {
  if (!label) return;
  const auto* font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
  const auto letterSpace = lv_obj_get_style_text_letter_space(label, LV_PART_MAIN);
  const int lineStep = font->line_height + lv_obj_get_style_text_line_space(label, LV_PART_MAIN);
  const char* line = lv_label_get_text(label);
  int lineTop = 0;
  int inkTop = height;
  int inkBottom = 0;
  while (*line) {
    const auto length = _lv_txt_get_next_line(line, font, letterSpace, textWidth, nullptr, LV_TEXT_FLAG_NONE);
    if (!length) break;
    for (uint32_t offset = 0; offset < length;) {
      const auto letter = _lv_txt_encoded_next(line, &offset);
      lv_font_glyph_dsc_t glyph;
      if (!lv_font_get_glyph_dsc(font, &glyph, letter, 0) || !glyph.box_h) continue;
      const int bottom = lineTop + font->line_height - font->base_line - glyph.ofs_y;
      inkTop = min(inkTop, bottom - glyph.box_h);
      inkBottom = max(inkBottom, bottom);
    }
    line += length;
    lineTop += lineStep;
  }
  if (inkTop < inkBottom)
    lv_obj_set_y(label, printerMetricsCenter - bodyTop - (inkTop + inkBottom) / 2);
}

lv_obj_t* paragraph(lv_obj_t* parent, int x, int y, int w, int h, Ink rgb = text) {
  auto* object = label(parent, "", x, y, w, &lv_font_montserrat_14, rgb);
  lv_obj_set_height(object, h);
  return object;
}

void hidden(lv_obj_t* object, bool hide) {
  if (!object) return;
  if (hide) lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_clear_flag(object, LV_OBJ_FLAG_HIDDEN);
}

void putRaw(lv_obj_t* object, const char* value) {
  if (object && strcmp(lv_label_get_text(object), value) != 0) lv_label_set_text(object, value);
}

void put(lv_obj_t* object, const char* value) { putRaw(object, tr(value)); }

void putParagraph(lv_obj_t* object, const char* value, bool translate = true,
                  const lv_font_t* preferred = &desk_font_vi_14, bool resized = false) {
  if (!object) return;
  const char* message = translate ? tr(value) : value;
  if (!resized && strcmp(lv_label_get_text(object), message) == 0) return;
  const int w = lv_obj_get_style_width(object, LV_PART_MAIN);
  const int h = lv_obj_get_style_height(object, LV_PART_MAIN);
  const auto* font = preferred;
  const int lineSpace = lv_obj_get_style_text_line_space(object, LV_PART_MAIN);
  lv_point_t size;
  lv_txt_get_size(&size, message, font, 0, lineSpace, w, LV_TEXT_FLAG_NONE);
  if (size.y > h && font->line_height > desk_font_vi_14.line_height) {
    font = &desk_font_vi_14;
    lv_txt_get_size(&size, message, font, 0, lineSpace, w, LV_TEXT_FLAG_NONE);
  }
  if (size.y > h) {
    font = &desk_font_vi_12;
    lv_txt_get_size(&size, message, font, 0, lineSpace, w, LV_TEXT_FLAG_NONE);
  }
  lv_obj_set_style_text_font(object, font, 0);
  lv_label_set_long_mode(object, size.y <= h ? LV_LABEL_LONG_WRAP : LV_LABEL_LONG_SCROLL_CIRCULAR);
  lv_label_set_text(object, message);
}

template <typename... Args>
void format(lv_obj_t* object, const char* fmt, Args... args) {
  char buffer[112];
  snprintf(buffer, sizeof(buffer), tr(fmt), args...);
  putRaw(object, buffer);
}

constexpr ColoredIcon backIcon{LV_SYMBOL_LEFT, accent};
constexpr ColoredIcon awakeIcon{LV_SYMBOL_EYE_OPEN, amber};
constexpr ColoredIcon soundIcon{LV_SYMBOL_VOLUME_MID, purple}, wifiIcon{LV_SYMBOL_WIFI, blue};
constexpr ColoredIcon updateIcon{LV_SYMBOL_DOWNLOAD, amber}, bellIcon{LV_SYMBOL_BELL, amber};
constexpr ColoredIcon eyeIcon{LV_SYMBOL_EYE_OPEN, accent}, waterIcon{LV_SYMBOL_TINT, blue};
constexpr ColoredIcon languageIcon{LV_SYMBOL_KEYBOARD, coral};

void iconText(lv_obj_t* field, const char* value, ColoredIcon icon) {
  const auto ink = lv_obj_has_state(lv_obj_get_parent(field), LV_STATE_DISABLED) ? muted : icon.rgb;
  lv_label_set_recolor(field, true);
  format(field, "#%06lX %s# %s", static_cast<unsigned long>(iconRgb(ink)), icon.symbol, tr(value));
}

void bind(lv_obj_t* object, lv_event_code_t event, Control control, int argument) {
  lv_obj_add_event_cb(object, interact, event,
                      reinterpret_cast<void*>(static_cast<intptr_t>(1 + control + (argument + 8) * 64)));
}

void buttonColors(lv_obj_t* object, Ink fill) {
  Ink pressed = raised;
  Ink foreground = text;
  switch (fill) {
    case selectedSurface: pressed = selectedPressed; foreground = accent; break;
    case activeNavigation: pressed = activeNavigationPressed; foreground = onFill; break;
    case warmWhite: pressed = night ? amberPressed : raised; foreground = night ? onFill : text; break;
    case coolWhite: pressed = night ? bluePressed : raised; foreground = night ? onFill : text; break;
    case green: pressed = greenPressed; foreground = onFill; break;
    case blue: pressed = bluePressed; foreground = onFill; break;
    case amber: pressed = amberPressed; foreground = onFill; break;
    case danger: pressed = dangerPressed; foreground = onFill; break;
  }
  // Dark solid fills give white button icons contrast in either palette.
  const bool useDarkFill = foreground == onFill && fill != warmWhite && fill != coolWhite;
  color(object, paint(fill, night && !useDarkFill));
  color(object, paint(pressed, night && !useDarkFill), LV_STATE_PRESSED);
  textColor(object, paint(foreground, night && !useDarkFill));
}

lv_obj_t* button(lv_obj_t* parent, const char* value, int x, int y, int w, int h,
                 Control control, int argument = 0, Ink fill = surface, ColoredIcon icon = {},
                 lv_event_code_t trigger = LV_EVENT_CLICKED) {
  auto* object = lv_btn_create(parent);
  lv_obj_remove_style_all(object);
  position(object, parent, x, y);
  lv_obj_set_size(object, w, h);
  buttonColors(object, fill);
  color(object, disabledSurface, LV_STATE_DISABLED);
  textColor(object, muted, LV_STATE_DISABLED);
  lv_obj_set_style_radius(object, cardRadius, 0);
  auto* caption = label(object, value, 0, 0, w - 8, &lv_font_montserrat_16,
                        text, LV_TEXT_ALIGN_CENTER);
  lv_obj_remove_local_style_prop(caption, LV_STYLE_TEXT_COLOR, 0);
  if (icon.symbol) iconText(caption, value, icon);
  lv_obj_center(caption);
  bind(object, trigger, control, argument);
  return object;
}

void caption(lv_obj_t* object, const char* value) {
  if (!object) return;
  auto* field = lv_obj_get_child(object, 0);
  lv_label_set_recolor(field, false);
  put(field, value);
}

void iconCaption(lv_obj_t* object, const char* value, ColoredIcon icon) {
  if (object) iconText(lv_obj_get_child(object, 0), value, icon);
}

void enabled(lv_obj_t* object, bool on) {
  if (!object || lv_obj_has_state(object, LV_STATE_DISABLED) == !on) return;
  if (on) lv_obj_clear_state(object, LV_STATE_DISABLED);
  else lv_obj_add_state(object, LV_STATE_DISABLED);
}

void toggleState(lv_obj_t* object, bool on) {
  if (!object) return;
  caption(object, on ? "On" : "Off");
  buttonColors(object, on ? green : surface);
}

lv_obj_t* slider(lv_obj_t* parent, int x, int y, int w, int lo, int value,
                 Control control, lv_event_code_t event = LV_EVENT_RELEASED) {
  auto* object = lv_slider_create(parent);
  lv_obj_remove_style_all(object);
  position(object, parent, x, y);
  lv_obj_set_size(object, w, 12);
  color(object, raised);
  color(object, green, LV_PART_INDICATOR);
  color(object, green, LV_PART_KNOB);
  constexpr auto disabled = static_cast<lv_style_selector_t>(LV_STATE_DISABLED);
  color(object, disabledSurface, disabled);
  color(object, muted, LV_PART_INDICATOR | disabled);
  color(object, muted, LV_PART_KNOB | disabled);
  lv_obj_set_style_radius(object, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_radius(object, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
  lv_obj_set_style_radius(object, LV_RADIUS_CIRCLE, LV_PART_KNOB);
  lv_obj_set_style_pad_all(object, 3, LV_PART_KNOB);
  lv_obj_set_ext_click_area(object, (touchHeight - 12) / 2);
  if (control == Brightness || control == Backlight || control == AodLevel) {
    lv_slider_set_range(object, brightnessPosition(lo), brightnessPosition(100));
    lv_slider_set_value(object, brightnessPosition(value), LV_ANIM_OFF);
  } else {
    lv_slider_set_range(object, lo, 100);
    lv_slider_set_value(object, value, LV_ANIM_OFF);
  }
  bind(object, event, control, 0);
  if (event != LV_EVENT_RELEASED) {
    lv_obj_add_event_cb(object, [](lv_event_t*) { beepTouch(); }, LV_EVENT_RELEASED, nullptr);
  }
  return object;
}

void duration(lv_obj_t* field, long seconds) {
  if (seconds < 0) seconds = 0;
  if (seconds >= 3600) format(field, "%ld:%02ld:%02ld", seconds / 3600,
                              seconds / 60 % 60, seconds % 60);
  else format(field, "%02ld:%02ld", seconds / 60, seconds % 60);
}

int timerDigitsWidth(const lv_font_t* font, int count, char separator, int separators) {
  int widestDigit = 0;
  for (char digit = '0'; digit <= '9'; ++digit)
    widestDigit = max(widestDigit, static_cast<int>(lv_font_get_glyph_width(font, digit, 0)));
  return count * widestDigit + separators * lv_font_get_glyph_width(font, separator, 0);
}

void layoutStopwatch(const char* time, long seconds) {
  const auto* fractionFont = &lv_font_montserrat_28_compressed;
  auto* timeFont = &lv_font_montserrat_48;
  const int fractionWidth = timerDigitsWidth(fractionFont, 2, '.', 1);
  const int colons = seconds >= 3600 ? 2 : 1;
  const int digits = static_cast<int>(strlen(time)) - colons;
  int timeWidth = timerDigitsWidth(timeFont, digits, ':', colons);
  if (timeWidth + fractionWidth > contentWidth) {
    timeFont = &lv_font_montserrat_28_compressed;
    timeWidth = timerDigitsWidth(timeFont, digits, ':', colons);
  }

  constexpr int centerY = (contentTop + touchHeight + footerY) / 2;
  const int x = (width - timeWidth - fractionWidth) / 2;
  const int y = centerY - timeFont->line_height / 2;
  const int baseline = y + timeFont->line_height - timeFont->base_line;
  lv_obj_set_style_text_font(fields.stopwatch, timeFont, 0);
  lv_obj_set_size(fields.stopwatch, timeWidth, timeFont->line_height);
  position(fields.stopwatch, body, x, y);
  lv_obj_set_width(fields.stopwatchFraction, fractionWidth);
  position(fields.stopwatchFraction, body, x + timeWidth,
           baseline - fractionFont->line_height + fractionFont->base_line);
}

void updateStopwatch(uint32_t now) {
  if (!fields.stopwatch) return;
  const long hundredths = g_timer.swElapsedMs(now) / 10;
  const long previous = stopwatchRenderedHundredths;
  if (hundredths == previous) return;
  const long seconds = hundredths / 100;
  if (previous < 0 || seconds != previous / 100) {
    const auto oldWidth = strlen(lv_label_get_text(fields.stopwatch));
    duration(fields.stopwatch, seconds);
    const char* time = lv_label_get_text(fields.stopwatch);
    if (previous < 0 || oldWidth != strlen(time)) layoutStopwatch(time, seconds);
  }
  format(fields.stopwatchFraction, ".%02ld", hundredths % 100);
  stopwatchRenderedHundredths = hundredths;
  stopwatchPaintAt = now;
}

void fitLargeNumber(lv_obj_t* field) {
  if (!field) return;
  const char* value = lv_label_get_text(field);
  const auto* font = lv_txt_get_width(value, strlen(value), &lv_font_montserrat_48, 0, LV_TEXT_FLAG_NONE)
                         <= lv_obj_get_style_width(field, LV_PART_MAIN)
      ? &lv_font_montserrat_48 : &lv_font_montserrat_28_compressed;
  if (lv_obj_get_style_text_font(field, LV_PART_MAIN) != font)
    lv_obj_set_style_text_font(field, font, 0);
}
WeatherGlyph glyphForCode(int code) {
  if (code == 0) return WeatherGlyph::Sun;
  if (code == 1) return WeatherGlyph::MostlyClear;
  if (code == 2) return WeatherGlyph::PartlyCloudy;
  if (code == 3) return WeatherGlyph::MostlyCloudy;
  if (code == 45 || code == 48) return WeatherGlyph::Fog;
  if (code == 71) return WeatherGlyph::Flurries;
  if (code == 75) return WeatherGlyph::HeavySnow;
  if (code == 77) return WeatherGlyph::SnowGrains;
  if (code == 73 || code == 85 || code == 86) return WeatherGlyph::SnowShowers;
  if (code >= 51 && code <= 57) return WeatherGlyph::Drizzle;
  if (code == 61 || code == 63) return WeatherGlyph::Rain;
  if (code == 65) return WeatherGlyph::HeavyRain;
  if (code == 66 || code == 67) return WeatherGlyph::FreezingRain;
  if (code >= 80 && code <= 82) return WeatherGlyph::Rain;
  if (code >= 95 && code <= 99) return WeatherGlyph::Storm;
  return WeatherGlyph::None;
}

int forecastGlyphY() {
  return (dayHighY + uiFont(&lv_font_montserrat_16)->line_height + dayLowY - dayGlyphHeight) / 2;
}

const weather_icons::Icon* suppliedWeatherIcon(WeatherGlyph glyph) {
  using namespace weather_icons;
  switch (glyph) {
    case WeatherGlyph::Sun:          return moonWeather ? &clearNight : &clearDay;
    case WeatherGlyph::MostlyClear:  return moonWeather ? &mostlyClearNight : &mostlyClearDay;
    case WeatherGlyph::PartlyCloudy: return moonWeather ? &partlyCloudyNight : &partlyCloudyDay;
    case WeatherGlyph::MostlyCloudy: return moonWeather ? &mostlyCloudyNight : &mostlyCloudyDay;
    case WeatherGlyph::Fog:          return &fog;
    case WeatherGlyph::Drizzle:      return &drizzle;
    case WeatherGlyph::Rain:         return moonWeather ? &rainNight : &rainDay;
    case WeatherGlyph::FreezingRain: return &freezingRain;
    case WeatherGlyph::Flurries:     return &flurries;
    case WeatherGlyph::HeavyRain:    return &heavyRain;
    case WeatherGlyph::HeavySnow:    return &heavySnow;
    case WeatherGlyph::SnowGrains:  return &snowGrains;
    case WeatherGlyph::SnowShowers: return moonWeather ? &snowShowersNight : &snowShowersDay;
    case WeatherGlyph::Storm:        return moonWeather ? &stormNight : &stormDay;
    default:                        return nullptr;
  }
}

// Each sprite is an offline render at its final size. Short matches refer to
// the previous 256 indices, long matches to the previous 2048.
void drawWeatherSprite(lv_draw_ctx_t* draw, const lv_area_t& bounds, int side, uint16_t offset, bool dark) {
  static uint8_t indices[weather_icons::maxSide * weather_icons::maxSide];
  static uint16_t cachedOffset = UINT16_MAX;
  if (offset != cachedOffset) {
    const uint8_t* input = weather_icons::pixels + offset;
    auto* out = indices;
    while (out < indices + side * side) {
      const unsigned token = *input++;
      if (token < weather_icons::paletteSize) {
        *out++ = token;
        continue;
      }
      unsigned distance = 1u + *input++;
      unsigned count = 3u + token - weather_icons::paletteSize;
      if (token >= 248) {
        distance += (token - 248) * 256;
        count = 3u + *input++;
      }
      const uint8_t* match = out - distance;
      while (count--) *out++ = *match++;
    }
    cachedOffset = offset;
  }

  const int left = bounds.x1 + (lv_area_get_width(&bounds) - side) / 2;
  const int top = bounds.y1 + (lv_area_get_height(&bounds) - side) / 2;
  const auto& palette = weather_icons::palette[dark];
  lv_draw_img_dsc_t style;
  lv_draw_img_dsc_init(&style);
  const int firstRow = std::max(0, draw->clip_area->y1 - top);
  const int lastRow = std::min(side - 1, draw->clip_area->y2 - top);
  // The panel flushes in strips. Expand just the visible rows to RGB565 + alpha.
  constexpr int stripRows = 4;
  static_assert(LV_IMG_PX_SIZE_ALPHA_BYTE == sizeof(lv_color_t) + 1);
  uint8_t strip[weather_icons::maxSide * stripRows * LV_IMG_PX_SIZE_ALPHA_BYTE];
  for (int y = firstRow; y <= lastRow; y += stripRows) {
    const int rows = std::min(stripRows, lastRow - y + 1);
    const uint8_t* source = indices + y * side;
    uint8_t* dest = strip;
    for (int i = 0; i < rows * side; ++i) {
      const auto& rgba = palette[*source++];
      const auto color = lv_color_make(rgba[0], rgba[1], rgba[2]);
      memcpy(dest, &color.full, sizeof(color.full));
      dest[sizeof(color.full)] = rgba[3];
      dest += LV_IMG_PX_SIZE_ALPHA_BYTE;
    }
    lv_area_t area;
    lv_area_set(&area, left, top + y, left + side - 1, top + y + rows - 1);
    lv_area_t clip;
    const auto* originalClip = draw->clip_area;
    if (_lv_area_intersect(&clip, &area, originalClip)) {
      draw->clip_area = &clip;
      lv_draw_img_decoded(draw, &style, &area, strip, LV_IMG_CF_TRUE_COLOR_ALPHA);
      draw->clip_area = originalClip;
    }
  }
}

void drawWeatherGlyph(lv_event_t* event) {
  const auto glyph = *static_cast<WeatherGlyph*>(lv_event_get_user_data(event));
  if (const auto* icon = suppliedWeatherIcon(glyph)) {
    lv_area_t bounds;
    lv_obj_get_coords(lv_event_get_target(event), &bounds);
    const int height = lv_area_get_height(&bounds);
    if (height == dayGlyphHeight) drawWeatherSprite(lv_event_get_draw_ctx(event), bounds, 27, icon->forecast, moonWeather);
    else if (height == 35) drawWeatherSprite(lv_event_get_draw_ctx(event), bounds, 35, icon->overview, moonWeather);
    else drawWeatherSprite(lv_event_get_draw_ctx(event), bounds, 44, icon->home, moonWeather);
  }
}

void drawArtwork(lv_event_t* event) {
  lv_area_t bounds;
  lv_obj_get_coords(lv_event_get_target(event), &bounds);
  auto* draw = lv_event_get_draw_ctx(event);
  const auto shape = [&](int x, int y, int w, int h, int radius, Ink fill) {
    lv_draw_rect_dsc_t style;
    lv_draw_rect_dsc_init(&style);
    const bool background = fill == canvas || fill == selectedSurface || fill == activeNavigation;
    style.bg_color = background ? paint(fill, night && fill != activeNavigation) : lv_color_hex(iconRgb(fill));
    style.radius = radius;
    const lv_area_t area = {
      static_cast<lv_coord_t>(bounds.x1 + x), static_cast<lv_coord_t>(bounds.y1 + y),
      static_cast<lv_coord_t>(bounds.x1 + x + w - 1), static_cast<lv_coord_t>(bounds.y1 + y + h - 1)
    };
    lv_draw_rect(draw, &style, &area);
  };
  const auto stroke = [&](int x, int y, int u, int v, Ink fill, int thickness = 2, bool roundStart = true) {
    lv_draw_line_dsc_t style;
    lv_draw_line_dsc_init(&style);
    style.color = lv_color_hex(iconRgb(fill));
    style.width = thickness;
    style.round_start = roundStart;
    style.round_end = true;
    const lv_point_t start{static_cast<lv_coord_t>(bounds.x1 + x), static_cast<lv_coord_t>(bounds.y1 + y)};
    const lv_point_t end{static_cast<lv_coord_t>(bounds.x1 + u), static_cast<lv_coord_t>(bounds.y1 + v)};
    lv_draw_line(draw, &style, &start, &end);
  };
  const bool selected = lv_obj_get_style_text_color(lv_event_get_target(event), 0).full == pigment(onFill).full;
  const Ink primary = selected ? onFill : accent;
  const Ink inset = selected ? activeNavigation : selectedSurface;
  const Ink highlight = selected ? onFill : gold;
  const auto art = static_cast<Artwork>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
  switch (art) {
    case Artwork::House:
      shape(6, 11, 16, 13, 3, primary);
      stroke(3, 12, 14, 3, primary);
      stroke(14, 3, 25, 12, primary);
      shape(12, 16, 5, 8, 2, inset);
      break;
    case Artwork::Devices:
      shape(2, 4, 20, 15, 3, primary);
      shape(5, 7, 14, 9, 1, inset);
      shape(10, 18, 4, 4, 1, primary);
      shape(6, 22, 12, 2, 1, primary);
      shape(16, 10, 10, 16, 3, primary);
      shape(18, 12, 6, 9, 1, inset);
      shape(20, 22, 2, 2, 1, inset);
      break;
    case Artwork::SmartBulb: {
      lv_draw_arc_dsc_t line;
      lv_draw_arc_dsc_init(&line);
      line.color = lv_color_hex(iconRgb(primary));
      constexpr int bulbStroke = 3;
      line.width = bulbStroke;
      line.rounded = true;
      const lv_point_t bulb{lv_coord_t(bounds.x1 + 10), lv_coord_t(bounds.y1 + 13)};
      lv_draw_arc(draw, &line, &bulb, 8, 138, 42);
      stroke(5, 18, 7, 21, primary, bulbStroke);
      stroke(15, 18, 13, 21, primary, bulbStroke);
      stroke(7, 21, 13, 21, primary, bulbStroke);
      stroke(8, 26, 12, 26, primary, bulbStroke);
      const lv_point_t signal{lv_coord_t(bounds.x1 + 16), lv_coord_t(bounds.y1 + 12)};
      lv_draw_arc(draw, &line, &signal, 7, 270, 349);
      lv_draw_arc(draw, &line, &signal, 12, 260, 354);
      break;
    }
    case Artwork::Lamp:
      shape(6, 3, 16, 16, 8, gold);
      shape(11, 16, 6, 7, 2, amber);
      shape(12, 23, 4, 2, 1, amber);
      stroke(2, 11, 4, 11, gold);
      stroke(24, 11, 26, 11, gold);
      break;
    case Artwork::Plant:
      stroke(14, 9, 14, 20, green);
      shape(4, 8, 10, 6, 4, green);
      shape(14, 4, 10, 7, 4, primary);
      shape(7, 17, 14, 8, 2, amber);
      break;
    case Artwork::Fish: {
      lv_draw_rect_dsc_t tail;
      lv_draw_rect_dsc_init(&tail);
      tail.bg_color = lv_color_hex(iconRgb(blue));
      const lv_point_t points[] = {
        {static_cast<lv_coord_t>(bounds.x1 + 4), static_cast<lv_coord_t>(bounds.y1 + 8)},
        {static_cast<lv_coord_t>(bounds.x1 + 12), static_cast<lv_coord_t>(bounds.y1 + 14)},
        {static_cast<lv_coord_t>(bounds.x1 + 4), static_cast<lv_coord_t>(bounds.y1 + 20)}
      };
      lv_draw_triangle(draw, &tail, points);
      shape(7, 7, 17, 14, 7, blue);
      shape(18, 11, 3, 3, 2, onFill);
      break;
    }
    case Artwork::Plug:
      shape(6, 9, 16, 12, 5, primary);
      stroke(10, 4, 10, 11, primary);
      stroke(18, 4, 18, 11, primary);
      stroke(14, 20, 14, 25, primary);
      break;
    case Artwork::Printer:
      shape(4, 3, 20, 3, 1, primary);
      shape(4, 4, 3, 19, 1, primary);
      shape(21, 4, 3, 19, 1, primary);
      stroke(7, 10, 21, 10, primary);
      shape(11, 8, 7, 6, 2, primary);
      shape(13, 14, 3, 2, 1, gold);
      shape(11, 17, 7, 3, 1, gold);
      shape(7, 20, 14, 2, 1, amber);
      shape(2, 22, 24, 4, 2, primary);
      shape(19, 23, 5, 2, 1, inset);
      break;
    case Artwork::Layers:
      shape(4, 6, 20, 4, 2, primary);
      shape(4, 12, 20, 4, 2, primary);
      shape(4, 18, 20, 4, 2, gold);
      break;
    case Artwork::Ambient: {
      lv_draw_img_dsc_t style;
      lv_draw_img_dsc_init(&style);
      style.recolor = lv_color_hex(night ? 0x68D990 : 0x187440);
      style.recolor_opa = LV_OPA_COVER;
      lv_draw_img(draw, &style, &bounds, &leafClock);
      break;
    }
    case Artwork::Work:
      shape(3, 5, 22, 15, 3, primary);
      shape(6, 8, 16, 9, 1, inset);
      stroke(14, 20, 14, 24, primary);
      stroke(9, 24, 19, 24, primary);
      break;
    case Artwork::Clock: {
      lv_draw_arc_dsc_t ring;
      lv_draw_arc_dsc_init(&ring);
      ring.width = 2;
      ring.color = lv_color_hex(iconRgb(highlight));
      const lv_point_t center{static_cast<lv_coord_t>(bounds.x1 + 14), static_cast<lv_coord_t>(bounds.y1 + 14)};
      lv_draw_arc(draw, &ring, &center, 10, 0, 360);
      stroke(14, 10, 14, 14, highlight);
      stroke(14, 14, 18, 14, highlight);
      break;
    }
    case Artwork::Forecast:
    case Artwork::Weather:
      drawWeatherSprite(draw, bounds, 28, night ? weather_icons::headerNight : weather_icons::headerDay, night);
      break;
    case Artwork::Purifier:
      shape(6, 2, 16, 24, 4, primary);
      shape(8, 4, 12, 20, 3, canvas);
      shape(12, 7, 4, 4, 2, green);
      stroke(10, 15, 18, 15, primary, 1);
      stroke(10, 18, 18, 18, primary, 1);
      stroke(10, 21, 18, 21, primary, 1);
      break;
    case Artwork::PrintDetails:
      shape(4, 3, 16, 22, 3, green);
      shape(6, 5, 12, 18, 1, canvas);
      stroke(8, 8, 15, 8, green);
      stroke(8, 12, 13, 12, green);
      stroke(8, 16, 11, 16, green);
      stroke(21, 20, 25, 24, amber, 3);
      shape(13, 12, 11, 11, 6, amber);
      shape(15, 14, 7, 7, 4, canvas);
      break;
    case Artwork::Medicine:
      stroke(7, 21, 21, 7, primary, 10);
      stroke(14, 14, 21, 7, greenPressed, 10, false);
      stroke(18, 10, 21, 7, primary);
      break;
    case Artwork::Walk:
      shape(14, 2, 6, 6, 3, green);
      stroke(16, 10, 13, 17, primary, 3);
      stroke(16, 10, 9, 10, green, 3);
      stroke(9, 10, 6, 15, green, 3);
      stroke(16, 10, 19, 14, green, 3);
      stroke(19, 14, 23, 14, green, 3);
      stroke(13, 17, 8, 24, primary, 3);
      stroke(13, 17, 19, 19, primary, 3);
      stroke(19, 19, 20, 25, primary, 3);
      break;
    case Artwork::Water:
      shape(5, 11, 18, 15, 8, blue);
      stroke(14, 3, 7, 15, blue);
      stroke(14, 3, 21, 15, blue);
      shape(10, 10, 8, 10, 3, blue);
      stroke(9, 17, 10, 21, inset);
      break;
    case Artwork::Sleep: {
      // Draw the crescent with two arcs so it also works on a black AOD.
      lv_draw_arc_dsc_t arc;
      lv_draw_arc_dsc_init(&arc);
      arc.width = 2;
      arc.color = lv_color_hex(iconRgb(highlight));
      const lv_point_t a{lv_coord_t(bounds.x1+14), lv_coord_t(bounds.y1+14)};
      const lv_point_t b{lv_coord_t(bounds.x1+20), lv_coord_t(bounds.y1+8)};
      lv_draw_arc(draw, &arc, &a, 11, 22, 248);
      lv_draw_arc(draw, &arc, &b, 11, 68, 202);
      stroke(18, 4, 18, 10, highlight);
      stroke(15, 7, 21, 7, highlight);
    }
      break;
  }
}

lv_obj_t* illustrate(lv_obj_t* parent, int x, int y, Artwork art, Ink ink = accent) {
  auto* image = box(parent, x, y, 28, 28, surface);
  lv_obj_set_style_bg_opa(image, LV_OPA_TRANSP, 0);
  textColor(image, ink);
  lv_obj_add_event_cb(image, drawArtwork, LV_EVENT_DRAW_MAIN,
                      reinterpret_cast<void*>(static_cast<uintptr_t>(art)));
  return image;
}

void symbolLabel(lv_obj_t* parent, int x, int y, int w, const lv_font_t* font, ColoredIcon icon) {
  auto* symbol = label(parent, icon.symbol, x, y, w, font, icon.rgb, LV_TEXT_ALIGN_CENTER);
  textColor(symbol, lv_color_hex(iconRgb(icon.rgb)));
}

void iconLabel(lv_obj_t* parent, int x, int y, ColoredIcon icon) {
  const auto* font = &lv_font_montserrat_20;
  symbolLabel(parent, x, y + (28 - font->line_height) / 2, 28, font, icon);
}

void pageIcon(lv_obj_t* parent, Page page, int x, int y, bool selected = false) {
  constexpr Artwork icons[] = {Artwork::House, Artwork::Devices, Artwork::Printer, Artwork::Work, Artwork::Clock};
  const Ink ink = selected ? onFill : accent;
  if (page == Settings) iconLabel(parent, x, y, {LV_SYMBOL_SETTINGS, ink});
  else illustrate(parent, x, y, icons[page], ink);
}

void buildTabBar() {
  constexpr int tabWidth = width / tabCount;
  constexpr int iconSize = 28;
  auto* bar = box(body, 0, bodyTop, width, tabBarHeight, canvas);
  lv_obj_align(bar, LV_ALIGN_BOTTOM_MID, 0, 0);
  for (int i = 0; i < tabCount; ++i) {
    const Page page = mainTabs[i];
    auto* tab = box(bar, i * tabWidth, 0, tabWidth, tabBarHeight, canvas);
    lv_obj_add_flag(tab, LV_OBJ_FLAG_CLICKABLE);
    color(tab, selectedSurface, LV_STATE_PRESSED);
    const bool selected = page == active;
    if (selected) {
      constexpr int w = 44, h = 34;
      auto* selection = box(tab, (tabWidth - w) / 2, (tabBarHeight - h) / 2, w, h, activeNavigation, 11);
      color(selection, lv_color_hex(night ? 0x795534 : 0x326749));
    }
    constexpr int iconX = (tabWidth - iconSize) / 2, iconY = (tabBarHeight - iconSize) / 2;
    if (page == Lights) illustrate(tab, iconX, iconY, Artwork::SmartBulb, selected ? onFill : accent);
    else if (page == Settings) {
      // The gear comes from Montserrat even when the label uses the Vietnamese fallback.
      // Align the glyph to the same baseline in both languages.
      const auto& symbolFont = lv_font_montserrat_20;
      const auto* labelFont = uiFont(&symbolFont);
      const int baselineOffset = (labelFont->line_height - labelFont->base_line) -
                                 (symbolFont.line_height - symbolFont.base_line);
      pageIcon(tab, page, iconX, iconY - baselineOffset, selected);
    } else pageIcon(tab, page, iconX, iconY, selected);
#ifdef DESKBUDDY_GOFA
    if (page == Home) {
      bind(tab, LV_EVENT_SHORT_CLICKED, OpenPage, page);
      bind(tab, LV_EVENT_LONG_PRESSED, OpenView, static_cast<int>(View::Gofa));
    } else
#endif
    bind(tab, LV_EVENT_CLICKED, OpenPage, page);
    box(tab, 0, 0, tabWidth, 1, raised);
  }
}

void viewIcon(lv_obj_t* parent, View icon, int x, int y) {
  switch (icon) {
    case View::Music: iconLabel(parent, x, y, {LV_SYMBOL_AUDIO, accent}); break;
    case View::Weather: case View::ForecastModelSettings: illustrate(parent, x, y, Artwork::Weather); break;
    case View::Purifier: illustrate(parent, x, y, Artwork::Purifier); break;
    case View::Terrarium: illustrate(parent, x, y, Artwork::Plant); break;
    case View::FishTank: illustrate(parent, x, y, Artwork::Fish); break;
    case View::Hourly: case View::Daily: illustrate(parent, x, y, Artwork::Forecast); break;
    case View::Bulb: case View::BulbPresets: case View::BulbTimer:
      illustrate(parent, x, y, Artwork::Lamp); break;
    case View::Plug: illustrate(parent, x, y, Artwork::Plug); break;
    case View::PrintDetails:
      illustrate(parent, x, y, Artwork::PrintDetails); break;
    case View::WorkReminders: iconLabel(parent, x, y, bellIcon); break;
    case View::Medicine: illustrate(parent, x, y, Artwork::Medicine); break;
    case View::Display: iconLabel(parent, x, y, soundIcon); break;
    case View::Wifi: iconLabel(parent, x, y, wifiIcon); break;
    case View::Update: iconLabel(parent, x, y, updateIcon); break;
    case View::Awake: iconLabel(parent, x, y, awakeIcon); break;
    case View::Schedule: illustrate(parent,x,y,Artwork::Clock); break;
    case View::Aod: illustrate(parent, x, y, Artwork::Ambient); break;
    case View::AodContent: iconLabel(parent,x,y,{LV_SYMBOL_LIST, accent}); break;
    case View::SleepSettings: illustrate(parent, x, y, Artwork::Sleep); break;
    case View::Language: iconLabel(parent, x, y, languageIcon); break;
    default: pageIcon(parent, active, x, y); break;
  }
}

void alignButtonText(lv_obj_t* object, const char* title, int w) {
  auto* name = lv_obj_get_child(object, 0);
  const int labelWidth = w - rowTextInset - 4;
  lv_label_set_long_mode(name, LV_LABEL_LONG_SCROLL_CIRCULAR);
  lv_obj_set_width(name, labelWidth);
  lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_LEFT, 0);
  lv_obj_align(name, LV_ALIGN_LEFT_MID, rowTextInset, 0);
  put(name, title);
}

lv_obj_t* viewButton(const char* title, int x, int y, int w, int h, View target,
                     Ink fill = surface, ColoredIcon icon = {}) {
  return button(body, title, x, y, w, h, OpenView, static_cast<int>(target), fill, icon);
}

void viewRow(const char* title, int x, int y, int w, int h, View target, ColoredIcon icon) {
  auto* row = viewButton("", x, y, w, h, target);
  iconLabel(row, rowIconInset, (h - 28) / 2, icon);
  alignButtonText(row, title, w);
}

void viewRow(const char* title, int x, int y, int w, int h, View target, Artwork art) {
  auto* row = viewButton("", x, y, w, h, target);
  illustrate(row, rowIconInset, (h - 28) / 2, art);
  alignButtonText(row, title, w);
}

void viewTab(const char* title, int x, int w, View target) {
  viewButton(title, x, contentTop, w, touchHeight, target, view == target ? activeNavigation : surface);
}

void header(const char* title) {
  constexpr int titleX = 42, controlX = 232, controlWidth = 80;
  constexpr int extraX = 138, extraWidth = 90;
  static const char* lastTitle = nullptr;
  static Page lastPage = PageCount;
  static View lastTarget = View::Main, lastIcon = View::Main;
  static UiLanguage lastLanguage = UiLanguage::English;
  static bool lastForecastMode = false, lastNight = false;
  const bool weatherDetail = view == View::Hourly || view == View::Daily;
  const bool backToClock = active == Timer && isTimerTab(view);
  const View target = view == View::AodContent ? View::Aod :
                      (view == View::Aod || view == View::Awake || view == View::Schedule) ? View::SleepSettings :
                      weatherDetail ? View::Weather :
                      view == View::BulbTimer ? bulbTimerReturn : View::Main;
  const View icon = view == View::Daily ? View::Hourly : view;
  const bool forecastMode = view == View::Hourly;
  if (lastTitle && lastNight == night && strcmp(lastTitle, title) == 0 && lastForecastMode == forecastMode &&
      lastPage == active && lastTarget == target && lastIcon == icon && lastLanguage == uiLanguage) return;
  lastNight = night;
  lastTitle = title;
  lastForecastMode = forecastMode;
  lastPage = active;
  lastTarget = target;
  lastIcon = icon;
  lastLanguage = uiLanguage;
  lv_obj_clean(headerPanel);
  forecastHeaderButton = nullptr;
  viewIcon(headerPanel, icon, margin + 1, 13);
  const int titleWidth = forecastMode ? extraX - titleX - 4 : controlX - titleX - margin;
  const lv_font_t* titleFont = &lv_font_montserrat_20;
  int titleY = 17;
  if (vietnamese()) {
    const auto* visibleTitle = tr(title);
    for (const auto* size : {&lv_font_montserrat_20, &lv_font_montserrat_16, &lv_font_montserrat_14}) {
      titleFont = size;
      if (lv_txt_get_width(visibleTitle, strlen(visibleTitle), uiFont(size), 0, LV_TEXT_FLAG_NONE) <= titleWidth) break;
    }
    titleY = margin + (touchHeight - uiFont(titleFont)->line_height) / 2;
  }
  label(headerPanel, title, titleX, titleY, titleWidth, titleFont);
  const int destination = backToClock ? static_cast<int>(Home) : static_cast<int>(target);
  auto* navigation = button(headerPanel, "Back", controlX, margin, controlWidth, touchHeight,
                            backToClock ? OpenPage : OpenView, destination, surface, backIcon);
  if (vietnamese()) {
    auto* caption = lv_obj_get_child(navigation, 0);
    lv_obj_set_style_text_font(caption, &desk_font_vi_14, 0);
    lv_obj_set_height(caption, desk_font_vi_14.line_height);
  }
  if (forecastMode) {
    forecastHeaderButton = button(headerPanel, TempCelsius, extraX, margin, extraWidth, touchHeight,
                                  ForecastMode, 0, amber);
    auto* modeLabel = lv_obj_get_child(forecastHeaderButton, 0);
    const auto* font = uiFont(&lv_font_montserrat_14);
    lv_obj_set_style_text_font(modeLabel, font, 0);
    lv_obj_set_height(modeLabel, font->line_height);
  }
}

lv_obj_t* forecastSummaryCard(const char* title, int x, int y, View target) {
  auto* card = viewButton(title, x, y, weatherTabWidth, height - margin - y, target);
  auto* heading = lv_obj_get_child(card, 0);
  lv_obj_align(heading, LV_ALIGN_TOP_LEFT, 8, 4);
  lv_obj_set_width(heading, weatherTabWidth - 34);
  lv_obj_set_style_text_align(heading, LV_TEXT_ALIGN_LEFT, 0);
  symbolLabel(card, weatherTabWidth - 23, 6, 15, &lv_font_montserrat_12, {LV_SYMBOL_RIGHT, accent});
  box(card, margin, 24, weatherTabWidth - 2 * margin, 1, raised);
  return card;
}

void buildWeatherOverview() {
  header("Weather");
  constexpr int currentHeight = 51, metricsHeight = 38;
  constexpr int metricsY = contentTop + currentHeight + 6;
  constexpr int forecastY = metricsY + metricsHeight + 6;
  auto* current = box(body, margin, contentTop, contentWidth, currentHeight, surface, cardRadius);
  fields.weatherArt = box(current, 7, 8, 44, 35, surface);
  lv_obj_set_style_bg_opa(fields.weatherArt, LV_OPA_TRANSP, 0);
  lv_obj_add_event_cb(fields.weatherArt, drawWeatherGlyph, LV_EVENT_DRAW_MAIN, &homeGlyph);
  fields.temp = label(current, "--", 54, 8, 94, &lv_font_montserrat_28_compressed);
  box(current, 150, 8, 1, currentHeight - 16, raised);
  fields.weather = label(current, "Weather offline", 160, 5, 136, &lv_font_montserrat_14);
  fields.location = label(current, "Location --", 160, 26, 136, &lv_font_montserrat_12, muted);
  lv_obj_set_style_text_font(fields.location, &desk_font_vi_12, 0);
  lv_obj_set_style_text_line_space(fields.location, -3, 0);
  lv_label_set_long_mode(fields.location, LV_LABEL_LONG_SCROLL_CIRCULAR);

  auto* metrics = box(body, margin, metricsY, contentWidth, metricsHeight, surface, cardRadius);
  constexpr int metricEdges[] = {0, 72, 160, 232, contentWidth};
  constexpr const char* names[] = {"Feels like", "Rain chance", "Humidity", "Wind"};
  constexpr Ink inks[] = {amber, blue, blue, text};
  for (int i = 0; i < 4; ++i) {
    const int x = metricEdges[i];
    const int metricWidth = metricEdges[i + 1] - x;
    if (i > 0) box(metrics, x, 7, 1, metricsHeight - 14, raised);
    label(metrics, names[i], x + 2, 3, metricWidth - 4, &lv_font_montserrat_12, muted, LV_TEXT_ALIGN_CENTER);
    fields.weatherValue[i] = label(metrics, "--", x + 2, 18, metricWidth - 4,
                                   &lv_font_montserrat_14, inks[i], LV_TEXT_ALIGN_CENTER);
  }
  auto* hourly = forecastSummaryCard("24 hours", margin, forecastY, View::Hourly);
  auto* daily = forecastSummaryCard("7 days", margin + weatherTabWidth + margin, forecastY, View::Daily);
  constexpr int columnWidth = weatherTabWidth / overviewColumns;
  for (int i = 0; i < overviewColumns; ++i) {
    const int x = (weatherTabWidth - overviewColumns * columnWidth) / 2 + i * columnWidth;
    auto& column = fields.overviewHourly[i];
    column.heading = label(hourly, "--", x, 26, columnWidth, &lv_font_montserrat_12, muted, LV_TEXT_ALIGN_CENTER);
    column.top = label(hourly, "--", x, 41, columnWidth, &lv_font_montserrat_12, amber, LV_TEXT_ALIGN_CENTER);
    column.bottom = label(hourly, "--", x, vietnamese() ? 54 : 56, columnWidth, &lv_font_montserrat_12, blue, LV_TEXT_ALIGN_CENTER);
    fields.day[i] = label(daily, "--", x, 26, columnWidth, &lv_font_montserrat_12, muted, LV_TEXT_ALIGN_CENTER);
    fields.dayGlyph[i] = box(daily, x + (columnWidth - dayGlyphWidth) / 2, 41, dayGlyphWidth, dayGlyphHeight, surface);
    lv_obj_set_style_bg_opa(fields.dayGlyph[i], LV_OPA_TRANSP, 0);
    lv_obj_add_event_cb(fields.dayGlyph[i], drawWeatherGlyph, LV_EVENT_DRAW_MAIN, &dayGlyphs[i]);
  }
}

void buildPurifier() {
  header("Purifier");
  constexpr int pmHeight = footerY - margin - contentTop;
  auto* pm = box(body, margin, contentTop, contentWidth, pmHeight, selectedSurface, cardRadius);
  fields.purifierName = label(pm, purifierData.name, 10, 12, contentWidth - 20, &lv_font_montserrat_16);
  label(pm, "Indoor PM2.5", 10, 44, 135, &lv_font_montserrat_14, muted);
  fields.purifierPm = label(pm, "--", 10, 65, 74, &lv_font_montserrat_28_compressed);
  label(pm, "ug/m3", 75, 79, 55, &lv_font_montserrat_14);
  fields.purifierStatus = button(pm, "", 148, 53, 146, touchHeight, NetAction, AirPurifier, surface);
  lv_obj_t** values[] = {&fields.purifierTemp, &fields.purifierHumidity, &fields.purifierFilter};
  const char* names[] = {"Room temp", "Humidity", "Filter left"};
  for (int i = 0; i < 3; ++i) {
    auto* metric = box(body, margin + i * 104, footerY, 96, actionHeight, surface, cardRadius);
    label(metric, names[i], 8, 5, 82, &lv_font_montserrat_12, muted);
    *values[i] = label(metric, "--", 8, 23, 82, &lv_font_montserrat_20);
  }
}

bool musicFresh() {
  return music.fresh(millis());
}

void paintMusic() {
  const bool fresh = musicFresh();
  if (fields.musicBadge) {
    hidden(fields.musicBadge, !fresh);
    const char* title = *music.title ? music.title : tr(music.playing ? "Now playing" : "Paused");
    putRaw(lv_obj_get_child(fields.musicBadge, 0), fresh ? title : "");
    putRaw(lv_obj_get_child(fields.musicBadge, 1), music.playing ? LV_SYMBOL_AUDIO : LV_SYMBOL_PAUSE);
  }
  if (!fields.track) return;
  if (!music.session) {
    view = View::Main;
    rebuild = true;
    return;
  }
  putRaw(fields.track, *music.title ? music.title : tr("Nest Mini"));
  const char* subtitle = !music.playing ? tr("Paused") : *music.artist ? music.artist : tr("Now playing");
  putRaw(fields.artist, fresh ? subtitle : tr("Reconnecting..."));
  auto* symbol = lv_obj_get_child(fields.playPause, 0);
  putRaw(symbol, music.playing ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
  enabled(fields.playPause, fresh && (!music.playing || music.canPause));
  enabled(fields.previousTrack, fresh && music.previous);
  enabled(fields.nextTrack, fresh && music.next);
  enabled(fields.quieter, fresh && music.volume > 0);
  enabled(fields.louder, fresh && music.volume >= 0 && music.volume < 100);
  if (music.volume >= 0) format(fields.volume, "%d%%", music.volume);
  else putRaw(fields.volume, "--");
}

void buildMusic() {
  header("Nest Mini");
  fields.track = label(body, "", margin, 60, contentWidth, &desk_font_vi_20, text, LV_TEXT_ALIGN_CENTER);
  fields.artist = label(body, "", margin, 88, contentWidth, &desk_font_vi_14, muted, LV_TEXT_ALIGN_CENTER);
  auto control = [](const char* symbol, int x, int y, int w, MusicAction action, Ink fill) {
    auto* b = button(body, symbol, x, y, w, touchHeight, MusicControl, static_cast<int>(action), fill);
    auto* l = lv_obj_get_child(b, 0);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_20, 0);
    lv_obj_set_height(l, lv_font_montserrat_20.line_height);
    return b;
  };
  fields.previousTrack = control(LV_SYMBOL_PREV, 28, 120, 76, MusicAction::Previous, surface);
  fields.playPause = control(LV_SYMBOL_PLAY, 114, 120, 92, MusicAction::Pause, activeNavigation);
  fields.nextTrack = control(LV_SYMBOL_NEXT, 216, 120, 76, MusicAction::Next, surface);
  fields.quieter = control(LV_SYMBOL_MINUS, 28, 180, 64, MusicAction::Quieter, surface);
  fields.louder = control(LV_SYMBOL_PLUS, 228, 180, 64, MusicAction::Louder, surface);
  label(body, "Volume", 98, 178, 124, &lv_font_montserrat_12, muted, LV_TEXT_ALIGN_CENTER);
  fields.volume = label(body, "", 98, 196, 124, &lv_font_montserrat_20, text, LV_TEXT_ALIGN_CENTER);
  paintMusic();
}

void buildHome() {
  if (view == View::Music) {
    buildMusic();
    return;
  }
  if (view == View::Weather) {
    buildWeatherOverview();
    return;
  }
  if (view == View::Hourly || view == View::Daily) {
    const bool hourly = view == View::Hourly;
    header("Forecast");
    viewTab("24 hours", margin, weatherTabWidth, View::Hourly);
    viewTab("7 days", margin + weatherTabWidth + margin, weatherTabWidth, View::Daily);
    auto* chart = box(body, margin, weatherContentTop, contentWidth, weatherContentHeight, surface, cardRadius);
    if (hourly) {
      for (int i = 0; i < 8; ++i) {
        const int x = hourColumnWidth * i;
        fields.hourValue[i] = label(chart, "--", x, 8, hourColumnWidth,
                                    &lv_font_montserrat_14, text, LV_TEXT_ALIGN_CENTER);
        fields.bar[i] = box(chart, x + (hourColumnWidth - 16) / 2, HourBarBottom - 2, 16, 2, amber, 3);
        fields.hour[i] = label(chart, "--", x, HourBarBottom + 3, hourColumnWidth,
                               &lv_font_montserrat_14, muted, LV_TEXT_ALIGN_CENTER);
      }
      fields.forecastTitle = forecastHeaderButton;
    } else {
      constexpr int dayInset = (contentWidth - 7 * dayColumnWidth) / 2;
      constexpr int dayGlyphInset = (dayColumnWidth - dayGlyphWidth) / 2;
      for (int i = 0; i < 7; ++i) {
        const int x = dayInset + dayColumnWidth * i;
        fields.day[i] = label(chart, "--", x, 9, dayColumnWidth, &lv_font_montserrat_14, muted, LV_TEXT_ALIGN_CENTER);
        fields.dayHigh[i] = label(chart, "--", x, dayHighY, dayColumnWidth,
                                  &lv_font_montserrat_16, amber, LV_TEXT_ALIGN_CENTER);
        fields.dayGlyph[i] = box(chart, x + dayGlyphInset,
                                 forecastGlyphY(), dayGlyphWidth, dayGlyphHeight, surface);
        lv_obj_set_style_bg_opa(fields.dayGlyph[i], LV_OPA_TRANSP, 0);
        lv_obj_add_event_cb(fields.dayGlyph[i], drawWeatherGlyph, LV_EVENT_DRAW_MAIN, &dayGlyphs[i]);
        fields.dayLow[i] = label(chart, "--", x, dayLowY, dayColumnWidth,
                                 &lv_font_montserrat_16, muted, LV_TEXT_ALIGN_CENTER);
      }
    }
    return;
  }

  constexpr int cardWidth = (contentWidth - margin) / 2;
  constexpr int rightX = margin + cardWidth + margin;
  constexpr int cardHeight = height - contentTop - margin;
  constexpr int innerWidth = cardWidth - 2 * margin;
  auto* timeCard = box(body, margin, contentTop, cardWidth, cardHeight, surface, cardRadius);
  lv_obj_add_flag(timeCard, LV_OBJ_FLAG_CLICKABLE);
  buttonColors(timeCard, surface);
  bind(timeCard, LV_EVENT_CLICKED, OpenPage, Timer);
  auto* climate = box(body, rightX, contentTop, cardWidth, cardHeight, surface, cardRadius);
  lv_obj_add_flag(climate, LV_OBJ_FLAG_CLICKABLE);
  buttonColors(climate, surface);
  bind(climate, LV_EVENT_CLICKED, OpenView, static_cast<int>(View::Weather));

  constexpr int badgeWidth = cardWidth - 10, titleX = 28;
  fields.musicBadge = button(timeCard, "", 5, 6, badgeWidth, touchHeight, OpenView,
                            static_cast<int>(View::Music), selectedSurface);
  auto* title = lv_obj_get_child(fields.musicBadge, 0);
  lv_obj_set_style_text_font(title, &desk_font_vi_14, 0);
  lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_LEFT, 0);
  lv_obj_set_size(title, badgeWidth - titleX - 6, desk_font_vi_14.line_height);
  lv_obj_align(title, LV_ALIGN_LEFT_MID, titleX, 0);
  symbolLabel(fields.musicBadge, 5, (touchHeight - uiFont(&lv_font_montserrat_14)->line_height) / 2,
              19, &lv_font_montserrat_14, {LV_SYMBOL_AUDIO, accent});
  paintMusic();
  fields.clock = label(timeCard, "--:--", 2, 58, cardWidth - 4, &lv_font_montserrat_48, text, LV_TEXT_ALIGN_CENTER);
  constexpr int captionY = 111, footerY = 137, footerHeight = 28;
  fields.date = label(timeCard, "Syncing time", 4, captionY, cardWidth - 8, &lv_font_montserrat_20, muted, LV_TEXT_ALIGN_CENTER);
  fields.lunar = label(timeCard, "", 4, footerY + (footerHeight - uiFont(&lv_font_montserrat_16)->line_height) / 2,
                       cardWidth - 8, &lv_font_montserrat_16, muted, LV_TEXT_ALIGN_CENTER);
  constexpr int glyphWidth = 56, glyphHeight = 44;
  fields.weatherArt = box(climate, (cardWidth - glyphWidth) / 2, 13, glyphWidth, glyphHeight, surface);
  lv_obj_set_style_bg_opa(fields.weatherArt, LV_OPA_TRANSP, 0);
  lv_obj_add_event_cb(fields.weatherArt, drawWeatherGlyph, LV_EVENT_DRAW_MAIN, &homeGlyph);
  fields.temp = label(climate, "--", margin, 58, innerWidth, &lv_font_montserrat_48, text, LV_TEXT_ALIGN_CENTER);
  fields.weather = label(climate, "Weather offline", 4, captionY, cardWidth - 8, &lv_font_montserrat_20, muted,
                         LV_TEXT_ALIGN_CENTER);
  fields.airPill = box(climate, margin, footerY, innerWidth, footerHeight, raised, 6);
  fields.air = label(fields.airPill, "AQI --", 0, 0, innerWidth - 4, &lv_font_montserrat_20, text, LV_TEXT_ALIGN_CENTER);
  lv_obj_center(fields.air);
}

lv_obj_t* timeButton(lv_obj_t* parent, int x, int y, int w, int h, Control action, int slot,
                     const lv_font_t* font) {
  auto* time = lv_obj_get_child(button(parent, "--:--", x, y, w, h, action, slot, surface), 0);
  lv_obj_set_style_text_font(time, font, 0);
  lv_obj_set_height(time, font->line_height);
  return time;
}

void buildTimer() {
  if (view == View::Presets) {
    header("Add time");
    fields.countdown = label(body, "--:--", margin, 62, contentWidth, &lv_font_montserrat_28_compressed,
                             text, LV_TEXT_ALIGN_CENTER);
    constexpr struct { const char* label; int seconds; } presets[] = {
      {"+10 seconds", 10}, {"+1 minute", 60}, {"+5 minutes", 300}, {"+10 minutes", 600}
    };
    int i = 0;
    for (const auto& preset : presets) {
      button(body, preset.label, margin + 156 * (i % 2), 120 + (rowHeight + margin) * (i / 2),
             148, rowHeight, CountdownPreset, preset.seconds);
      ++i;
    }
    return;
  }
  header("Timer");
  constexpr View modes[] = {View::Main, View::Stopwatch, View::Alarms};
  const char* names[] = {"Timer", "Stopwatch", "Alarms"};
  for (int i = 0; i < 3; ++i) {
    viewTab(names[i], margin + 104 * i, 96, modes[i]);
  }
  if (view == View::Alarms) {
    for (int i = 0; i < 2; ++i) {
      const int y = 116 + 58 * i;
      label(body, i == 0 ? "Alarm 1" : "Alarm 2", 12, y + 15, 79,
            vietnamese() ? &lv_font_montserrat_14 : &lv_font_montserrat_16);
      fields.alarm[i] = timeButton(body, 94, y, 126, 50, AlarmTime, i, &lv_font_montserrat_28_compressed);
      fields.alarmToggle[i] = button(body, "Off", 228, y, 84, 50, AlarmToggle, i, surface);
    }
  } else if (view == View::Stopwatch) {
    fields.stopwatch = label(body, "00:00", margin, 114, contentWidth, &lv_font_montserrat_48,
                             text, LV_TEXT_ALIGN_RIGHT);
    fields.stopwatchFraction = label(body, "", margin, 114, contentWidth, &lv_font_montserrat_28_compressed,
                                    text, LV_TEXT_ALIGN_LEFT);
    lv_label_set_long_mode(fields.stopwatch, LV_LABEL_LONG_CLIP);
    lv_label_set_long_mode(fields.stopwatchFraction, LV_LABEL_LONG_CLIP);
    button(body, "Reset", margin, footerY, 148, actionHeight, StopwatchClear, 0, danger, {LV_SYMBOL_REFRESH, onFill});
    fields.swButton = button(body, "Start", 164, footerY, 148, actionHeight, StopwatchToggle, 0, green);
  } else {
    fields.countdown = label(body, "--:--", margin, 114, contentWidth, &lv_font_montserrat_48,
                             text, LV_TEXT_ALIGN_CENTER);
    viewButton("Time", margin, footerY, 94, actionHeight, View::Presets, surface, {LV_SYMBOL_PLUS, green});
    fields.cdState = label(body, "", margin, 163, contentWidth, &lv_font_montserrat_14, muted, LV_TEXT_ALIGN_CENTER);
    fields.cdClear = button(body, "Cancel", 110, footerY, 96, actionHeight, CountdownClear, 0, danger);
    fields.cdButton = button(body, "Start", 214, footerY, 98, actionHeight, CountdownToggle, 0, green);
  }
}

void deviceButton(Device device, int x, int y, int w, int h) {
  const auto& tile = deviceTiles[device];
  auto* buttonTile = button(body, "", x, y, w, h, NetAction, device, surface, {}, LV_EVENT_SHORT_CLICKED);
  bind(buttonTile, LV_EVENT_LONG_PRESSED, OpenView, static_cast<int>(tile.options));
  fields.device[device] = buttonTile;
  fields.lightStatus[device] = label(buttonTile, "Offline", 10, h - 22, w - 48, &lv_font_montserrat_14, muted);
  const bool purifier = device == AirPurifier;
  auto* title = label(buttonTile, purifier ? purifierData.name : tile.title, 10, 5, w - 48, &lv_font_montserrat_16);
  if (purifier) fields.purifierName = title;
  illustrate(buttonTile, w - 36, (h - 28) / 2, tile.icon);
}

void updateBulbTimer() {
  if (!fields.bulbTimerStatus) return;
  const int reported = bulbData.countdownSeconds;
  const bool pending = tuyaPending & 1;
  const bool available = bulbData.ok && reported >= 0;
  const int remaining = available ? max(0, reported - static_cast<int>((millis() - bulbData.sampledMs) / 1000)) : 0;

  const bool checkingExpiry = available && reported > 0 && remaining == 0;
  if (pending) put(fields.bulbTimerStatus, "Waiting for bulb...");
  else if (!bulbData.ok) put(fields.bulbTimerStatus, "Bulb offline");
  else if (!available) put(fields.bulbTimerStatus, "Timer unavailable");
  else if (remaining > 0 && bulbData.on) format(fields.bulbTimerStatus, "Off in %d s", remaining);
  else if (remaining > 0) format(fields.bulbTimerStatus, "Timer active: %d s", remaining);
  else if (checkingExpiry) put(fields.bulbTimerStatus, "Checking bulb...");
  else put(fields.bulbTimerStatus, bulbData.on ? "Turn off after" : "Bulb is off");

  for (auto* delay : fields.bulbDelay) enabled(delay, available && !pending && !checkingExpiry && bulbData.on);
  enabled(fields.bulbCancelTimer, available && !pending && remaining > 0);
}

void buildLights() {
  if (view == View::Purifier) {
    buildPurifier();
    return;
  }
  if (view == View::Terrarium || view == View::FishTank) {
    const Device device = view == View::Terrarium ? Terrarium : FishTank;
    header(deviceTiles[device].title);
    auto* card = box(body, margin, contentTop, contentWidth, 112, surface, cardRadius);
    label(card, "LAN connection", 12, 24, contentWidth - 24, &lv_font_montserrat_14, muted);
    fields.switchConnection = label(card, "Offline", 12, 49, contentWidth - 24,
                                    vietnamese() ? &lv_font_montserrat_20 : &lv_font_montserrat_28_compressed);
    fields.device[device] = button(body, "Offline", margin, footerY, contentWidth, actionHeight, NetAction, device);
    fields.lightStatus[device] = lv_obj_get_child(fields.device[device], 0);
    return;
  }
  if (view == View::BulbTimer) {
    header("Bulb off timer");
    fields.bulbTimerStatus = label(body, "", margin, 54, contentWidth, &lv_font_montserrat_20,
                                  text, LV_TEXT_ALIGN_CENTER);
    constexpr int delayWidth = (contentWidth - margin) / 2;
    for (int i = 0; i < bulbOffDelayCount; ++i) {
      auto* delay = button(body, "", margin + (i % 2) * (delayWidth + margin),
                           84 + (i / 2) * (touchHeight + margin), delayWidth, touchHeight,
                           BulbOffDelay, BulbOffDelays[i], surface);
      fields.bulbDelay[i] = delay;
      format(lv_obj_get_child(delay, 0), "%d s", BulbOffDelays[i]);
    }
    fields.bulbCancelTimer = button(body, "Cancel timer", margin, height - margin - touchHeight, contentWidth,
                                   touchHeight, BulbOffDelay, 0, danger);
    return;
  }
  if (view == View::Bulb || view == View::BulbPresets) {
    const bool presets = view == View::BulbPresets;
    header(presets ? "Bulb presets" : "Bedroom options");
    if (presets) {
      const char* names[] = {"Warm", "Cool", "Red", "Green", "Blue"};
      constexpr Ink colors[] = {warmWhite, coolWhite, danger, green, blue};
      for (int i = 0; i < 5; ++i) {
        const bool whiteTone = i < 2;
        const int columns = whiteTone ? 2 : 3;
        const int w = (contentWidth - (columns - 1) * margin) / columns;
        const int column = whiteTone ? i : i - 2;
        fields.lightPreset[i] = button(body, names[i], margin + column * (w + margin),
                                       whiteTone ? contentTop : contentTop + 60, w, rowHeight,
                                       LightPreset, i, colors[i]);
      }
    } else {
      fields.brightnessValue = label(body, "Brightness --", 12, 61, 296);
      fields.bright = slider(body, 25, 91, 270, 0, 50, Brightness);
      bind(fields.bright, LV_EVENT_VALUE_CHANGED, Brightness, 0);
      label(body, "White tone", 12, 119, 296);
      fields.tempSlider = slider(body, 25, 149, 270, 0, 50, Temperature);
    }
    viewButton(presets ? "Adjust" : "Presets", margin, footerY, 96, actionHeight,
               presets ? View::Bulb : View::BulbPresets, surface,
               {presets ? LV_SYMBOL_LEFT : LV_SYMBOL_RIGHT, green});
    viewButton("Off timer", 112, footerY, 96, actionHeight, View::BulbTimer, surface);
    fields.device[Bedroom] = button(body, "Offline", 216, footerY, 96, actionHeight, NetAction, Bedroom);
    fields.lightStatus[Bedroom] = lv_obj_get_child(fields.device[Bedroom], 0);
    const auto* font = uiFont(&lv_font_montserrat_14);
    lv_obj_set_style_text_font(fields.lightStatus[Bedroom], font, 0);
    lv_obj_set_height(fields.lightStatus[Bedroom], font->line_height);
    return;
  }
  if (view == View::Plug) {
    header("Printer plug");
    auto* card = box(body, margin, contentTop, contentWidth, footerY - margin - contentTop, surface, cardRadius);
    fields.plugReason = label(card, "", 10, 6, 284, &lv_font_montserrat_20);
    fields.plugTemps = label(card, "", 10, 37, 284);
    fields.power = label(card, "", 10, 60, 284, &lv_font_montserrat_14, muted);
    wrappedLabel(card, "Idle, heaters off, both at 40°C or below.", 10, 80, 284, &lv_font_montserrat_12, muted);
    fields.device[PrinterPlug] = button(body, "Offline", margin, footerY, contentWidth, actionHeight, NetAction, PrinterPlug);
    fields.lightStatus[PrinterPlug] = lv_obj_get_child(fields.device[PrinterPlug], 0);
    return;
  }
  constexpr int tileWidth = (contentWidth - margin) / 2;
  constexpr int tileTop = 76, tileStep = (footerY - tileTop) / 2;
  label(body, vietnamese() ? "Chạm để bật/tắt  " LV_SYMBOL_BULLET "  Giữ để tùy chỉnh" :
                            "Tap to switch  " LV_SYMBOL_BULLET "  Hold for options", margin, 54, contentWidth,
        &lv_font_montserrat_12, muted);
  for (int i = 0; i < AirPurifier; ++i) {
    deviceButton(static_cast<Device>(i), margin + (tileWidth + margin) * (i % 2), tileTop + tileStep * (i / 2),
                 tileWidth, actionHeight);
  }
  deviceButton(AirPurifier, margin, footerY, contentWidth, actionHeight);
}

void buildPrinter() {
  if (view == View::PrintDetails) {
    header("Print details");
    constexpr int inset = 10;
    constexpr int column = 158;
    constexpr int textWidth = contentWidth - 2 * inset;
    constexpr int detailsTop = bodyTop + margin;
    auto* details = box(body, margin, detailsTop, contentWidth, footerY - detailsTop - 4, surface, cardRadius);
    const auto* metricFont = &lv_font_montserrat_14;
    fields.file = wrappedLabel(details, "", inset, 5, textWidth, &desk_font_vi_14);
    lv_obj_set_height(fields.file, 36);
    box(details, inset, 41, textWidth, 1, raised);
    fields.printTime = label(details, "", inset, 46, 140, metricFont);
    fields.printPower = label(details, "", column, 46, 136, metricFont);
    fields.head = label(details, "", inset, 64, 140, metricFont);
    fields.bed = label(details, "", column, 64, 136, metricFont);
    fields.fan = label(details, "", inset, 82, 140, metricFont);
    fields.z = label(details, "", column, 82, 136, metricFont);
    fields.printFilament = label(details, "", inset, 100, 140, metricFont);
    fields.printFinish = label(details, "", column, 100, 136, metricFont);
    fields.cancelButton = button(body, "Cancel print", margin, footerY, contentWidth, actionHeight,
                                 PrinterCancel, 0, danger);
    return;
  }
  fields.printerState = label(body, "Offline", 12, 62, 152, &lv_font_montserrat_20);
  lv_label_set_long_mode(fields.printerState, LV_LABEL_LONG_WRAP);
  lv_obj_set_height(fields.printerState, 2 * uiFont(&lv_font_montserrat_20)->line_height);
  fields.printProgress = label(body, "--", 172, 56, 140, &lv_font_montserrat_48, text, LV_TEXT_ALIGN_RIGHT);
  lv_label_set_long_mode(fields.printProgress, LV_LABEL_LONG_CLIP);
  const auto* metricFont = &lv_font_montserrat_14;
  const int artworkY = printerMetricsCenter - 14;
  illustrate(body, margin, artworkY, Artwork::Layers);
  fields.layer = wrappedLabel(body, "", 42, artworkY, layerTextWidth, metricFont);
  fields.printLeftIcon = illustrate(body, 167, artworkY, Artwork::Clock);
  fields.printLeft = wrappedLabel(body, "", width - margin - timeLeftTextWidth, artworkY,
                                    timeLeftTextWidth, metricFont);
  lv_obj_set_style_text_align(fields.printLeft, LV_TEXT_ALIGN_RIGHT, 0);
  fields.progressBar = lv_bar_create(body);
  auto* bar = fields.progressBar;
  lv_obj_remove_style_all(bar);
  position(bar, body, margin, 146);
  lv_obj_set_size(bar, contentWidth, 12);
  color(bar, raised);
  color(bar, green, LV_PART_INDICATOR);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_MAIN);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
  lv_bar_set_range(bar, 0, 1000);
  fields.printMessage = label(body, "", 12, 161, 296, &desk_font_vi_14, muted);
  viewRow("Details", margin, footerY, 148, actionHeight, View::PrintDetails, Artwork::PrintDetails);
  fields.pauseButton = button(body, "Pause", 164, footerY, 148, actionHeight, PrinterToggle, 0, green);
  fields.resumeButton = button(body, "Resume", 164, footerY, 148, actionHeight, PrinterToggle, 1, green);
}

bool printerFresh() {
  return printerSampleFresh(printerData, millis());
}

void updateSoundButton(lv_obj_t* control) {
  const bool on = soundEnabled();
  buttonColors(control, on ? selectedSurface : surface);
  char caption[32];
  snprintf(caption, sizeof(caption), tr("Sound %u%%"), soundVolume());
  iconCaption(control, on ? caption : "Mute", on ? soundIcon : ColoredIcon{LV_SYMBOL_MUTE, purple});
}

void showBrightness(lv_obj_t* field) {
  format(field, "Brightness %d%%", displayBrightness);
}

void updateSettingsWifi() {
  if (backlightSleeping || active != Settings || view != View::Wifi) return;
  const bool validTime = clockReady();
  if (!wifiViewDirty && wifiClockReady == validTime) return;
  wifiViewDirty = false;
  wifiClockReady = validTime;
  putParagraph(fields.status, wifiStatus);
  putParagraph(fields.wifi, ssid, strcmp(ssid, "Offline") == 0 && strcmp(ip, "--") == 0);
  format(fields.ip, "IP: %s", ip);
  const bool setupActive = *setupPassword;
  if (setupActive) format(fields.wifiDetail, "Setup key: %s", setupPassword);
  else put(fields.wifiDetail, validTime ? "Time ready" : WaitingForTime);
  if (fields.wifiSetupButton) {
    caption(fields.wifiSetupButton, setupActive ? "Cancel setup" : "Wi-Fi setup");
    buttonColors(fields.wifiSetupButton, setupActive ? danger : green);
  }
}

void updateSettingsOtaUrl() {
  char address[48] = "Web OTA: connect to Wi-Fi";
  if (strcmp(ip, "--") != 0) snprintf(address, sizeof(address), "Web OTA: http://%s/update", ip);
  putParagraph(fields.otaUrl, address);
}

void updateSettingsUpdateStatus() {
  if (fields.webUpdateButton) {
    caption(fields.webUpdateButton, webOtaState == WebOtaState::Closed ? "Open web OTA" : "Close web OTA");
    enabled(fields.webUpdateButton, webOtaState != WebOtaState::Receiving);
  }
  {
    char username[16], password[11], version[24];
    char text[112];
    if (sscanf(updateStatus, "Username: %15s Password: %10s", username, password) == 2) {
      snprintf(text, sizeof(text), tr("Username: %s / Password: %s (5 min)"), username, password);
      putParagraph(fields.status, text, false);
      return;
    }
    if (sscanf(updateStatus, "%23s", version) == 1 && strstr(updateStatus, " available") &&
        version[0] == 'v' && version[1] >= '0' && version[1] <= '9') {
      snprintf(text, sizeof(text), tr("%s available"), version);
      putParagraph(fields.status, text, false);
      return;
    }
#ifdef DESKBUDDY_WOKWI
    if (sscanf(updateStatus, "Latest: %23s", version) == 1) {
      const auto length = strlen(version);
      if (length && version[length - 1] == '.') version[length - 1] = '\0';
      const auto* message = strstr(updateStatus, "Rebuild Wokwi") ? "Latest: %s. Rebuild Wokwi to update." :
                                                                    "Latest: %s. No newer release.";
      snprintf(text, sizeof(text), tr(message), version);
      putParagraph(fields.status, text, false);
      return;
    }
#endif
  }
#ifdef DESKBUDDY_WOKWI
  putParagraph(fields.status, *updateStatus ? updateStatus : "Rebuild and restart Wokwi to install.");
#else
  putParagraph(fields.status, updateStatus);
#endif
}

const char* themeCaption() {
  return displayTheme == ThemeMode::Auto ? "Theme Auto" :
         displayTheme == ThemeMode::Day ? "Day Mode" : "Night Mode";
}

struct PrintEstimate {
  float elapsed, remaining;
  bool validElapsed, validRemaining;
};

PrintEstimate printEstimate(const PrinterData& printer, bool hasJob, bool printing, uint32_t sampleCheckedAt) {
  const float progress = printer.progress >= 0 ? printer.progress : printer.fileProgress;
  const float elapsed = printer.printDuration > 0 || printer.totalDuration < 0 ?
                        printer.printDuration : printer.totalDuration;
  constexpr float maxDuration = 31536000;
  const bool validElapsed = hasJob && isfinite(elapsed) && elapsed >= 0 && elapsed < maxDuration;
  float remaining = validElapsed ? printer.estTime - elapsed : -1;
  if (validElapsed && (!isfinite(remaining) || remaining <= 0) && elapsed > 0 &&
      progress >= 0.02f && progress < 1.0f) {
    remaining = elapsed * (1.0f / progress - 1.0f);
  }
  if (printing && remaining > 0) {
    const uint32_t sampleAge = (sampleCheckedAt - printer.updatedMs) / 1000;
    remaining -= sampleAge;
  }
  const bool validRemaining = isfinite(remaining) && remaining > 0 && remaining < maxDuration;
  return {elapsed, remaining, validElapsed, validRemaining};
}

// AOD uses a single overlay. Keep the underlying tab and its draft, but
// suppress its scrolling labels and foreground network visits until wake.
struct Ambient {
  aod::Digits digits;
  aod::Face face = aod::Clock;
  bool preview = false;
  uint32_t started = 0, lastUpdate = 0, refreshIn = 0;
  bool trackingPrint = false, printOffline = false;
  uint32_t lastPrintAt = 0;
  long workMinute = -1, nextCountdown = 0;
  int water = -1;
  bool pausedWork = false;

  // The work clock need not line up with the wall clock. Compare the displayed
  // values after workTick1s, including pauses and the daily water reset.
  void checkWork() {
    if (!digits.layer || !aod::settings.shows(aod::Work)) return;
    if (face == aod::Work) {
      if (!g_work.running || g_work.paused != pausedWork ||
          g_work.sitSec / 60 != workMinute || g_work.waterGlasses != water) refreshIn = 0;
    } else if (g_work.running && (face == aod::Clock || face == aod::Music)) refreshIn = 0;
  }

  void printerChanged(const PrinterData& p, uint32_t now) {
    const bool wasTracked = trackingPrint;
    if (p.issue == PrinterIssue::PowerOff || p.issue == PrinterIssue::NotConfigured) {
      trackingPrint = false;
    } else if (printerSampleFresh(p, now)) {
      trackingPrint = p.jobActive && p.klippyReady && !p.error;
      if (trackingPrint) lastPrintAt = p.updatedMs;
    }
    if (digits.layer && face != aod::Countdown && aod::settings.shows(aod::Print) &&
        (wasTracked || trackingPrint) && (wasTracked != trackingPrint ||
         p.updatedMs != printerData.updatedMs || p.ok != printerData.ok || p.issue != printerData.issue))
      refreshIn = 0;
  }

  time_t minute = -1;
  lv_obj_t *date, *first, *second, *detail, *progress, *weather;
  WeatherGlyph glyph = WeatherGlyph::None;

  lv_obj_t* line(int x, int y, int w, uint32_t rgb, lv_text_align_t align = LV_TEXT_ALIGN_LEFT,
                 const lv_font_t* font = &desk_font_vi_16) {
    auto* item = label(digits.layer, "", x, y, w, font, text, align);
    lv_label_set_long_mode(item, LV_LABEL_LONG_CLIP);
    textColor(item, lv_color_hex(rgb));
    return item;
  }

  void layout(aod::Face next) {
    auto* layer = digits.layer;
    lv_obj_clean(layer);
    face = next;
    minute = -1;
    constexpr uint32_t apricot = 0xFFB773;
    constexpr uint32_t accents[] = {apricot,0xAFDBB0,0x90CAFE,0xFF6868,0xC7B4EF};
    constexpr uint32_t white = 0xF6EEE2, gray = 0xC5C2BB;
    const auto tint = accents[face];
    digits.accent = lv_color_hex(tint);
    lv_obj_invalidate(layer);
    if (face == aod::Countdown) {
      illustrate(layer, 20, 12, Artwork::Clock);
      put(line(53, 17, 160, tint), "Countdown");
      date = line(209, 17, 85, white, LV_TEXT_ALIGN_RIGHT);
      first = line(8, 165, 304, apricot, LV_TEXT_ALIGN_CENTER);
    } else {
      date = line(5, 16, 310, tint, LV_TEXT_ALIGN_CENTER, &desk_font_vi_20);
      if (face == aod::Clock) {
        // Use the same pixel axis as the clock, even when one side contains a narrow 1.
        constexpr int axis = aod::Digits::colonX;
        weather = box(layer, axis - 114, 168, 35, 35, shadow);
        lv_obj_set_style_bg_opa(weather, LV_OPA_TRANSP, 0);
        lv_obj_add_event_cb(weather, drawWeatherGlyph, LV_EVENT_DRAW_MAIN, &glyph);
        first = line(axis - 74, 173, 72, white, LV_TEXT_ALIGN_LEFT, &desk_font_vi_20);
        color(box(layer, axis - 1, 175, 3, 23, shadow), lv_color_hex(0x474641));
        const int moonX = axis + (vietnamese() ? 25 : 6);
        illustrate(layer, moonX, 171, Artwork::Sleep);
        second = line(moonX + 33, 176, width - moonX - 35, gray);
      } else if (face == aod::Print && printOffline) {
        illustrate(layer, 22, 173, Artwork::Printer);
        first = line(59, 163, 254, apricot);
        put(line(59, 193, 254, gray, LV_TEXT_ALIGN_LEFT, &desk_font_vi_14), "Print status unknown");
      } else if (face == aod::Music) {
        put(line(27, 176, 36, tint, LV_TEXT_ALIGN_LEFT, &desk_font_vi_20), LV_SYMBOL_AUDIO);
        first = line(66, 163, 236, apricot, LV_TEXT_ALIGN_LEFT, &desk_font_vi_20);
        second = line(66, 195, 236, white);
      } else {
        const bool work = face == aod::Work;
        illustrate(layer, 22, 161, work ? Artwork::Work : Artwork::Printer);
        first = line(54, 166, 112, tint);
        second = line(165, 166, 134, white, LV_TEXT_ALIGN_RIGHT, &desk_font_vi_14);
        if (work) {
          put(line(28, 198, 24, tint), LV_SYMBOL_TINT);
          put(line(54, 198, 133, gray), "Drinking water");
          detail = line(190, 198, 109, white, LV_TEXT_ALIGN_RIGHT);
        } else detail = line(241, 196, 58, tint, LV_TEXT_ALIGN_RIGHT);
      }
    }
    if ((face == aod::Print && !printOffline) || face == aod::Countdown) {
      const int w = face == aod::Print ? 212 : 268;
      color(box(layer, 26, 204, w, 5, shadow, 2), lv_color_hex(0x292C2B));
      progress = box(layer, 26, 204, 0, 5, shadow, 2);
      color(progress, digits.accent);
    }
  }

  void refresh(uint32_t now, bool force = false) {
    if (!digits.layer) return;
    if (!force && now - lastUpdate < refreshIn &&
        (face != aod::Countdown || (g_timer.cdRunning && g_timer.cdLeftSec > nextCountdown))) return;
    lastUpdate = now;
    const auto& p = printerData;
    const bool live = printerSampleFresh(p, now) && p.klippyReady && p.jobActive && !p.error;
    const auto next = aod::settings.choose(g_timer.cdRunning, live || trackingPrint,
                                           g_work.running, music.playing && music.fresh(now));
    const bool offline = next == aod::Print && !live;
    const bool changed = force || next != face || offline != printOffline;
    if (changed) {
      printOffline = offline;
      layout(next);
    }
    // The main loop signals minute changes (including NTP corrections).
    // New samples and freshness deadlines wake a stationary clock earlier.
    refreshIn = 60000;
    const auto wall = time(nullptr);
    if (minute != wall / 60) {
      minute = wall / 60;
      tm local{};
      const bool valid = wall >= ClockValidSince && localtime_r(&wall, &local);
      if (face == aod::Countdown) {
        if (valid) format(date, "%02d:%02d", local.tm_hour, local.tm_min);
        else put(date, "--:--");
      } else {
        digits.update(valid ? local.tm_hour : -1, valid ? local.tm_min : -1);
        if (valid) {
          static const char* const names[] = {"Chủ nhật","Thứ Hai","Thứ Ba","Thứ Tư","Thứ Năm","Thứ Sáu","Thứ Bảy"};
          format(date, localized("%s, %02d/%02d","%s, %d tháng %d"),
                 vietnamese() ? names[local.tm_wday] : tr(weekdays[local.tm_wday]), local.tm_mday, local.tm_mon+1);
        } else put(date, WaitingForTime);
      }
      if (face == aod::Clock) {
        const bool dark = !valid || nightWeatherAt(local.tm_hour);
        if (moonWeather != dark) {
          moonWeather = dark;
          lv_obj_invalidate(weather);
          renderedHomeMinute = -1;
        }
        const auto lunar = valid ? vietnameseLunarDate(local) : LunarDate{};
        if (lunar.day) format(second, localized("Lunar %02u/%02u%s", "ÂL %02u/%02u%s"),
            lunar.day, lunar.month, lunar.leap ? localized(" L", " N") : "");
        else put(second, "--");
      }
    }
    if (face == aod::Clock) {
      const bool valid = weatherFresh(weatherData, now, AmbientWeatherFreshMs) && isfinite(weatherData.temp);
      if (valid) refreshIn = std::min(refreshIn, AmbientWeatherFreshMs - (now-weatherData.updatedMs));
      if (valid) format(first, "%.0f%s", weatherData.temp, Celsius);
      else put(first, "--");
      const auto icon = valid ? glyphForCode(weatherData.code) : WeatherGlyph::None;
      if (glyph != icon) { glyph = icon; lv_obj_invalidate(weather); }
    } else if (face == aod::Countdown) {
      const long left = g_timer.cdLeftSec, total = max(1L, g_timer.cdTotalSec);
      const long shown = left >= 3600 ? (left + 59) / 60 : left;
      // Change at the next displayed minute, including the switch to 59:59.
      nextCountdown = left > 3600 ? (shown - 1) * 60 : left - 1;
      digits.update(shown / 60, shown % 60);
      if (left >= 3600) format(first, localized("Hours : minutes  /  %ld min","Giờ : phút  /  %ld phút"), total / 60);
      else if (total % 60) format(first, localized("Timer %ld min %ld s","Hẹn giờ %ld phút %ld giây"), total / 60, total % 60);
      else format(first, localized("Timer %ld min","Hẹn giờ %ld phút"), total / 60);
      lv_obj_set_width(progress, 268 * left / total);
    } else if (face == aod::Music) {
      refreshIn = MusicFreshMs - (now-music.sampledAt);
      putRaw(first, *music.title ? music.title : tr("Music"));
      putRaw(second, *music.artist ? music.artist : "Nest Mini");
    } else if (face == aod::Work) {
      if (changed || pausedWork != g_work.paused) {
        pausedWork = g_work.paused;
        put(first, pausedWork ? "Paused" : "Work");
      }
      if (changed || workMinute != g_work.sitSec / 60) {
        workMinute = g_work.sitSec / 60;
        format(second, localized("%ld h %02ld min", "%ld giờ %02ld phút"), workMinute / 60, workMinute % 60);
      }
      if (changed || water != g_work.waterGlasses) {
        water = g_work.waterGlasses;
        format(detail, "Water %d/%d", water, WORK_WATER_GOAL);
      }
    } else if (printOffline) {
      const uint32_t age = now-lastPrintAt;
      if (age < PrinterFreshMs) refreshIn = PrinterFreshMs-age;
      put(first, age < PrinterFreshMs ? "Reconnecting..." : "Printer offline");
    } else {
      refreshIn = std::min(refreshIn, PrinterFreshMs - (now-p.updatedMs));
      const bool paused = !strcmp(p.state, "paused");
      put(first, paused ? "Paused" : "Printing");
      const auto job = printEstimate(p, true, !paused, now);
      if (job.validRemaining && !paused) {
        // Advance the rounded ETA only at its own minute boundary or expiry.
        const uint32_t seconds = uint32_t(ceilf(job.remaining));
        const uint32_t etaChange = ((seconds - 1) % 60 + 1) * 1000 - (now - p.updatedMs) % 1000;
        refreshIn = std::min(refreshIn, etaChange);
        const long minutes = (seconds + 59) / 60;
        format(second, localized("%ld h %02ld min left", "Còn %ld giờ %02ld phút"), minutes / 60, minutes % 60);
      } else put(second, "--");
      const float pct = p.progress >= 0 ? p.progress : p.fileProgress;
      const bool valid = isfinite(pct) && pct >= 0;
      if (valid) format(detail, "%.0f%%", std::min(1.f,pct)*100);
      else put(detail, "--");
      lv_obj_set_width(progress, valid ? lroundf(std::min(1.f,pct)*212) : 0);
    }
  }

  void start(bool test) {
    preview = test;
    started = millis();
    hidden(body, true);
    digits.layer = box(lv_layer_top(), 0, 0, width, height, shadow);
    color(digits.layer, lv_color_black());
    lv_obj_add_event_cb(digits.layer, aod::Digits::draw, LV_EVENT_DRAW_MAIN, &digits);
    refresh(started, true);
    panelBacklight(aod::settings.brightness, true);
  }

  void close() {
    if (!digits.layer) return;
    lv_obj_del(digits.layer);
    digits.layer = nullptr;
    hidden(body, false);
  }
} ambient;

void clearPrinterConfirmation();
void startAmbient(bool preview) {
  backlightSleeping = true;
  backlightOffAt = millis();
  clearPrinterConfirmation();
  plugConfirmation = PlugOffState::Blocked;
  if (aod::settings.duration) ambient.start(preview);
  else panelBacklight(0);
}

void closeAmbient() { ambient.close(); }

int sleepDraft[2], sleepField;
const char* const aodTimes[] = {"Off","1 min","5 min","15 min","Always"};
const char* const aodContent[] = {"3D Printer","Work","Countdown","Music"};

lv_obj_t* smallCaption(lv_obj_t* button, int y = 0) {
  auto* item = lv_obj_get_child(button, 0);
  const auto* font = uiFont(&lv_font_montserrat_14);
  lv_obj_set_style_text_font(item, font, 0);
  lv_obj_set_height(item, font->line_height);
  if (y) lv_obj_align(item, LV_ALIGN_TOP_MID, 0, y);
  return item;
}

void switchMark(lv_obj_t* parent, int x, int y, bool on) {
  box(parent, x, y, 34, 18, on ? green : raised, 9);
  box(parent, x + (on ? 18 : 3), y + 3, 12, 12, on ? canvas : muted, 6);
}

void sleepSettings() {
  auto& pref = aod::settings;
  const int awake = uiAwakeSeconds();
  if (view == View::SleepSettings) {
    header("Sleep mode");
    auto* hold = viewButton("Keep screen on", 8, 60, 148, 56, View::Awake, surface, awakeIcon);
    smallCaption(hold, 6);
    auto* duration = label(hold, "Awake Always", 2, 28, 144, &lv_font_montserrat_16, accent, LV_TEXT_ALIGN_CENTER);
    if (awake) format(duration, "%d s", awake);
    auto* aodButton = viewButton("Screen saver", 164, 60, 148, 56, View::Aod);
    illustrate(aodButton, 4, 1, Artwork::Ambient);
    lv_obj_set_width(smallCaption(aodButton, 6), 115);
    lv_obj_align(lv_obj_get_child(aodButton, 0), LV_ALIGN_TOP_LEFT, 29, 6);
    auto* info = label(aodButton, "AOD paused", 2, 28, 144, &lv_font_montserrat_16, accent, LV_TEXT_ALIGN_CENTER);
    if (awake || !pref.duration) format(info, "AOD " LV_SYMBOL_BULLET " %s", tr(aodTimes[pref.duration]));
    auto* schedule = box(body, 8, 124, 304, 52, surface, cardRadius);
    auto* edit = button(schedule, "Sleep schedule", 0, 0, 211, 52, OpenView, int(View::Schedule));
    illustrate(edit, 9, 12, Artwork::Clock);
    auto* title = lv_obj_get_child(edit, 0);
    lv_obj_set_width(title, 145);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 43, 5);
    const int start = nightSleepSettings.startMinute, end = nightSleepSettings.endMinute;
    format(label(edit, "", 43, 28, 145, &lv_font_montserrat_14, muted),
           "%02d:%02d - %02d:%02d", start/60, start%60, end/60, end%60);
    label(edit, LV_SYMBOL_RIGHT, 187, 18, 18, &lv_font_montserrat_14, muted);
    box(schedule, 211, 10, 1, 32, raised);
    const bool on = nightSleepSettings.enabled;
    auto* toggle = button(schedule, on ? "On" : "Off", 212, 0, 92, 52, SleepToggle);
    auto* state = smallCaption(toggle);
    lv_obj_set_width(state, 45);
    lv_obj_align(state, LV_ALIGN_LEFT_MID, 3, 0);
    switchMark(toggle, 48, 17, on);
    smallCaption(button(body, "Test deep sleep", 8, footerY, 148, 48, SleepOptions, 0, surface, {LV_SYMBOL_REFRESH, purple}));
    smallCaption(button(body, "Deep sleep now", 164, footerY, 148, 48, SleepOptions, 1, surface, {LV_SYMBOL_POWER, accent}));
  } else if (view == View::Awake) {
    header("Keep screen on");
    for (int i = 0; i < AwakeModeCount; ++i) {
      const bool always = !AwakeSeconds[i];
      auto* key = button(body, "Awake Always", 8 + (i%2)*156, 60 + (i/2)*58, always ? 304 : 148,
                         always ? 56 : 50, AwakeMode, i, awakeMode == i ? activeNavigation : surface);
      if (always) {
        lv_obj_align(lv_obj_get_child(key, 0), LV_ALIGN_TOP_MID, 0, 6);
        auto* note = label(key, "Skip AOD", 2, 31, 300, &lv_font_montserrat_12, muted, LV_TEXT_ALIGN_CENTER);
        lv_obj_remove_local_style_prop(note, LV_STYLE_TEXT_COLOR, 0);
      } else format(lv_obj_get_child(key, 0), "%d s", AwakeSeconds[i]);
    }
  } else if (view == View::Schedule) {
    header("Sleep schedule");
    for (int i = 0; i < 2; ++i) {
      auto* key = button(body, i ? "Sleep end" : "Sleep start", 8+i*156, 60, 148, 54,
                         SleepTime, i, sleepField == i ? activeNavigation : surface);
      smallCaption(key, 4);
      auto* value = label(key, "", 0, 23, 148, &lv_font_montserrat_20, text, LV_TEXT_ALIGN_CENTER);
      lv_obj_remove_local_style_prop(value, LV_STYLE_TEXT_COLOR, 0);
      format(value, "%02d:%02d", sleepDraft[i]/60, sleepDraft[i]%60);
    }
    const char* steps[] = {"-1 h","+1 h","-5 m","+5 m"};
    for (int i = 0; i < 4; ++i) smallCaption(button(body, steps[i], 8+78*i, 121, 70, 48, SleepTime, i+2));
    viewButton("Cancel", 8, footerY, 148, 48, View::SleepSettings);
    const bool valid = sleepDraft[0] != sleepDraft[1];
    enabled(button(body, valid ? "Save" : "Same time", 164, footerY, 148, 48, SleepTime, 6, green), valid);
  } else if (view == View::Aod) {
    header("Screen saver");
    label(body, "AOD duration", 12, 55, 165);
    auto* note = label(body, "Awake Always", 173, 58, 135, &lv_font_montserrat_12, muted, LV_TEXT_ALIGN_RIGHT);
    if (awake) format(note, "After %d s", awake);
    constexpr int widths[] = {44,58,58,66,58};
    int x = 8;
    for (int i = 0; i < 5; ++i) {
      smallCaption(button(body, aodTimes[i], x, 80, widths[i], 44, AodDuration, i,
                          i == pref.duration ? activeNavigation : surface));
      x += widths[i] + 5;
    }
    const bool on = pref.duration != 0;
    label(body, "AOD brightness", 12, 129, 220, &lv_font_montserrat_16, on ? text : muted);
    fields.brightnessValue = label(body, "", 235, 129, 73, &lv_font_montserrat_16, on ? accent : muted, LV_TEXT_ALIGN_RIGHT);
    format(fields.brightnessValue, "%d%%", pref.brightness);
    auto* level = slider(body, 25, 157, 270, 5, pref.brightness, AodLevel, LV_EVENT_VALUE_CHANGED);
    lv_obj_add_event_cb(level, [](lv_event_t* e) {
      lv_slider_set_value(lv_event_get_target(e), brightnessPosition(aod::settings.brightness), LV_ANIM_OFF);
      persistUserState();
    }, LV_EVENT_RELEASED, nullptr);
    enabled(level, on);
    enabled(viewButton("Content", 8, footerY, 148, 48, View::AodContent, surface, {LV_SYMBOL_LIST, accent}), on);
    enabled(button(body, "Preview", 164, footerY, 148, 48, AodPreview, 0, green, {LV_SYMBOL_EYE_OPEN, onFill}), on);
  } else {
    header("AOD content");
    constexpr Artwork icons[] = {Artwork::Printer,Artwork::Work,Artwork::Clock};
    for (int i = 0; i < 4; ++i) {
      auto* key = button(body, aodContent[i], 8+i%2*156, 61+i/2*73, 148, 65, AodToggle, i);
      auto* title = smallCaption(key);
      lv_obj_set_width(title, 105);
      lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_LEFT, 0);
      lv_obj_align(title, LV_ALIGN_TOP_LEFT, 10, 10);
      if (i < 3) illustrate(key, 112, 5, icons[i]);
      else iconLabel(key, 112, 5, {LV_SYMBOL_AUDIO, purple});
      const bool on = pref.shows(aod::Face(i+1));
      label(key, on ? "On" : "Off", 10, 38, 85, &lv_font_montserrat_14, on ? green : muted);
      switchMark(key, 104, 38, on);
    }
    label(body, "Clock when idle", 8, 210, 304, &lv_font_montserrat_14, muted, LV_TEXT_ALIGN_CENTER);
  }
}

void settingsTile(int column, int row, View target, const char* title, const char* detail) {
  constexpr int tileWidth = (contentWidth - margin) / 2;
  auto* tile = viewButton(title, margin + column * (tileWidth + margin),
                          contentTop + row * (rowHeight + margin), tileWidth, rowHeight, target);
  auto* name = lv_obj_get_child(tile, 0);
  lv_obj_set_width(name, tileWidth - 44);
  lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_LEFT, 0);
  lv_obj_align(name, LV_ALIGN_TOP_LEFT, 10, 5);
  viewIcon(tile, target, tileWidth - 34, 0);
  label(tile, detail, 10, 29, tileWidth - 20, &lv_font_montserrat_12, muted);
}

void buildSettings() {
  if (view == View::Display) {
    header("Personalize");
    fields.brightnessValue = label(body, "", 12, 63, 296);
    showBrightness(fields.brightnessValue);
    auto* brightness = slider(body, 25, 103, 270, 10, displayBrightness, Backlight, LV_EVENT_VALUE_CHANGED);
    lv_obj_add_event_cb(brightness, [](lv_event_t* event) {
      lv_slider_set_value(lv_event_get_target(event), brightnessPosition(displayBrightness), LV_ANIM_OFF);
      persistUserState();
    }, LV_EVENT_RELEASED, nullptr);
    button(body, themeCaption(), margin, 130, 148, touchHeight, CycleTheme);
    button(body, "Rotate", 164, 130, 148, touchHeight, FlipDisplay, 0, surface, {LV_SYMBOL_REFRESH, green});
    fields.soundLevel = button(body, "", margin, footerY, contentWidth, actionHeight,
                               SoundToggle, 0, surface, {}, LV_EVENT_SHORT_CLICKED);
    updateSoundButton(fields.soundLevel);
    lv_obj_align(lv_obj_get_child(fields.soundLevel, 0), LV_ALIGN_TOP_MID, 0, 2);
    label(fields.soundLevel, "Hold to preview", 4, 25, contentWidth - 8,
          &lv_font_montserrat_12, muted, LV_TEXT_ALIGN_CENTER);
    bind(fields.soundLevel, LV_EVENT_LONG_PRESSED, SoundMenuOpen, 0);
    lv_obj_update_layout(body);
  } else if (view == View::SleepSettings || view == View::Aod || view == View::AodContent ||
             view == View::Schedule || view == View::Awake) {
    sleepSettings();
  } else if (view == View::Language) {
    header("Language");
    const char* names[] = {"English", "Tiếng Việt"};
    for (int i = 0; i < 2; ++i) {
      const bool selected = i == static_cast<int>(uiLanguage.load());
      auto* choice = button(body, names[i], margin, contentTop + i * (rowHeight + margin), contentWidth,
                            rowHeight, SetLanguage, i, selected ? activeNavigation : surface);
      if (i == static_cast<int>(UiLanguage::Vietnamese)) {
        auto* caption = lv_obj_get_child(choice, 0);
        lv_obj_set_style_text_font(caption, &desk_font_vi_16, 0);
        lv_obj_set_height(caption, desk_font_vi_16.line_height);
      }
    }
  } else if (view == View::ForecastModelSettings) {
    header("Forecast model");
    const char* names[] = {"Auto", "ICON Global", "GFS Global"};
    const auto currentModel = forecastModel.load();
    for (int i = 0; i < 3; ++i) {
      const bool selected = static_cast<int>(currentModel) == i;
      auto* row = button(body, names[i], margin, contentTop + i * (rowHeight + margin), contentWidth,
                         rowHeight, SetForecastModel, i, selected ? activeNavigation : surface);
      if (selected) symbolLabel(row, contentWidth - 36, (rowHeight - 20) / 2, 24,
                                &lv_font_montserrat_16, {LV_SYMBOL_OK, onFill});
    }
  } else if (view == View::Wifi) {
    header("Wi-Fi");
    fields.wifi = paragraph(body, 12, 57, 296, 32);
    fields.ip = label(body, "", 12, 90, 296, &lv_font_montserrat_14);
    fields.wifiDetail = label(body, "", 12, 107, 296, &lv_font_montserrat_14);
    fields.status = paragraph(body, 12, 124, 296, 60, muted);
    wifiViewDirty = true;
#ifdef DESKBUDDY_WOKWI
    button(body, "Connect Wi-Fi", margin, footerY, contentWidth, actionHeight, NetAction, 10, green);
#else
    fields.wifiSetupButton = button(body, "Wi-Fi setup", margin, footerY, contentWidth, actionHeight, NetAction, 10, green);
#endif
    updateSettingsWifi();
  } else if (view == View::Update) {
    header("Firmware update");
    label(body, "DeskBuddy v" DESKBUDDY_VERSION, 12, 59, 296);
#ifdef DESKBUDDY_WOKWI
    fields.status = paragraph(body, 12, 93, 296, 82);
    fields.githubUpdateButton = button(body, "Check update", margin, footerY, 148, actionHeight,
                                       NetAction, 12, green);
    button(body, "Web OTA info", 164, footerY, 148, actionHeight, NetAction, 11);
#else
    fields.otaUrl = paragraph(body, 12, 85, 296, 32, muted);
    fields.status = paragraph(body, 12, 122, 296, 60);
    fields.githubUpdateButton = button(body, githubUpdateAvailable ? "Install update" : "Check update",
                                       margin, footerY, 148, actionHeight, NetAction, 12, green);
    fields.webUpdateButton = button(body, "Open web OTA", 164, footerY, 148, actionHeight, NetAction, 11);
    updateSettingsOtaUrl();
#endif
    updateSettingsUpdateStatus();
  } else {
    settingsTile(0, 0, View::Display, "Personalize", "Brightness & volume");
    settingsTile(1, 0, View::SleepSettings, "Sleep mode", "Timeout & schedule");
    settingsTile(0, 1, View::Language, "Language", vietnamese() ? "Tiếng Việt" : "English");
    settingsTile(1, 1, View::ForecastModelSettings, "Weather", "Forecast model");
    settingsTile(0, 2, View::Wifi, "Wi-Fi", "Network setup");
    settingsTile(1, 2, View::Update, "Update", "v" DESKBUDDY_VERSION " / Web OTA");
  }
}

void buildWork() {
  if (view == View::Medicine) {
    header("Medicine");
    label(body, "Doses", 12, 73, 140);
    fields.medCount = button(body, "", 164, contentTop, 148, touchHeight, MedCount, 1, activeNavigation);
    for (int i = 0; i < WORK_MED_MAX; ++i) {
      auto* row = box(body, margin + 156 * (i % 2), 120 + (rowHeight + margin) * (i / 2), 148, rowHeight, canvas);
      fields.medRow[i] = row;
      fields.medTime[i] = timeButton(row, 0, 0, 88, rowHeight, MedTime, i, &lv_font_montserrat_20);
      lv_obj_set_width(fields.medTime[i], 66);
      lv_obj_align(fields.medTime[i], LV_ALIGN_CENTER, -7, 0);
      fields.medTaken[i] = label(lv_obj_get_parent(fields.medTime[i]), LV_SYMBOL_OK, 67, 19, 14,
                                 &lv_font_montserrat_12, muted);
      lv_obj_set_style_text_font(fields.medTaken[i], &lv_font_montserrat_12, 0);
      fields.medToggle[i] = button(row, "Off", 94, 0, 54, rowHeight, MedToggle, i, surface);
    }
    return;
  }
  if (view == View::WorkReminders) {
    header("Work reminders");
    constexpr int rowStep = rowHeight + margin;
    constexpr int textWidth = contentWidth - rowTextInset - margin;
    auto* move = box(body, margin, contentTop, contentWidth, rowHeight, surface, cardRadius);
    auto* water = box(body, margin, contentTop + rowStep, contentWidth, rowHeight, surface, cardRadius);
    auto* eyes = box(body, margin, contentTop + 2 * rowStep, contentWidth, rowHeight, surface, cardRadius);
    illustrate(move, rowIconInset, 12, Artwork::Walk);
    iconLabel(water, rowIconInset, 12, waterIcon);
    iconLabel(eyes, rowIconInset, 12, eyeIcon);
    fields.move = label(move, "", rowTextInset, 16, textWidth);
    fields.waterReminder = label(water, "", rowTextInset, 7, textWidth);
    label(water, "Water goal: 250 ml/h", rowTextInset, 28, textWidth, &lv_font_montserrat_12, muted);
    label(eyes, "Eyes 20-20-20", rowTextInset, 7, textWidth);
    wrappedLabel(eyes, "Every 20 min, look 20 ft away for 20 s.", rowTextInset, 28, textWidth, &lv_font_montserrat_12, muted);
    return;
  }
  fields.workTime = label(body, "00:00", 12, 56, 172, &lv_font_montserrat_48);
  lv_label_set_long_mode(fields.workTime, LV_LABEL_LONG_CLIP);
  illustrate(body, 282, 95, Artwork::Water);
  fields.water = label(body, "", 191, 66, 121, &lv_font_montserrat_20, text, LV_TEXT_ALIGN_RIGHT);
  fields.workState = label(body, "", 12, 110, 172, &lv_font_montserrat_14, muted);
  constexpr int workActionsY = 134;
  fields.workButton = button(body, "Start", margin, workActionsY, 96, touchHeight, WorkToggle, 0, green);
  fields.workPause = button(body, "Pause", 112, workActionsY, 96, touchHeight, WorkPause);
  button(body, "+1 cup", 216, workActionsY, 96, touchHeight, WaterPlus, 0, blue, {waterIcon.symbol, onFill});
  viewRow("Reminders", margin, footerY, 148, actionHeight, View::WorkReminders, bellIcon);
  viewRow("Medicine", 164, footerY, 148, actionHeight, View::Medicine, Artwork::Medicine);
}

void rebuildPage() {
  clearToast();
  closeSleepActions();
  closeSoundMenu();
  printConfirm = PrintConfirm::None;
  plugConfirmation = PlugOffState::Blocked;
  stopwatchRenderedHundredths = -1;
  lv_obj_clean(body);
  fields = Fields{};
#ifdef DESKBUDDY_GOFA
  static bool hudActive = false;
  if (view == View::Gofa) {
    hidden(headerPanel, true);
    lv_obj_set_y(body, 0);
    lv_obj_set_height(body, height);
    auto* exitButton = gofa::build(body, vietnamese(), night, [](lv_event_t*) { gofa::requestReconnect(); });
    bind(exitButton, LV_EVENT_SHORT_CLICKED, OpenPage, Home);
    hudActive = true;
    gofa::render(gofa::snapshot(), millis());
    return;
  }
  if (hudActive) {
    gofa::updateAudio({}, millis());
    gofa::session.leave();
    hudActive = false;
    lastTouchAt = lastNightActivityAt = millis();
  }
#endif
  const bool showTabs = active != Timer && view == View::Main;
  hidden(headerPanel, showTabs);
  const int top = showTabs ? bodyTop - tabBarHeight : bodyTop;
  lv_obj_set_y(body, top);
  lv_obj_set_height(body, height - top);
  switch (active) {
    case Home:
      renderedHomeMinute = renderedHomeDate = -1;
      buildHome();
      uiUpdateWeather(weatherData);
      break;
    case Timer:
      buildTimer();
      uiUpdateTimer();
      break;
    case Lights:
      buildLights();
      uiUpdateLights(bulbData, switchData, plugData);
      uiUpdatePurifier(purifierData);
      break;
    case Printer:
      buildPrinter();
      uiUpdatePrinter(printerData, plugData, false);
      break;
    case Settings:
      buildSettings();
      break;
    case Work:
      workViewDirty = true;
      buildWork();
      uiUpdateWork();
      break;
    case PageCount:
      break;
  }
  if (showTabs) buildTabBar();
#ifdef DESKBUDDY_WOKWI
  Serial.printf("Page shown %d\n", static_cast<int>(active));
#endif
}

void request(NetworkAction action, int a = 0, int b = 0, int c = 0) {
  const int device = tuyaCommandDevice(action, a);
  if (device >= 0 && (tuyaPending & (1U << device))) return;
  if (!networkRequest(action, a, b, c)) {
    uiShowToast("Network busy. Try again.", ToastSound::Silent);
  } else if (device >= 0) {
    tuyaPending |= 1U << device;
    uiUpdateLights(bulbData, switchData, plugData);
  }
}

void togglePlugPower() {
  if (!plugData.ok || (tuyaPending & (1U << PrinterPlug))) return;
  if (!plugData.on) {
    plugConfirmation = PlugOffState::Blocked;
    request(NetworkAction::PlugPower, 1);
    return;
  }

  const auto state = plugOffState(printerData, printerFresh());
  if (!canTurnPlugOff(printerData, printerFresh())) {
    plugConfirmation = PlugOffState::Blocked;
    uiShowToast("Power locked. Hold plug for details.", ToastSound::Silent);
    return;
  }

  const uint32_t now = millis();
  if (plugConfirmation != state || plugCommandExpired(now, plugArmedAt)) {
    plugConfirmation = state;
    plugArmedAt = now;
    uiShowToast("Tap again to turn off printer power", ToastSound::Silent);
    return;
  }

  plugConfirmation = PlugOffState::Blocked;
  request(NetworkAction::PlugPower, 0);
}

void clearPrinterConfirmation() {
  if (printConfirm == PrintConfirm::Pause)
    iconCaption(fields.pauseButton, "Pause", {LV_SYMBOL_PAUSE, onFill});
  if (printConfirm == PrintConfirm::Cancel) caption(fields.cancelButton, "Cancel print");
  printConfirm = PrintConfirm::None;
}

void confirmPrinterAction(PrintConfirm action) {
  const uint32_t now = millis();
  if (printConfirm == action && printConfirmSession == printerData.session &&
      now - printConfirmAt < PrintConfirmMs) {
    clearPrinterConfirmation();
    const auto command = action == PrintConfirm::Pause ? NetworkAction::PrinterPause : NetworkAction::PrinterCancel;
    if (!networkRequestForPrint(command, printerData.session)) uiShowToast("Network busy. Try again.", ToastSound::Silent);
    return;
  }
  clearPrinterConfirmation();
  printConfirm = action;
  printConfirmAt = now;
  printConfirmSession = printerData.session;
  caption(action == PrintConfirm::Pause ? fields.pauseButton : fields.cancelButton, "Confirm?");
}

void saveNoticeProgress() {
  if (!notices.empty()) {
    auto& front = notices.front();
    front.counting = breakCounting;
    front.finished = breakFinished;
    front.started = breakStartedAt;
    front.duration = breakDurationMs;
  }
}

void clearToast() {
  if (!toast) return;
  lv_obj_del(toast);
  toast = nullptr;
}

void clearNoticeView() {
  if (reminder) {
    deviceTouchOrigin = nullptr;
    lv_obj_add_flag(reminder, LV_OBJ_FLAG_HIDDEN);
    lv_obj_del_async(reminder);
  }
  reminder = reminderAction = idlePowerMessage = nullptr;
  reminderKind = 0;
  reminderSlot = -1;
  breakCounting = breakFinished = false;
}

void hideReminder() {
  if (notices.empty()) return;
#ifdef DESKBUDDY_WOKWI
  Serial.printf("Dialog closed %d\n", reminderKind);
#endif
  notices.pop_front();
  clearNoticeView();
  renderNotice(false);
}

void withdrawNotices(int kind, bool automatic) {
  if (notices.empty()) return;
  const bool front = notices.front().kind == kind;
  notices.remove_if([kind](const Notice& n) { return n.kind == kind; });
  if (front) {
    clearNoticeView();
    renderNotice(automatic);
  }
}

// Begin the timed break for the eye/move dialog: the countdown is shown
// on the dialog's primary button, and the alert sound stops while the
// break runs (it starts again when the countdown reaches 0).
void startBreakCountdown(int kind) {
  const uint32_t seconds = kind == 3 ? 20 : 300;  // eye 20 s, move 5 min
  workBeginBreak(seconds);
  breakStartedAt = millis();
  breakDurationMs = seconds * 1000UL;
#ifdef DESKBUDDY_WOKWI
  Serial.printf("Break started %d\n", kind);
#endif
  breakLastShown = seconds;
  breakCounting = true;
  breakFinished = false;
  char buf[8];
  snprintf(buf, sizeof(buf), "%u:%02u", (unsigned)(seconds / 60), (unsigned)(seconds % 60));
  caption(reminderAction, buf);
  saveNoticeProgress();
  if (!alarmRinging) soundStopReminder();
}

// What tapping the dialog's primary button does (shared by the real tap
// handler and the sim-only dialog button, since touch does not work in
// the simulator).
void replyToIdlePowerPrompt(bool turnOff) {
  if (networkReplyToIdlePower(turnOff, idlePowerPromptShown)) hideReminder();
  else put(idlePowerMessage, "Network busy. Try again.");
}

void reminderSnoozeTap() {
  if (!reminder) return;
  if (reminderKind == PrinterPowerOnReminder) {
    declinedPowerVisit = powerOnVisit;
    hideReminder();
    return;
  }
  if (reminderKind == IdlePowerReminder) {
    replyToIdlePowerPrompt(false);
    return;
  }
  if (reminderKind < 1 || reminderKind > 4) return;
  if (reminderKind == 1) workSnoozeWater();
  if (breakCounting && (reminderKind == 2 || reminderKind == 3)) {
    uint32_t otherBreak = 0;
    const uint32_t now = millis();
    for (const auto& notice : notices) {
      if (&notice == &notices.front() || !notice.counting) continue;
      const uint32_t elapsed = now - notice.started;
      if (elapsed < notice.duration) otherBreak = std::max(otherBreak, notice.duration - elapsed);
    }
    workSetRemainingBreak(otherBreak);
  }
  if (reminderKind == 2) workSnoozeMove();
  if (reminderKind == 3) workSnoozeEye();
  if (reminderKind == 4 && workMedSnooze(reminderSlot, notices.front().day)) persistUserState();
  hideReminder();
}

void reminderActionTap() {
  if (!reminder) return;
  if (reminderKind == PrinterPowerOnReminder) {
    if (networkPowerOnPrinter(powerOnVisit)) {
      powerOnPending = true;
      hideReminder();
    } else uiShowToast("Network busy. Try again.", ToastSound::Silent);
    return;
  }
  if (reminderKind == IdlePowerReminder) {
    replyToIdlePowerPrompt(true);
    return;
  }
  if ((reminderKind == 2 || reminderKind == 3) && breakCounting) return;
  if ((reminderKind == 2 || reminderKind == 3) && !breakFinished) {
    startBreakCountdown(reminderKind);
    return;
  }
  if (reminderKind == 1) { workAddGlass(); persistUserState(true); }
  if ((reminderKind == 4 && workMedTaken(reminderSlot, notices.front().day)) ||
      (reminderKind == MissedMedicineReminder && workMedDismiss(reminderSlot, notices.front().day)))
    persistUserState();
  hideReminder();
}

void refreshEditTime() {
  format(editTimeLabel, "%02d:%02d", draftMinute / 60, draftMinute % 60);
}

void closeTimeEditor() {
  if (timeEditor) lv_obj_del_async(timeEditor);
  timeEditor = nullptr;
  editTimeLabel = nullptr;
  editTimeSave = nullptr;
  editSlot = -1;
}

void closeSoundMenu() {
  if (!soundMenu) return;
  soundStopPreview();
  lv_obj_add_flag(soundMenu, LV_OBJ_FLAG_HIDDEN);
  lv_obj_del_async(soundMenu);
  soundMenu = nullptr;
  deviceTouchOrigin = nullptr;
}

void showSoundMenu() {
  if (uiModalBusy()) return;
  uiCancelSwipe();
  if (auto* input = lv_indev_get_act()) lv_indev_wait_release(input);
  beepMenuOpen();
  soundMenu = box(lv_layer_top(), 0, 0, width, height, canvas);
  lv_obj_add_flag(soundMenu, LV_OBJ_FLAG_CLICKABLE);
  button(soundMenu, "", 8, 3, 44, 42, SoundMenuClose, 0, surface, backIcon);
  label(soundMenu, "Sound preview", 62, 12, 250, &lv_font_montserrat_20);
  highlightedSample = SoundSample::Count;
  for (int i = 0; i < sampleCount; ++i) {
    auto* item = button(soundMenu, menuSamples[i].name, 8 + (i % 2) * 156, 50 + (i / 2) * 47,
                        148, 44, SamplePlay, i, surface, {LV_SYMBOL_PLAY, purple});
    auto* name = lv_obj_get_child(item, 0);
    lv_obj_set_width(name, 132);
    lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(name, LV_ALIGN_LEFT_MID, 8, 0);
    sampleButtons[i] = item;
    enabled(item, soundEnabled());
  }
  auto* volume = button(soundMenu, "", 8, 191, width - 16, 44, SoundToggle);
  updateSoundButton(volume);
}

void refreshPreviewHighlight() {
  if (!soundMenu) return;
  const auto playing = soundPreviewPlaying();
  if (playing == highlightedSample) return;
  for (int i = 0; i < sampleCount; ++i) {
    if (menuSamples[i].sound == playing) buttonColors(sampleButtons[i], selectedSurface);
    else if (menuSamples[i].sound == highlightedSample) buttonColors(sampleButtons[i], surface);
  }
  highlightedSample = playing;
}

void closeSleepActions() {
  if (!sleepActions) return;
  deviceTouchOrigin = nullptr;
  lv_obj_add_flag(sleepActions, LV_OBJ_FLAG_HIDDEN);
  lv_obj_del_async(sleepActions);
  sleepActions = nullptr;
}

void runSleepAction(bool immediate) {
  closeSleepActions();
  if (immediate) requestNightSleepNow();
  else requestNightSleepTest();
}

void showSleepActions(bool immediate) {
  if (uiModalBusy()) return;
  sleepActions = modalBackdrop();
  auto* dialog = box(sleepActions, 0, 0, width, height, canvas);
  illustrate(dialog, 9, 13, Artwork::Sleep);
  label(dialog, immediate ? "Deep sleep now" : "Test deep sleep", 42, 17, 185, &lv_font_montserrat_20);
  smallCaption(button(dialog, "Back", 232, 8, 80, 44, SleepDismiss, 0, surface, backIcon));
  label(dialog, immediate ? "Sleep now?" : "Sleep for one minute?", 4, 74, 312, &lv_font_montserrat_20, text, LV_TEXT_ALIGN_CENTER);
  auto* help = wrappedLabel(dialog, "BOOT wakes early", 20, 112, 280, &lv_font_montserrat_14, muted);
  lv_obj_set_style_text_align(help, LV_TEXT_ALIGN_CENTER, 0);
  button(dialog, "Cancel", 8, footerY, 148, 48, SleepDismiss);
  auto* confirm = button(dialog, immediate ? "Sleep now" : "Test", 164, footerY, 148, 48, SleepAction, immediate, green);
  bind(confirm, LV_EVENT_KEY, SleepDismiss, 0);
}

void showTimeEditor(TimeEdit kind, int slot = -1) {
  if (!body || reminder || timeEditor) return;
  if (kind == TimeEdit::Alarm && (slot < 0 || slot >= 2)) return;
  if (kind == TimeEdit::Medicine && (slot < 0 || slot >= WORK_MED_MAX)) return;
  editKind = kind;
  editSlot = slot;
  timeEditor = modalBackdrop();
  auto* dialog = dialogFrame(timeEditor, margin, 12, contentWidth, 216, kind == TimeEdit::Alarm ? bellIcon.rgb : green);
  char title[32];
  if (kind == TimeEdit::Alarm) {
    const auto& alarm = g_timer.alarms[slot];
    draftMinute = alarm.hour * 60 + alarm.minute;
    snprintf(title, sizeof(title), tr("Alarm %d"), slot + 1);
    iconLabel(dialog, 10, 8, bellIcon);
  } else if (kind == TimeEdit::Medicine) {
    const auto& dose = g_work.meds[slot];
    draftMinute = dose.nextMinute >= 0 ? dose.nextMinute : dose.hour * 60 + dose.minute;
    snprintf(title, sizeof(title), tr("Medicine %d"), slot + 1);
    illustrate(dialog, 10, 8, Artwork::Medicine);
  }
  label(dialog, title, 44, 10, 248, &lv_font_montserrat_20);
  editTimeLabel = label(dialog, "--:--", 12, 40, 280, &lv_font_montserrat_48, text, LV_TEXT_ALIGN_CENTER);
  constexpr int adjustWidth = 64;
  auto* hourMinus = button(dialog, "-1 h", 12, 102, adjustWidth, 50, TimeEditHour, -1);
  auto* hourPlus = button(dialog, "+1 h", 84, 102, adjustWidth, 50, TimeEditHour, 1);
  auto* minuteMinus = button(dialog, "-5 m", 156, 102, adjustWidth, 50, TimeEditMinute, -5);
  auto* minutePlus = button(dialog, "+5 m", 228, 102, adjustWidth, 50, TimeEditMinute, 5);
  const auto* adjustFont = uiFont(&lv_font_montserrat_14);
  for (auto* control : {hourMinus, hourPlus, minuteMinus, minutePlus}) {
    auto* text = lv_obj_get_child(control, 0);
    lv_obj_set_style_text_font(text, adjustFont, 0);
    lv_obj_set_height(text, adjustFont->line_height);
    lv_label_set_long_mode(text, LV_LABEL_LONG_CLIP);
  }
  button(dialog, "Cancel", 12, 160, 136, actionHeight, TimeEditCancel, 0, danger);
  editTimeSave = button(dialog, "Save", 156, 160, 136, actionHeight, TimeEditDone, 0, green);
  refreshEditTime();
}

void interact(lv_event_t* event) {
#ifdef DESKBUDDY_PROFILE
  profileInput();
#endif

  const int encoded = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event))) - 1;
  const int argument = encoded / 64 - 8;
  const auto control = static_cast<Control>(encoded % 64);
  auto* source = lv_event_get_target(event);
  const auto eventCode = lv_event_get_code(event);
  if (eventCode == LV_EVENT_KEY && lv_event_get_key(event) != (control == SleepDismiss ? LV_KEY_ESC : LV_KEY_ENTER)) return;
  const bool printerTap = eventCode == LV_EVENT_CLICKED && (control == PrinterToggle || control == PrinterCancel);
  if ((printerTap || eventCode == LV_EVENT_SHORT_CLICKED || eventCode == LV_EVENT_LONG_PRESSED) &&
      (deviceTouchMoved || deviceTouchOrigin != source)) return;
  const bool reminderControl = control == ReminderDone || control == ReminderSnooze;
  if (reminderControl && (!reminder || lv_obj_get_parent(lv_obj_get_parent(source)) != reminder ||
                          deviceTouchOrigin != source)) return;
  if (!reminderControl && control != SoundToggle && control != SamplePlay &&
      control != SoundMenuOpen && control != SoundMenuClose && control != SleepAction &&
      eventCode != LV_EVENT_LONG_PRESSED && eventCode != LV_EVENT_VALUE_CHANGED) {
    beepTouch();
  }
  switch (control) {

    case OpenView: {
      const auto target = static_cast<View>(argument);
      if (target == View::Music && !musicFresh()) break;
      if (view != target) {
        if (eventCode == LV_EVENT_LONG_PRESSED) {
          beepMenuOpen();
          uiCancelSwipe();
          lv_indev_wait_release(lv_indev_get_act());
        }
        if (target == View::Schedule) {
          sleepDraft[0] = nightSleepSettings.startMinute;
          sleepDraft[1] = nightSleepSettings.endMinute;
          sleepField = 0;
        }
        if (target == View::BulbTimer) bulbTimerReturn = view;
#ifdef DESKBUDDY_GOFA
        if (target == View::Gofa) {
          if (!gofa::requestHud()) {
            uiShowToast("Network busy. Try again.", ToastSound::Silent);
            break;
          }
          active = Home;
        }
#endif
        if (active == Timer && isTimerTab(target)) timerTab = target;
        view = target;
        rebuild = true;
      }
      break;
    }
    case MusicControl: {
      if (!musicFresh() || active != Home || view != View::Music) break;
      auto action = static_cast<MusicAction>(argument);
      if (action == MusicAction::Pause && !music.playing) action = MusicAction::Play;
      request(NetworkAction::NestMusic, static_cast<int>(action), static_cast<int>(music.session));
      break;
    }
    case OpenPage: pendingPage = argument; break;
    case ForecastMode: rain = !rain; uiUpdateWeather(weatherData); break;
    case CountdownPreset:
      undoSeconds = 0;
      g_timer.cdLeftSec = min(g_timer.cdLeftSec + argument, 24L * 3600);
      g_timer.cdTotalSec = g_timer.cdLeftSec;
      break;
    case CountdownToggle:
      undoSeconds = 0;
      g_timer.cdPaused = g_timer.cdRunning;
      if (g_timer.cdRunning) g_timer.cdRunning = false;
      else if (g_timer.cdLeftSec > 0) {
        g_timer.cdRunning = true;
        g_timer.cdLastTickMs = millis();
      } else g_timer.cdStart(300);
      break;
    case CountdownClear:
      if (undoSeconds && millis() - undoAt < UndoWindowMs) {
        g_timer.cdStart(undoSeconds);
        g_timer.cdRunning = undoRunning;
        g_timer.cdPaused = undoPaused;
        undoSeconds = 0;
      } else if (g_timer.cdLeftSec) {
        undoSeconds = g_timer.cdLeftSec;
        undoRunning = g_timer.cdRunning;
        undoPaused = g_timer.cdPaused;
        undoAt = millis();
        g_timer.cdStop();
        g_timer.cdPaused = false;
      }
      break;
    case StopwatchToggle:
      if (g_timer.swRunning) g_timer.swAccumMs += millis() - g_timer.swStartMs;
      else g_timer.swStartMs = millis();
      g_timer.swRunning = !g_timer.swRunning;
      break;
    case StopwatchClear: g_timer.swRunning = false; g_timer.swAccumMs = 0; break;
    case AlarmTime: showTimeEditor(TimeEdit::Alarm, argument); break;
    case AlarmToggle:
      g_timer.alarms[argument].enabled = !g_timer.alarms[argument].enabled;
      alarmScheduleChanged(argument);
      break;
    case NetAction:
      switch (argument) {
        case Bedroom:
          if (bulbData.ok) request(NetworkAction::BulbPower, !bulbData.on);
          break;
        case Terrarium: case FishTank: {
          const int index = argument - Terrarium;
          if (switchData[index].ok) request(NetworkAction::SwitchPower, index, !switchData[index].on);
          break;
        }
        case PrinterPlug: togglePlugPower(); break;
        case AirPurifier:
          if (purifierPowerPending || !purifierData.online || purifierData.on < 0) break;
          if (networkRequest(NetworkAction::PurifierPower, purifierData.on == 0)) {
            purifierPowerPending = true;
            uiUpdatePurifier(purifierData);
          } else uiShowToast("Network busy. Try again.", ToastSound::Silent);
          break;
        case 10: request(*setupPassword ? NetworkAction::WifiCancelSetup : NetworkAction::WifiSetup); break;
        case 11:
          if (webOtaState != WebOtaState::Receiving)
            request(webOtaState == WebOtaState::Open ? NetworkAction::CloseWebUpdate : NetworkAction::EnableWebUpdate);
          break;
        case 12:
          request(githubUpdateAvailable ? NetworkAction::GithubInstallUpdate : NetworkAction::GithubCheckUpdate);
          break;
      }
      break;
    case LightPreset:
      if (argument < 2) request(NetworkAction::BulbWhite, argument * 100);
      else request(NetworkAction::BulbColour, (argument - 2) * 120, 1000, 1000);
      break;
    case BulbOffDelay: request(NetworkAction::BulbOffTimer, argument); break;
    case Brightness: {
      const int percent = brightnessPercent(lv_slider_get_value(source));
      format(fields.brightnessValue, "Brightness %d%%", percent);
      if (eventCode == LV_EVENT_RELEASED) {
        lv_slider_set_value(source, brightnessPosition(percent), LV_ANIM_OFF);
        request(NetworkAction::BulbBrightness, percent);
        if (!(tuyaPending & 1)) uiUpdateLights(bulbData, switchData, plugData);
      }
      break;
    }
    case Temperature: request(NetworkAction::BulbTemperature, lv_slider_get_value(source)); break;
    case PrinterToggle: {
      if (!printerFresh() || !printerData.klippyReady || !printerData.jobActive) break;
      const bool paused = strcmp(printerData.state, "paused") == 0;
      if (argument == 1 && paused && printerData.cancelReady) {
        clearPrinterConfirmation();
        if (!networkRequestForPrint(NetworkAction::PrinterResume, printerData.session)) {
          uiShowToast("Command queue busy", ToastSound::Silent);
        }
      } else if (argument == 0 && !paused && printerData.session) {
        confirmPrinterAction(PrintConfirm::Pause);
      }
      break;
    }
    case PrinterCancel:
      if (!printerFresh() || !printerData.jobActive || !printerData.cancelReady) break;
      confirmPrinterAction(PrintConfirm::Cancel);
      break;
    case CycleTheme:
      displayTheme = displayTheme == ThemeMode::Auto ? ThemeMode::Day :
                     displayTheme == ThemeMode::Day ? ThemeMode::Night : ThemeMode::Auto;
      caption(source, themeCaption());
      persistUserState();
      uiUpdateClock();
      break;
    case SetForecastModel: {
      const auto choice = parseForecastModel(argument);
      if (forecastModel.exchange(choice) != choice) {
        persistUserState();
        rebuild = true;
      }
      break;
    }
    case SetLanguage: {
      const auto language = static_cast<UiLanguage>(argument);
      if (uiLanguage != language) {
        uiLanguage = language;
        persistUserState();
        rebuild = true;
      }
      break;
    }
    case SleepToggle:
      nightSleepSettings.enabled = !nightSleepSettings.enabled;
      rebuild = true;
      persistUserState();
      break;
    case SleepTime:
      if (argument < 2) sleepField = argument;
      else if (argument == 6) {
        if (sleepDraft[0] == sleepDraft[1]) break;
        nightSleepSettings.startMinute = sleepDraft[0];
        nightSleepSettings.endMinute = sleepDraft[1];
        persistUserState();
        view = View::SleepSettings;
      } else {
        constexpr int steps[] = {-60,60,-5,5};
        int& value = sleepDraft[sleepField];
        value = (value + steps[argument-2] + 1440) % 1440;
      }
      rebuild = true;
      break;
    case SleepOptions:
      if (active != Settings || view != View::SleepSettings || uiModalBusy()) break;
      showSleepActions(argument != 0);
      break;
    case SleepAction: {
      const auto* input = lv_indev_get_act();
      if (sleepActions && lv_obj_get_parent(lv_obj_get_parent(source)) == sleepActions &&
          (!input || lv_indev_get_type(input) != LV_INDEV_TYPE_POINTER ||
           (!deviceTouchMoved && deviceTouchOrigin == source))) runSleepAction(argument != 0);
      break;
    }
    case SleepDismiss:
      if (sleepActions && lv_obj_get_parent(lv_obj_get_parent(source)) == sleepActions)
        closeSleepActions();
      break;
    case Backlight: {
      const int percent = brightnessPercent(lv_slider_get_value(source));
      if (displayBrightness != percent) uiBacklight(percent);
      break;
    }
    case AwakeMode:
      awakeMode = argument;
      persistUserState();
      rebuild = true;
      break;
    case AodDuration:
      aod::settings.duration = argument;
      persistUserState();
      rebuild = true;
      break;
    case AodToggle:
      aod::settings.content ^= 1 << argument;
      persistUserState();
      rebuild = true;
      break;
    case AodLevel:
      aod::settings.brightness = brightnessPercent(lv_slider_get_value(source));
      format(fields.brightnessValue, "%d%%", aod::settings.brightness);
      break;
    case AodPreview:
      if (aod::settings.duration && !uiModalBusy() && !backlightSleeping) startAmbient(true);
      break;
    case FlipDisplay:
      panelSetFlipped(!panelFlipped());
      break;
    case SoundMenuOpen: showSoundMenu(); break;
    case SoundMenuClose:
      if (soundMenu) {
        closeSoundMenu();
        beepTouch();
      }
      break;
    case SamplePlay:
      if (soundMenu && lv_obj_get_parent(source) == soundMenu) {
        soundPreview(menuSamples[argument].sound);
        refreshPreviewHighlight();
      }
      break;
    case SoundToggle:
      if (soundMenu) soundStopPreview();
      soundCycleVolume();
      updateSoundButton(source);
      if (soundMenu) {
        updateSoundButton(fields.soundLevel);
        for (auto* item : sampleButtons) enabled(item, soundEnabled());
      }
      if (soundEnabled()) beepTouch();
      break;
    case WorkToggle:
      if (g_work.running) workStop(); else workStart();
      persistUserState();
      break;
    case WorkPause: workPauseToggle(); persistUserState(); break;
    case WaterPlus: workAddGlass(); withdrawNotices(1, false); persistUserState(true); break;
    case MedCount:
      workSetMedCount(g_work.medCount % WORK_MED_MAX + 1);
      persistUserState();
      break;
    case MedTime: showTimeEditor(TimeEdit::Medicine, argument); break;
    case MedToggle:
      g_work.meds[argument].enabled = !g_work.meds[argument].enabled;
      persistUserState();
      break;
    case TimeEditHour:
    case TimeEditMinute:
      if (timeEditor) {
        draftMinute = (draftMinute + argument * (control == TimeEditHour ? 60 : 1) + 1440) % 1440;
        refreshEditTime();
      }
      break;
    case TimeEditDone:
      if (!timeEditor || lv_obj_has_state(editTimeSave, LV_STATE_DISABLED)) break;
      if (editKind == TimeEdit::Alarm) {
        auto& alarm = g_timer.alarms[editSlot];
        const bool changed = draftMinute != alarm.hour * 60 + alarm.minute;
        alarm.hour = draftMinute / 60;
        alarm.minute = draftMinute % 60;
        if (changed) alarmScheduleChanged(editSlot, true);
      } else if (editKind == TimeEdit::Medicine) {
        workSetMedTime(editSlot, draftMinute);
        if (g_work.meds[editSlot].nextMinute >= 0) uiShowToast("New time starts tomorrow", ToastSound::Silent);
      }
      persistUserState();
      closeTimeEditor();
      break;
    case TimeEditCancel: closeTimeEditor(); break;
    case ReminderDone:
      reminderActionTap();
      break;
    case ReminderSnooze: reminderSnoozeTap(); break;
  }
  if (reminderControl) beepTouch();
  if (active == Timer) uiUpdateTimer();
  if (active == Work) uiUpdateWork();
}
}

#ifdef DESKBUDDY_WOKWI
void uiSimNextPage() {
  if (soundMenu) closeSoundMenu();
  else if (sleepActions) closeSleepActions();
  else if (!uiModalBusy()) pendingPage = adjacentTab(active, 1);
}

// Sim only: act as if the dialog's primary button was tapped (Start /
// Done / Stop / Log water / Taken). reminderActionTap() lives in the
// anonymous namespace above, but it is callable from here (same file).
void uiSimReminderAction() {
  if (sleepActions) { runSleepAction(false); return; }
  if (!reminder) return;
  reminderActionTap();
  beepTouch();
}
void uiSimReminderSnooze() {
  if (sleepActions) { runSleepAction(true); return; }
  if (!reminder) return;
  reminderSnoozeTap();
  beepTouch();
}
#endif

void uiBegin(bool startDark) {
#ifdef DESKBUDDY_GOFA
  if (gofa::session.active()) view = View::Gofa;
#endif
  night = useNightTheme(time(nullptr));
  panelBegin();
  backlightSleeping = startDark;
  backlightOffAt = millis();
  panelBacklight(startDark ? 0 : displayBrightness);

  auto* screen = lv_scr_act();
  lv_obj_remove_style_all(screen);
  color(screen, canvas);
  lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
  body = box(screen, 0, bodyTop, width, height - bodyTop, canvas);
  headerPanel = box(screen, 0, 0, width, margin + touchHeight, canvas);
  lv_obj_set_style_bg_opa(headerPanel, LV_OPA_TRANSP, 0);
  rebuildPage();
  lastNightActivityAt = lastTouchAt = tickAt = millis();
}

namespace {
bool swipeHeld = false;
}

void uiWakeForUser() {
  interactedOutsideAlarm = true;
  lastNightActivityAt = millis();
  wakeForNotice(0, lastNightActivityAt);
}

void uiCancelSwipe() { swipeHeld = false; }

bool uiTrackSwipe(lv_indev_t* input, lv_indev_data_t& sample) {
  static lv_point_t start{}, last{};
  static bool eligible = false, startsOnSlider = false;
  static int horizontalTravel = 0, verticalTravel = 0;
#ifdef DESKBUDDY_WOKWI
  static unsigned samples = 0;
#endif
  const bool pressed = sample.state == LV_INDEV_STATE_PRESSED;
  if (pressed && !touchDown && !alarmKind(reminderKind) && !medicineKind(reminderKind))
    interactedOutsideAlarm = true;
  if (pressed || touchDown) lastNightActivityAt = lastTouchAt = millis();
  touchDown = pressed;
  if (backlightSleeping && pressed) {
    wakeForNotice(0, lastTouchAt);
    wakingTouch = true;
    uiCancelSwipe();
  }
  if (wakingTouch) {
    if (!pressed) wakingTouch = false;
    sample.state = LV_INDEV_STATE_RELEASED;
    return false;
  }
  if (pressed) {
    if (!swipeHeld) {
      start = sample.point;
      auto* target = lv_indev_search_obj(lv_layer_sys(), &start);
      if (!target) target = lv_indev_search_obj(lv_layer_top(), &start);
      if (!target) target = lv_indev_search_obj(lv_scr_act(), &start);
      deviceTouchMoved = false;
      deviceTouchOrigin = target;
      const bool pageSwipe = view == View::Main || (active == Timer && isTimerTab(view));
      startsOnSlider = !uiModalBusy() && target && lv_obj_check_type(target, &lv_slider_class);
      eligible = pageSwipe && !uiModalBusy() && !startsOnSlider;
      horizontalTravel = verticalTravel = 0;
#ifdef DESKBUDDY_WOKWI
      samples = 0;
#endif
    }
#ifdef DESKBUDDY_WOKWI
    ++samples;
#endif
    swipeHeld = true;
    last = sample.point;
    constexpr int tapTravel = 16;
    horizontalTravel = max(horizontalTravel, abs(static_cast<int>(last.x - start.x)));
    verticalTravel = max(verticalTravel, abs(static_cast<int>(last.y - start.y)));
    deviceTouchMoved = horizontalTravel >= tapTravel || verticalTravel >= tapTravel;
    if (uiModalBusy()) eligible = false;
    return false;
  }
  if (!swipeHeld) return false;
  swipeHeld = false;
  const int dx = last.x - start.x;
#ifdef DESKBUDDY_WOKWI
  Serial.printf("Touch path dx=%d dy=%d samples=%u\r\n", dx, last.y - start.y, samples);
#endif
  if (!eligible || uiModalBusy() || abs(dx) < 42 || abs(dx) * 2 < verticalTravel * 3) {
    // A drag across a fixed page must not activate a button, especially Cancel print.
    if (input && !startsOnSlider && (verticalTravel >= 20 || horizontalTravel >= 42))
      lv_indev_reset(input, nullptr);
    return false;
  }

  pendingPage = adjacentTab(active, dx < 0 ? 1 : -1);
  beepTouch();
#ifdef DESKBUDDY_PROFILE
  profileInput();
#endif
  // The release belongs to the swipe. Prevent a click on its last widget.
  if (input) lv_indev_reset(input, nullptr);
  return true;
}

uint32_t uiTick() {
  const uint32_t now = millis();
  lv_tick_inc(now - tickAt);
  tickAt = now;
  if (!backlightSleeping && active == Printer && printerLossStarted && !printerLossConfirmed && now - printerLossAt >= PrinterFreshMs)
    uiUpdatePrinter(printerData, plugData);
  if (!backlightSleeping && (active == Printer || fields.power) &&
      (printerRenderedFresh != printerSampleFresh(printerData, now) ||
       ((fields.printPower || fields.power) &&
        plugPowerRenderedFresh != plugSampleFresh(plugData, now, PlugDisplayFreshMs))))
    uiUpdatePrinter(printerData, plugData);
  if (!backlightSleeping && fields.stopwatch && g_timer.swRunning && now - stopwatchPaintAt >= LV_DISP_DEF_REFR_PERIOD)
    updateStopwatch(now);
  const uint32_t nextLvgl = lv_timer_handler();
#ifdef DESKBUDDY_GOFA
  static uint32_t hudRefreshAt = 0;
  const bool hudRefused = view == View::Gofa && gofa::session.refused();
  if (hudRefused) {
    // A refusal may arrive before rebuildPage ever sets hudActive.
    gofa::session.leave();
    pendingPage = Home;
  }
  if (view == View::Gofa && !rebuild) {
    const auto data = gofa::snapshot();
    const auto sampledAt = millis();
    gofa::updateAudio(data, sampledAt);
    if (now - hudRefreshAt >= 100) {
      gofa::render(data, sampledAt);
      hudRefreshAt = now;
    }
  }
#endif
  refreshPreviewHighlight();
  if (pendingPage >= 0) {
    const auto page = static_cast<Page>(pendingPage);
    const auto target = page == Timer ? timerTab : View::Main;
    if (active != page || view != target) {
      active = page;
      view = target;
      rebuild = true;
    }
    pendingPage = -1;
  }
  if (rebuild) {
    rebuild = false;
    rebuildPage();
#ifdef DESKBUDDY_GOFA
    if (hudRefused) uiShowToast("Network busy. Try again.", ToastSound::Silent);
#endif
  }
  if (printConfirm != PrintConfirm::None && millis() - printConfirmAt >= PrintConfirmMs)
    clearPrinterConfirmation();
  if (plugConfirmation != PlugOffState::Blocked && plugCommandExpired(millis(), plugArmedAt))
    plugConfirmation = PlugOffState::Blocked;
  if (undoSeconds && millis() - undoAt >= UndoWindowMs) {
    undoSeconds = 0;
    uiUpdateTimer();
  }
  if (toast && millis() - toastAt >= ToastVisibleMs) clearToast();
  if (!backlightSleeping && active == Home &&
      (weatherRenderedFresh != weatherFresh(weatherData, now) ||
       aqiRenderedFresh != airQualityFresh(weatherData, now))) uiUpdateWeather(weatherData);
  // A newer dialog may be covering a timed break when its countdown ends.
  for (auto entry = notices.begin(); entry != notices.end(); ++entry) {
    if (entry == notices.begin() || !entry->counting ||
        millis() - entry->started < entry->duration) continue;
    saveNoticeProgress();
    entry->counting = false;
    entry->finished = true;
    entry->audible = true;
    entry->ringStartedAt = millis();
    if (medicineKind(reminderKind) || alarmKind(reminderKind)) continue;
    notices.splice(notices.begin(), notices, entry);
    clearNoticeView();
    wakeForNotice(soundEnabled() ? 0 : ReminderWakeMs);
    renderNotice(true);
    break;
  }
  if (breakCounting && reminderAction) {
    // Start is handled during lv_timer_handler(). Sample again after that
    // handler, so the first subtraction cannot precede breakStartedAt.
    const uint32_t elapsed = millis() - breakStartedAt;
    if (elapsed >= breakDurationMs) {
      breakCounting = false;
      breakFinished = true;
      caption(reminderAction, "Done");
#ifdef DESKBUDDY_WOKWI
      Serial.printf("Break finished %d\n", reminderKind);
#endif
      saveNoticeProgress();
      notices.front().audible = true;
      notices.front().ringStartedAt = millis();
      wakeForNotice(soundEnabled() ? 0 : ReminderWakeMs);
      syncNoticeSound(false);
    } else {
      const uint32_t leftSec = (breakDurationMs - elapsed + 999) / 1000;
      if (!backlightSleeping && leftSec != breakLastShown) {
#ifdef DESKBUDDY_WOKWI
        if (breakLastShown == breakDurationMs / 1000)
          Serial.printf("Break ticking %d\n", reminderKind);
#endif
        breakLastShown = leftSec;
        char buf[12];
        snprintf(buf, sizeof(buf), "%u:%02u", (unsigned)(leftSec / 60), (unsigned)(leftSec % 60));
        caption(reminderAction, buf);
      }
    }
  }
  const uint32_t audioNow = millis();
  bool refreshSound = false;
  for (auto& n : notices) {
    if (n.audible && !n.announceOnReveal && repeatingKind(n.kind) && audioNow - n.ringStartedAt >= MaxRingMs) {
      n.audible = false;
      if (alarmKind(n.kind) || &n == &notices.front()) refreshSound = true;
    }
  }
  if (refreshSound) syncNoticeSound(false);

  // Start the normal inactivity period when the last repeating cue falls silent.
  static bool wasRinging = false;
  const bool ringing = soundReminderRepeating();
  if (ringing || wasRinging) lastTouchAt = audioNow;
  wasRinging = ringing;
  const uint32_t timeout = static_cast<uint32_t>(uiAwakeSeconds()) * 1000;
#ifdef DESKBUDDY_GOFA
  if (view != View::Gofa)
#endif
  if (timeout && !backlightSleeping && !touchDown && notificationWake.canDim(millis(), lastTouchAt, timeout)) {
    startAmbient(false);
  }
  if (ambient.digits.layer) {
    const auto sampled = millis();
    if (aod::settings.expired(sampled - ambient.started, ambient.preview)) {
      if (ambient.preview) wakeForNotice(0, sampled);
      else {
        closeAmbient();
        panelBacklight(0);
      }
    } else ambient.refresh(sampled);
  }
  if (*deferredToast && !backlightSleeping && !touchDown && !uiModalBusy() && !toast) {
    uiShowToast(deferredToast, ToastSound::Silent);
    deferredToast[0] = 0;
  }
  const uint32_t spent = millis() - now;
  return nextLvgl > spent ? nextLvgl - spent : 0;
}

bool uiViewingDevices() { return active == Lights; }
bool uiViewingPrinterDetails() { return active == Printer && view != View::Main; }
bool uiViewingPrinter() { return active == Printer; }
HomeView uiHomeView() {
  if (backlightSleeping) {
    if (!ambient.digits.layer || ambient.preview) return HomeView::Hidden;
    if (ambient.face == aod::Music) return HomeView::AmbientPlaying;
    if (ambient.face != aod::Clock) return HomeView::Hidden;
    return aod::settings.shows(aod::Music) ? HomeView::AmbientMusic : HomeView::Ambient;
  }
#ifdef DESKBUDDY_GOFA
  if (view == View::Gofa) return HomeView::Hidden;
#endif
  if (active != Home) return HomeView::Hidden;
  return view == View::Music ? HomeView::Music : HomeView::Forecast;
}

DisplayActivity uiDisplayActivity(uint32_t now) {
  if (!backlightSleeping) return DisplayActivity::Visible;
  constexpr uint32_t pauseAfter = 30 * 60 * 1000;
  return now - backlightOffAt >= pauseAfter ? DisplayActivity::ExtendedDark : DisplayActivity::Dark;
}

bool uiCanResumeAfterAlarm() { return !interactedOutsideAlarm; }

bool uiInactiveForNightSleep(uint32_t now) {
  constexpr uint32_t inactivityMs = 30 * 60 * 1000;
  // Let a short status message and the current Awake period finish without
  // treating the message as another half hour of user activity.
  const bool displayReady = backlightSleeping || (!uiAwakeSeconds() && !toast);
  return !touchDown && displayReady && now - lastNightActivityAt >= inactivityMs;
}

bool uiBlocksScheduledSleep(bool settingsIdle) {
#ifdef DESKBUDDY_GOFA
  if (view == View::Gofa) return true;
#endif
  // The UI and any unsaved draft disappear only on successful deep sleep.
  if ((!settingsIdle && (timeEditor || sleepActions || soundMenu)) || workBreakActive()) return true;
  // A printer notice may be on top of a reminder that must keep the device awake.
  return std::any_of(notices.begin(), notices.end(), [](const Notice& notice) {
    if (routineKind(notice.kind)) return notice.counting;
    return notice.kind != PrinterErrorReminder && notice.kind != PrintCompleteReminder &&
           notice.kind != IdlePowerReminder && notice.kind != PrinterPowerOnReminder;
  });
}

void uiSetSleepBacklight(bool entering) {
  panelBacklight(entering ? 0 : ambient.digits.layer ? aod::settings.brightness :
                 backlightSleeping ? 0 : displayBrightness, ambient.digits.layer != nullptr);
}

bool uiSleepGestureInProgress() { return touchDown || wakingTouch; }

void uiBacklight(int percent) {
  displayBrightness = constrain(percent, 10, 100);
  if (!backlightSleeping) panelBacklight(displayBrightness);
  if (active == Settings && view == View::Display) showBrightness(fields.brightnessValue);
}

int uiAwakeSeconds() { return AwakeSeconds[awakeMode]; }

void uiLoadAwakeSeconds(int seconds) {
  for (int i = 0; i < AwakeModeCount; ++i) {
    if (AwakeSeconds[i] == seconds) {
      awakeMode = i;
      return;
    }
  }
}

void uiShowToast(const char* msg, ToastSound sound) {
  if (!body || (sound == ToastSound::Connection && backlightSleeping) ||
      (sound == ToastSound::PrinterPopup && (backlightSleeping || uiModalBusy()))) return;
  if (backlightSleeping && sound == ToastSound::Silent) {
    strlcpy(deferredToast, msg, sizeof(deferredToast));
    return;
  }
  clearToast();
  const auto* font = &desk_font_vi_16;
  lv_point_t size;
  lv_txt_get_size(&size, tr(msg), font, 0, 0, 260, LV_TEXT_FLAG_NONE);
  const int toastHeight = constrain(static_cast<int>(size.y) + 24, 72, height - 2 * margin);
  toast = dialogFrame(lv_layer_top(), 16, (height - toastHeight) / 2, 288, toastHeight, raised);
  auto* message = wrappedLabel(toast, msg, 0, 0, 260, font);
  lv_obj_set_style_text_align(message, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_center(message);
  toastAt = millis();
  wakeForNotice(ToastVisibleMs, toastAt);
  if (sound == ToastSound::Popup) beepPopup();
  if (sound == ToastSound::PrinterPopup && !printerQuietHours(time(nullptr))) beepPopup(true);
}

bool uiModalBusy() { return reminder || timeEditor || sleepActions || soundMenu; }
bool uiStatusPopupOpen() { return uiModalBusy() || toast; }

PendingMedicine uiPendingMedicine() {
  PendingMedicine pending{workLocalDay()};
  if (pending.day < 0) return pending;
  const auto expired = [&pending](const Notice& notice) {
    if (!medicineKind(notice.kind) || notice.day == pending.day) return false;
    const auto& dose = g_work.meds[notice.slot];
    const auto old = dose.carriedOn(notice.day);
    if (old != dose.carried.end())
      return notice.kind == 4 && time(nullptr) - old->until >= 30 * 60;
    // The scheduler moves the prior day into carried in this same tick
    // and recreates the notice with the original date in its caption.
    return true;
  };
  const bool replaceFront = !notices.empty() && expired(notices.front());
  notices.remove_if(expired);
  if (replaceFront) {
    clearNoticeView();
    renderNotice(true);
  }
  for (const auto& n : notices) {
    if (!medicineKind(n.kind) || n.slot < 0 || n.slot >= WORK_MED_MAX) continue;
    if (n.day == pending.day) pending.slots |= 1U << n.slot;
  }
  pending.carriedVisible = [](int slot, int day) {
    return std::any_of(notices.begin(), notices.end(), [=](const Notice& n) {
      return medicineKind(n.kind) && n.slot == slot && n.day == day;
    });
  };
  return pending;
}

void uiSyncPrinterPowerOn(uint32_t visit, bool requestDone, bool checkingPlug) {
  if (checkingPrinterPlug != checkingPlug) {
    checkingPrinterPlug = checkingPlug;
    if (active == Printer) uiUpdatePrinter(printerData, plugData);
  }
  if (requestDone) powerOnPending = false;
  const auto previous = powerOnVisit;
  powerOnVisit = visit;
  if (!visit || active != Printer || backlightSleeping) {
    if (previous) withdrawNotices(PrinterPowerOnReminder, false);
    return;
  }
  if (visit != declinedPowerVisit && !powerOnPending && !uiModalBusy())
    uiShowReminder(PrinterPowerOnReminder, -1, "Printer power off", "Turn on the printer with plug i7?", false);
}

void uiSyncIdlePowerPrompt(uint32_t prompt, uint32_t cycle) {
  if (prompt == idlePowerPromptShown) return;
  const bool restored = prompt && lastIdleCycleShown == cycle;
  if (restored && backlightSleeping) return;
  idlePowerPromptShown = prompt;
  if (prompt) {
    lastIdleCycleShown = cycle;
    uiShowReminder(IdlePowerReminder, -1, "Printer idle",
                   "Idle for 30 min. Turn off printer power?", !restored && !printerQuietHours(time(nullptr)));
  } else withdrawNotices(IdlePowerReminder, false);
}

void uiMutePrinterReminder() {
  for (auto& n : notices)
    if (n.kind == PrinterErrorReminder || n.kind == PrintCompleteReminder) n.audible = false;
}

namespace {
const char* const routineTitles[] = {"Drink water", "Move break", "Rest eyes"};
const char* const routineMessages[] = {
    "1 glass - 250 ml", "Walk 5 min - stand up, stretch", "Look far away for 20 seconds"};
}

void uiShowWorkNotice(int kind) {
  if (routineKind(kind)) uiShowReminder(kind, -1, routineTitles[kind - 1], routineMessages[kind - 1]);
}

WorkNotices uiWorkNotices() {
  WorkNotices saved;
  unsigned i = 0;
  for (const auto& n : notices) {
    if (!routineKind(n.kind) || i == 3) continue;
    saved.kinds[i++] = n.kind;
    if (n.finished) saved.finishedMask |= 1U << n.kind;
  }
  return saved;
}

void uiRestoreWorkNotices(const WorkNotices& saved) {
  const bool empty = notices.empty();
  for (const auto kind : saved.kinds) {
    if (!routineKind(kind)) continue;
    notices.push_back({kind, -1, -1, routineTitles[kind - 1], routineMessages[kind - 1], false});
    notices.back().finished = (saved.finishedMask & (1U << kind)) != 0;
  }
  if (empty && !notices.empty()) renderNotice(false);
}

void uiShowMedicineNotice(int slot) {
  const auto& dose = g_work.meds[slot];
  int minute = dose.hour * 60 + dose.minute;
  const int day = g_work.medEventDay;
  const auto old = dose.carriedOn(day);
  if (old != dose.carried.end()) minute = old->minute;
  char label[64];
  snprintf(label, sizeof(label), tr("Dose %d - %02d:%02d"), slot + 1, minute / 60, minute % 60);
  if (day != workLocalDay()) {
    tm date{};
    date.tm_year = day / 1000;
    date.tm_mday = day % 1000 + 1;
    date.tm_hour = 12;
    date.tm_isdst = -1;
    if (mktime(&date) != time_t(-1)) {
      const auto length = strlen(label);
      snprintf(label + length, sizeof(label) - length, " (%02d/%02d)", date.tm_mday, date.tm_mon + 1);
    }
  }
  uiShowReminder(g_work.medEventMissed ? MissedMedicineReminder : 4, slot,
                 g_work.medEventMissed ? "Missed reminder" : "Medicine", label, true, day);
}

bool uiShowReminder(int kind, int slot, const char* title, const char* message, bool audible, int day) {
  if (!body || (medicineKind(kind) && day < 0)) return false;
  closeSleepActions();
  closeSoundMenu();
  clearToast();
  saveNoticeProgress();
  auto same = std::find_if(notices.begin(), notices.end(), [&](const Notice& n) {
    return n.kind == kind && n.slot == slot && n.day == day;
  });
  const bool printerEvent = kind == PrintCompleteReminder || kind == IdlePowerReminder || kind == PrinterErrorReminder;
  if (routineKind(kind) || printerEvent) {
    if (same != notices.end() && same->counting) return true;
    const auto priority = std::find_if(notices.rbegin(), notices.rend(), [](const Notice& n) {
      return alarmKind(n.kind) || medicineKind(n.kind);
    });
    if (priority != notices.rend()) {
      if (same == notices.end()) same = notices.insert(priority.base(), {kind, slot, day, title, message, audible});
      same->title = title;
      same->message = message;
      same->audible = audible;
      same->announceOnReveal = printerEvent;
      same->ringStartedAt = millis();
      return true;
    }
  }
  if (same != notices.end()) {
    same->title = title;
    same->message = message;
    same->audible = audible;
    notices.splice(notices.begin(), notices, same);
  } else {
    notices.push_front({kind, slot, day, title, message, audible});
  }
  clearNoticeView();
  const bool alarm = alarmKind(kind);
  const uint32_t now = millis();
  notices.front().ringStartedAt = now;
  if (alarm) lastNightActivityAt = now;
  const bool willRing = audible && repeatingKind(kind) && soundEnabled();
  wakeForNotice(alarm || willRing ? 0 : ReminderWakeMs, now);
  renderNotice(true);
  return true;
}

namespace {
void syncNoticeSound(bool arriving) {
  const bool pendingAlarm = std::any_of(notices.begin(), notices.end(), [](const Notice& n) {
    return alarmKind(n.kind) && n.audible;
  });
  if (!alarmRinging || !pendingAlarm) soundStopReminder();
  if (pendingAlarm && !alarmRinging) alarmLoopStart();
  alarmRinging = pendingAlarm;
  if (notices.empty()) return;
  const auto& n = notices.front();
  const int kind = n.kind;
  if (n.audible && !alarmRinging && !n.counting) {
    if (n.finished) alarmLoopStart();
    else if (kind == 4) medicineReminderStart(false);
    else if (kind >= 1 && kind <= 3) workReminderLoopStart();
    else if (kind == PrinterErrorReminder) printerErrorLoopStart();
    else if (arriving) {
      if (kind == MissedMedicineReminder) medicineReminderStart(true);
      else if (kind == PrintCompleteReminder || kind == IdlePowerReminder) {
        if (printerQuietHours(time(nullptr))) return;
        if (kind == PrintCompleteReminder) beepPrintComplete();
        else beepPopup(true);
      } else beepPopup();
    }
  }
}

void renderNotice(bool arriving) {
  if (!notices.empty() && notices.front().announceOnReveal) {
    notices.front().announceOnReveal = false;
    notices.front().ringStartedAt = millis();
    if (notices.front().kind == PrinterErrorReminder && (printerQuietHours(time(nullptr)) ||
        !printerSampleFresh(printerData, millis()) || !printerData.error))
      notices.front().audible = false;
    arriving = true;
  }
  syncNoticeSound(arriving);
  if (notices.empty()) return;
  const auto& n = notices.front();
  const int kind = reminderKind = n.kind;
  reminderSlot = n.slot;
  const char* title = n.title.c_str();
  const char* message = n.message.c_str();
  breakCounting = n.counting;
  breakFinished = n.finished;
  breakStartedAt = n.started;
  breakDurationMs = n.duration;
  breakLastShown = UINT32_MAX;
  reminder = modalBackdrop();
  // Withdrawing a stale printer prompt may reveal an older, silent notice.
  // Only an explicit wake should bring a dialog in front of the clock.
  if (ambient.digits.layer) lv_obj_move_foreground(ambient.digits.layer);
  auto icon = bellIcon;
  const bool medicine = medicineKind(kind);
  if (kind == 1) {
    icon = waterIcon;
  } else if (kind == 3) {
    icon = eyeIcon;
  } else if (medicine) {
    icon.rgb = green;
  } else if (kind == PrinterErrorReminder) {
    icon = {LV_SYMBOL_WARNING, danger};
  } else if (kind == PrintCompleteReminder) {
    icon = {LV_SYMBOL_OK, green};
  } else if (kind == IdlePowerReminder || kind == PrinterPowerOnReminder) {
    icon = {LV_SYMBOL_POWER, amber};
  }
  auto* dialog = dialogFrame(reminder, margin, 22, contentWidth, 196, icon.rgb);
  if (medicine) illustrate(dialog, 10, 10, Artwork::Medicine);
  else if (kind == 2) illustrate(dialog, 10, 10, Artwork::Walk);
  else iconLabel(dialog, 10, 10, icon);
  label(dialog, title, 44, 12, 248, &lv_font_montserrat_20);
  auto* messageLabel = paragraph(dialog, 12, 49, 280, 77);
  putParagraph(messageLabel, message);
  if (kind == PrinterPowerOnReminder) {
    button(dialog, "Keep off", 12, 132, 136, rowHeight, ReminderSnooze, 0, surface);
    reminderAction = button(dialog, "Turn on printer", 156, 132, 136, rowHeight, ReminderDone, 0, green);
  } else if (kind == IdlePowerReminder) {
    idlePowerMessage = messageLabel;
    button(dialog, "Keep on", 12, 132, 136, rowHeight, ReminderSnooze, 0, green);
    reminderAction = button(dialog, "Turn off", 156, 132, 136, rowHeight, ReminderDone, 0, danger);
  } else if (kind == PrintCompleteReminder) {
    reminderAction = button(dialog, "OK", 12, 132, 280, rowHeight, ReminderDone, 0, green);
  } else if (kind == MissedMedicineReminder) {
    reminderAction = button(dialog, "Dismiss", 12, 132, 280, rowHeight, ReminderDone, 0, green);
  } else if (kind == 5 || kind == 6 || kind == PrinterErrorReminder) {
    // Alarm-style: one red Stop button, full width. No snooze.
    reminderAction = button(dialog, "Stop", 12, 132, 280, rowHeight, ReminderDone, 0, danger);
  } else {
    // Water / move / eye / medicine: primary action + Snooze 10m.
    // Move and eye start a timed break: "Start" begins a countdown
    // (5 min / 20 s) shown on this button, then it becomes "Done".
    const char* action = kind == 1 ? "Log water" : kind == 4 ? "Taken" : breakFinished ? "Done" : "Start";
    reminderAction = button(dialog, action, 12, 132, 136, rowHeight, ReminderDone, 0, kind == 1 ? blue : green);
    button(dialog, "Snooze 10m", 156, 132, 136, rowHeight, ReminderSnooze);
  }
#ifdef DESKBUDDY_WOKWI
  Serial.printf("Dialog shown %d: %s\n", kind, title);
#endif
}
}  // namespace

void uiAmbientWorkTick() { ambient.checkWork(); }

void uiAmbientMinute() {
  if (ambient.digits.layer) ambient.refreshIn = 0;
}

void uiCacheAmbient(const WeatherData& weather, const MusicState& current) {
  if (!ambient.digits.layer) return;
  if (weather.updatedMs != weatherData.updatedMs || weather.ok != weatherData.ok ||
      weather.model != weatherData.model) {
    weatherData = weather;
    if (ambient.face == aod::Clock) ambient.refreshIn = 0;
  }
  if (ambient.face == aod::Music || (ambient.face == aod::Clock && current.playing &&
      current.session && aod::settings.shows(aod::Music))) ambient.refreshIn = 0;
  music = current;
}

void uiUpdateMusic(const MusicState& state) {
  music = state;
  paintMusic();
}

void uiUpdateClock() {
  if (music.session && !music.reconnecting && !musicFresh()) {
    music.reconnecting = true;
    paintMusic();
  }
  const time_t now = time(nullptr);
  const bool afterDark = useNightTheme(now);
  // Wait for the release or dismissal so a palette change cannot interrupt an action.
  if (body && afterDark != night && !touchDown && !uiModalBusy() &&
      printConfirm == PrintConfirm::None && plugConfirmation == PlugOffState::Blocked) {
    night = afterDark;
    color(lv_scr_act(), canvas);
    color(body, canvas);
    rebuild = true;
  }
  if (active == Lights) updateBulbTimer();
  if (active == Settings && view == View::Wifi) updateSettingsWifi();
  if (active != Home || backlightSleeping) return;
  const auto minute = now / 60;
  if (renderedHomeMinute == minute) return;
  renderedHomeMinute = minute;
  struct tm local{};
  const bool valid = now >= ClockValidSince && localtime_r(&now, &local);
  const bool moon = !valid || nightWeatherAt(local.tm_hour);
  if (moon != moonWeather) {
    moonWeather = moon;
    if (fields.weatherArt) lv_obj_invalidate(fields.weatherArt);
    for (auto* glyph : fields.dayGlyph) if (glyph) lv_obj_invalidate(glyph);
  }
  const int dateKey = valid ? forecastDate(local) : 0;
  const bool dateChanged = dateKey != renderedHomeDate;
  renderedHomeDate = dateKey;
  if (fields.day[0]) {
    const int today = todayAtForecastLocation(weatherData, now);
    if (today != renderedForecastDate) updateDailyForecast(weatherData, today);
  }
  if (!fields.clock) return;
  if (valid) {
    char clock[8];
    strftime(clock, sizeof(clock), "%H:%M", &local);
    put(fields.clock, clock);
  } else put(fields.clock, "--:--");
  if (!dateChanged) return;
  char date[32];
  if (valid) snprintf(date, sizeof(date), "%s %02d/%02d", tr(weekdays[local.tm_wday]), local.tm_mday, local.tm_mon + 1);
  else strlcpy(date, tr(WaitingForTime), sizeof(date));
  if (*setupPassword) snprintf(date, sizeof(date), tr("AP: %s"), setupPassword);
  const auto* font = uiFont(valid && !*setupPassword ? &lv_font_montserrat_20 : &lv_font_montserrat_14);
  if (lv_obj_get_style_text_font(fields.date, 0) != font) {
    lv_obj_set_style_text_font(fields.date, font, 0);
    lv_obj_set_height(fields.date, font->line_height);
  }
  putRaw(fields.date, date);
  const auto lunar = valid ? vietnameseLunarDate(local) : LunarDate{};
  if (lunar.day)
    format(fields.lunar, lunar.leap ? "Lunar %02u/%02u leap" : "Lunar %02u/%02u", lunar.day, lunar.month);
  else put(fields.lunar, "");
}

namespace {

void showHomeCaption(lv_obj_t* field, const char* value) {
  const auto width = lv_obj_get_style_width(field, LV_PART_MAIN);
  const auto length = strlen(value);
  const lv_font_t* font = uiFont(&lv_font_montserrat_12);
  for (const auto* candidate : {uiFont(&lv_font_montserrat_20), uiFont(&lv_font_montserrat_16), uiFont(&lv_font_montserrat_14)}) {
    if (lv_txt_get_width(value, length, candidate, 0, LV_TEXT_FLAG_NONE) <= width) {
      font = candidate;
      break;
    }
  }
  if (lv_obj_get_style_text_font(field, LV_PART_MAIN) != font) {
    lv_obj_set_style_text_font(field, font, 0);
    lv_obj_set_height(field, font->line_height);
  }
  putRaw(field, value);
}

void updateAirQuality(int aqi, const char* description) {
  if (!aqiRenderedFresh) {
    color(fields.airPill, surface);
    textColor(fields.air, text);
    showHomeCaption(fields.air, "AQI --");
    return;
  }
  Ink background;
  Ink foreground = onFill;
  if (aqi <= 50) {
    background = green;
  } else if (aqi <= 100) {
    background = amber;
  } else if (aqi <= 150) {
    background = aqiOrange;
    foreground = night ? onFill : text;
  } else if (aqi <= 200) {
    background = danger;
  } else if (aqi <= 300) {
    background = aqiPurple;
    foreground = night ? text : onFill;
  } else {
    background = aqiMaroon;
    foreground = night ? text : onFill;
  }
  color(fields.airPill, background);
  textColor(fields.air, foreground);
  char value[48];
  if (strcmp(description, "Very unhealthy") == 0) description = "Very bad";
  if (*description && strcmp(description, "--") != 0)
    snprintf(value, sizeof(value), "AQI %d " LV_SYMBOL_BULLET " %s", aqi, tr(description));
  else snprintf(value, sizeof(value), "AQI %d", aqi);
  showHomeCaption(fields.air, value);
}

void updateHourlyForecast(const WeatherData& current) {
  caption(fields.forecastTitle, rain ? "Rain mm" : TempCelsius);
  buttonColors(fields.forecastTitle, rain ? blue : amber);

  float low = INFINITY, high = -INFINITY;
  for (int i = 0; i < 8 && weatherRenderedFresh; ++i) {
    const float val = rain ? current.hourlyPrecipMm[i] : current.hourlyTemp[i];
    if (val < low) low = val;
    if (val > high) high = val;
  }
  for (int i = 0; i < 8; ++i) {
    const float val = rain ? current.hourlyPrecipMm[i] : current.hourlyTemp[i];
    const bool available = weatherRenderedFresh && current.hourlyHour[i] >= 0;
    int barHeight = 2;
    if (available) format(fields.hour[i], "%dh", current.hourlyHour[i]);
    else put(fields.hour[i], "--");
    if (available && isfinite(val)) {
      char value[24];
      snprintf(value, sizeof(value), rain ? "%.1f" : "%.0f", val);
      const auto* font = uiFont(lv_txt_get_width(value, strlen(value), &lv_font_montserrat_14, 0, LV_TEXT_FLAG_NONE) <= hourColumnWidth
          ? &lv_font_montserrat_14 : &lv_font_montserrat_12);
      if (lv_obj_get_style_text_font(fields.hourValue[i], LV_PART_MAIN) != font)
        lv_obj_set_style_text_font(fields.hourValue[i], font, 0);
      put(fields.hourValue[i], value);
      const int heightRange = HourBarMaxHeight - 4;
      barHeight = rain
        ? (high > 0 ? 4 + static_cast<int>(heightRange * val / high) : 4)
        : (high > low ? 4 + static_cast<int>(heightRange * (val - low) / (high - low)) : 8);
      barHeight = constrain(barHeight, 2, HourBarMaxHeight);
    } else {
      put(fields.hourValue[i], "--");
    }
    color(fields.bar[i], rain ? blue : amber);
    lv_obj_set_height(fields.bar[i], barHeight);
    lv_obj_set_y(fields.bar[i], HourBarBottom - barHeight);
  }
}

void updateDailyForecast(const WeatherData& current, int today) {
  renderedForecastDate = today;
  const bool detailed = view == View::Daily;
  const int days = detailed ? 7 : overviewColumns;
  int first = 0;
  while (first < 7 && current.dailyDate[first] < today) ++first;
  for (int i = 0; i < days; ++i) {
    const int day = first + i;
    const bool available = weatherRenderedFresh && day < 7 && current.dailyDate[day] && current.dailyDay[day][0];
    const auto glyph = available && current.dailyCode[day] >= 0 ? glyphForCode(current.dailyCode[day]) : WeatherGlyph::None;
    if (dayGlyphs[i] != glyph) {
      dayGlyphs[i] = glyph;
      lv_obj_invalidate(fields.dayGlyph[i]);
    }
    put(fields.day[i], available ? (current.dailyDate[day] == today ? "Today" : current.dailyDay[day]) : "--");
    if (!detailed) continue;
    if (available && isfinite(current.dailyMax[day]))
      format(fields.dayHigh[i], "%.0f\xC2\xB0", current.dailyMax[day]);
    else put(fields.dayHigh[i], "--");
    if (available && isfinite(current.dailyMin[day]))
      format(fields.dayLow[i], "%.0f\xC2\xB0", current.dailyMin[day]);
    else put(fields.dayLow[i], "--");
  }
}

void updateWeatherOverview(const WeatherData& current) {
  const char* location = current.location[0] ? current.location : tr("Location --");
  const auto* font = &desk_font_vi_12;
  constexpr int lineSpace = -3;
  lv_point_t measured;
  lv_txt_get_size(&measured, location, font, 0, lineSpace,
                  lv_obj_get_style_width(fields.location, LV_PART_MAIN), LV_TEXT_FLAG_NONE);
  const bool twoLines = measured.y > font->line_height && measured.y <= 2 * font->line_height + lineSpace;
  const auto mode = twoLines ? LV_LABEL_LONG_WRAP : LV_LABEL_LONG_SCROLL_CIRCULAR;
  if (lv_label_get_long_mode(fields.location) != mode) lv_label_set_long_mode(fields.location, mode);
  lv_obj_set_y(fields.location, twoLines ? 20 : 26);
  lv_obj_set_height(fields.location, twoLines ? 2 * font->line_height + lineSpace : font->line_height);
  putRaw(fields.location, location);
  for (int i = 0; i < overviewColumns; ++i) {
    const auto& hourly = fields.overviewHourly[i];
    const int hour = overviewHours[i];
    const float temperature = current.hourlyTemp[hour];
    const float precipitation = current.hourlyPrecipMm[hour];
    if (weatherRenderedFresh && current.hourlyHour[hour] >= 0) format(hourly.heading, "%dh", current.hourlyHour[hour]);
    else put(hourly.heading, "--");
    if (weatherRenderedFresh && isfinite(temperature)) format(hourly.top, "%.0f\xC2\xB0", temperature);
    else put(hourly.top, "--");
    if (weatherRenderedFresh && isfinite(precipitation))
      format(hourly.bottom, precipitation > 0 && precipitation <= 9.9f ? "%.1f mm" : "%.0f mm", precipitation);
    else put(hourly.bottom, "--");
  }
}

}  // namespace

void uiUpdateWeather(const WeatherData& current) {
  weatherData = current;
  if (active != Home) return;
  weatherRenderedFresh = weatherFresh(current, millis());
  aqiRenderedFresh = airQualityFresh(current, millis());

  uiUpdateClock();
  if (weatherRenderedFresh && isfinite(current.temp)) format(fields.temp, "%.0f%s", current.temp, Celsius);
  else put(fields.temp, "--");
  if (view == View::Main) fitLargeNumber(fields.temp);

  const char* condition = weatherRenderedFresh ? current.cond : current.ok ? "Weather stale" : "Weather offline";
  if (view == View::Main && fields.weather) showHomeCaption(fields.weather, tr(condition));
  else put(fields.weather, condition);
  if (fields.weatherArt) {
    const auto glyph = weatherRenderedFresh ? glyphForCode(current.code) : WeatherGlyph::None;
    if (glyph != homeGlyph) {
      homeGlyph = glyph;
      lv_obj_invalidate(fields.weatherArt);
    }
  }

  if (fields.weatherValue[0]) {
    if (weatherRenderedFresh) {
      const float values[] = {current.feels, current.precipProb, current.humidity, current.wind};
      const char* units[] = {Celsius, "%", "%", " km/h"};
      for (int i = 0; i < 4; ++i) {
        if (isfinite(values[i])) format(fields.weatherValue[i], "%.0f%s", values[i], units[i]);
        else put(fields.weatherValue[i], "--");
      }
    } else {
      for (auto* value : fields.weatherValue) put(value, "--");
    }
  }
  if (fields.air) updateAirQuality(current.aqi, current.aqiText);
  if (view == View::Weather) updateWeatherOverview(current);
  if (fields.forecastTitle) updateHourlyForecast(current);
  if (fields.day[0]) updateDailyForecast(current, todayAtForecastLocation(current, time(nullptr)));
}

namespace {

void updateDeviceTile(Device device, bool on, const char* status) {
  buttonColors(fields.device[device], on ? selectedSurface : surface);
  put(fields.lightStatus[device], status);
  textColor(fields.lightStatus[device], on ? green : muted);
}

}  // namespace

void uiUpdatePurifier(const PurifierData& data) {
  purifierData = data;
  if (!fields.purifierName) return;
  put(fields.purifierName, data.name);

  const char* modes[] = {"Auto", "Sleep", "Favorite", "Manual"};
  const bool on = data.online && data.on == 1;
  const char* status = nullptr;
  char modeStatus[32];
  if (purifierPowerPending) status = "Switching...";
  else if (!data.online) status = !data.configured ? "Not configured" : data.sampled ? "Offline" : "Connecting...";
  else if (on && data.mode >= 0 && data.mode < 4) {
    snprintf(modeStatus, sizeof(modeStatus), "%s " LV_SYMBOL_BULLET " %s", tr("On"), tr(modes[data.mode]));
    status = modeStatus;
  } else status = on ? "On" : data.on == 0 ? "Off" : "Online";

  if (fields.device[AirPurifier]) {
    updateDeviceTile(AirPurifier, on, status);
    return;
  }

  auto* power = fields.purifierStatus;
  const bool canSwitch = data.online && data.on >= 0 && !purifierPowerPending;
  enabled(power, canSwitch);
  buttonColors(power, canSwitch && on ? green : surface);
  if (canSwitch) iconCaption(power, status, {LV_SYMBOL_POWER, on ? onFill : blue});
  else caption(power, status);
  if (!data.online) {
    put(fields.purifierPm, "--");
    put(fields.purifierTemp, "--");
    put(fields.purifierHumidity, "--");
    put(fields.purifierFilter, "--");
    return;
  }
  if (data.pm25 >= 0) format(fields.purifierPm, "%d", data.pm25);
  else put(fields.purifierPm, "--");
  if (isfinite(data.temperature)) format(fields.purifierTemp, "%.0f%s", data.temperature, Celsius);
  else put(fields.purifierTemp, "--");
  if (data.humidity >= 0) format(fields.purifierHumidity, "%d%%", data.humidity);
  else put(fields.purifierHumidity, "--");
  if (data.filter >= 0) format(fields.purifierFilter, "%d%%", data.filter);
  else put(fields.purifierFilter, "--");
}

void uiPurifierPowerDone() {
  purifierPowerPending = false;
  uiUpdatePurifier(purifierData);
}
void uiUpdateTimer() {
  if (active != Timer) return;
  duration(fields.countdown, g_timer.cdLeftSec);
  updateStopwatch(millis());
  const bool paused = g_timer.cdPaused && g_timer.cdLeftSec > 0;
  const char* action = g_timer.cdRunning ? "Pause" : paused ? "Resume" : "Start";
  caption(fields.cdButton, action);
  put(fields.cdState, g_timer.cdRunning ? "Counting down" : paused ? "Paused" :
                      undoSeconds ? "Countdown canceled" : "");
  if (fields.cdClear) {
    caption(fields.cdClear, undoSeconds ? "Undo" : "Cancel");
    buttonColors(fields.cdClear, undoSeconds ? surface : danger);
    enabled(fields.cdClear, undoSeconds || g_timer.cdLeftSec > 0);
  }
  iconCaption(fields.swButton, g_timer.swRunning ? "Stop" : "Start",
              {g_timer.swRunning ? LV_SYMBOL_STOP : LV_SYMBOL_PLAY, onFill});
  for (int i = 0; i < 2; ++i) {
    const auto& alarm = g_timer.alarms[i];
    format(fields.alarm[i], "%02d:%02d", alarm.hour, alarm.minute);
    toggleState(fields.alarmToggle[i], alarm.enabled);
  }
}

namespace {

void updateDeviceState(Device index, bool online, bool on) {
  auto* device = fields.device[index];
  if (!device) return;
  const bool waiting = tuyaPending & (1U << index);
  const char* status = waiting ? "Switching..." : online ? on ? "On" : "Off" : "Offline";
  if (view == View::Main) {
    updateDeviceTile(index, online && on, status);
    return;
  }
  enabled(device, online && !waiting);
  buttonColors(device, online && on ? green : surface);
  if (fields.switchConnection) {
    put(fields.switchConnection, online ? "Online" : "Offline");
    if (online && !waiting) status = on ? "Turn off" : "Turn on";
  }
  put(fields.lightStatus[index], status);
}

}  // namespace

void uiTuyaDone(uint8_t mask) { tuyaPending &= ~mask; }

void uiUpdateLights(const BulbState& bulb, const SwitchState switches[2], const PlugState& plug) {
  bulbData = bulb;
  switchData[0] = switches[0];
  switchData[1] = switches[1];
  plugData = plug;
  if (!plug.ok || !plug.on) plugConfirmation = PlugOffState::Blocked;
  if (active != Lights) return;
  updateDeviceState(Bedroom, bulb.ok, bulb.on);
  updateDeviceState(Terrarium, switches[0].ok, switches[0].on);
  updateDeviceState(FishTank, switches[1].ok, switches[1].on);
  updateDeviceState(PrinterPlug, plug.ok, plug.on);
  updateBulbTimer();

  if (fields.bright) {
    const int temperaturePct = constrain(bulb.temp, 0, 1000) / 10;
    // Avoid replacing the preview with an older device poll during a drag or write.
    if (!lv_obj_has_state(fields.bright, LV_STATE_PRESSED) && !(tuyaPending & 1)) {
      if (bulb.ok && bulb.bright >= 0) {
        const int percent = bulbBrightnessPercent(bulb.bright);
        format(fields.brightnessValue, "Brightness %d%%", percent);
        lv_slider_set_value(fields.bright, brightnessPosition(percent), LV_ANIM_OFF);
      } else put(fields.brightnessValue, "Brightness --");
    }
    if (bulb.ok && bulb.temp >= 0 && !lv_obj_has_state(fields.tempSlider, LV_STATE_PRESSED))
      lv_slider_set_value(fields.tempSlider, temperaturePct, LV_ANIM_OFF);
    enabled(fields.bright, bulb.ok && !(tuyaPending & 1));
    enabled(fields.tempSlider, bulb.ok && !(tuyaPending & 1));
  }
  for (auto* preset : fields.lightPreset) enabled(preset, bulb.ok && !(tuyaPending & 1));

  if (fields.power) {
    const bool fresh = printerFresh();
    printerRenderedFresh = fresh;
    const bool plugFresh = plugSampleFresh(plug, millis(), PlugDisplayFreshMs);
    plugPowerRenderedFresh = plugFresh;
    const auto state = plugOffState(printerData, fresh);
    const bool locked = plug.on && !canTurnPlugOff(printerData, fresh);
    const bool temperaturesKnown = fresh && isfinite(printerData.nozzle) && printerData.nozzle >= 0 &&
                                   isfinite(printerData.bed) && printerData.bed >= 0;
    const bool heating = printerData.nozzleTarget > 0 || printerData.bedTarget > 0;
    const bool cool = printerCooledForPowerOff(printerData);
    const char* reason = !plug.ok ? "Plug offline" : !plugFresh ? "Readings unavailable" : !plug.on ? "Power off" :
                         state == PlugOffState::Offline ? "Printer offline" :
                         state != PlugOffState::Idle ? "Idle not confirmed" :
                         !temperaturesKnown || printerData.nozzleTarget < 0 || printerData.bedTarget < 0 ? "Readings unavailable" :
                         heating ? "Heating" : !cool ? "Cooling down" : "Ready to turn off";
    put(fields.plugReason, reason);
    if (temperaturesKnown)
      format(fields.plugTemps, "Nozzle %.0f%s    Bed %.0f%s", printerData.nozzle, Celsius, printerData.bed, Celsius);
    else put(fields.plugTemps, "Nozzle --    Bed --");
    if (plugFresh && !(tuyaPending & (1U << PrinterPlug))) {
      caption(fields.device[PrinterPlug], locked ? "Power off locked" : plug.on ? "Turn off" : "Turn on");
      enabled(fields.device[PrinterPlug], !locked);
    } else if (!(tuyaPending & (1U << PrinterPlug))) {
      caption(fields.device[PrinterPlug], plug.ok ? "Readings unavailable" : "Offline");
      enabled(fields.device[PrinterPlug], false);
    }
    char watts[16] = "-- W", amps[16] = "-- A";
    if (plugFresh && plug.watts >= 0) snprintf(watts, sizeof(watts), "%.1f W", plug.watts);
    if (plugFresh && plug.amps >= 0) snprintf(amps, sizeof(amps), "%.2f A", plug.amps);
    format(fields.power, "%s  %s", watts, amps);
  }
}

void uiUpdatePrinter(const PrinterData& printer, const PlugState& plug, bool automatic) {
  if ((printerSampleFresh(printer, millis()) && printer.klippyReady && !printer.error) ||
      printer.issue == PrinterIssue::PowerOff) {
    notices.remove_if([](const Notice& n) { return n.kind == PrinterErrorReminder && n.announceOnReveal; });
  }
  static char latestStatus[sizeof(printer.message)]{};
  if (printer.issue == PrinterIssue::PowerOff || (printer.session && printer.session != printerData.session))
    latestStatus[0] = 0;
  if (printer.ok && !printer.error && *printer.message)
    strlcpy(latestStatus, printer.message, sizeof(latestStatus));
  ambient.printerChanged(printer, millis());
  printerData = printer;
  plugData = plug;
  if (printerSupersedesCompletion(printer, millis())) {
    withdrawNotices(PrintCompleteReminder, automatic);
  }
  if (!backlightSleeping && active == Lights && fields.power) uiUpdateLights(bulbData, switchData, plug);
  if (active != Printer || (!fields.printerState && !fields.cancelButton)) return;
  const uint32_t sampleCheckedAt = millis();
  const bool fresh = printerSampleFresh(printer, sampleCheckedAt);
  // The idle polling interval while dark can outlive a valid sample.
  // Evaluate its age when visible. Actual read failures still follow the normal path.
  if (backlightSleeping && printer.ok && printer.powerOffSafe && !fresh) return;
  const char* unavailable = printer.issue == PrinterIssue::Unauthorized ? "Moonraker auth failed" :
                            printer.issue == PrinterIssue::NotConfigured ? "Printer not configured" : "Printer offline";
  if (!fresh && printer.issue == PrinterIssue::None) {
    if (!printerLossStarted) printerLossAt = sampleCheckedAt;
    printerLossStarted = true;
    printerLossConfirmed = sampleCheckedAt - printerLossAt >= PrinterFreshMs;
    if (!printerLossConfirmed) unavailable = "Reconnecting...";
  } else {
    printerLossStarted = printerLossConfirmed = false;
    if (printer.issue == PrinterIssue::PowerOff) unavailable = plug.ok ? "Printer power off" : "Plug offline";
  }
  // Keep loss and notification handling live. paintNetwork replays pending
  // samples on wake, so skip the hidden printer tab's text and layout work.
  if (backlightSleeping) return;
  printerRenderedFresh = fresh;
  const bool plugFresh = plugSampleFresh(plug, sampleCheckedAt, PlugDisplayFreshMs);
  plugPowerRenderedFresh = plugFresh;
  if (!fresh && checkingPrinterPlug) unavailable = "Checking plug i7...";
  const bool available = fresh && printer.klippyReady;
  const bool paused = available && strcmp(printer.state, "paused") == 0;
  const bool printing = available && !paused && printer.jobActive;
  const bool hasJob = available && printer.jobActive;
  const bool canPause = printing && printer.session;
  const bool canCancel = hasJob && printer.session && printer.cancelReady;
  if (printConfirm != PrintConfirm::None &&
      (printConfirmSession != printer.session ||
       (printConfirm == PrintConfirm::Pause && !canPause) ||
       (printConfirm == PrintConfirm::Cancel && !canCancel))) clearPrinterConfirmation();
  char state[sizeof(printer.state)];
  snprintf(state, sizeof(state), "%s", *printer.phase ? printer.phase : printer.state);
  if (state[0] >= 'a' && state[0] <= 'z') state[0] -= 'a' - 'A';
  const char* shownState = !fresh ? unavailable :
                           !available && strcmp(printer.state, "ready") == 0 ? "Readings unavailable" : state;
  const float progress = printer.progress >= 0 ? printer.progress : printer.fileProgress;
  const bool hasProgress = hasJob && progress >= 0 && isfinite(progress);
  if (view == View::Main && fields.printerState) {
    const int stateWidth = hasProgress ? 152 : 244;
    const bool resized = lv_obj_get_style_width(fields.printerState, 0) != stateWidth;
    if (resized) lv_obj_set_width(fields.printerState, stateWidth);
    putParagraph(fields.printerState, shownState, true, uiFont(&lv_font_montserrat_20), resized);
  } else put(fields.printerState, shownState);
  if (fields.printerState) textColor(fields.printerState, fresh && printer.error ? danger : text);
  putRaw(fields.file, hasJob ? printer.filename :
         tr(available ? "No active print job" : fresh ? "Readings unavailable" : unavailable));
  const char* message = *printer.message || printer.error ? printer.message : latestStatus;
  putRaw(fields.printMessage, fresh ? message : "");
  if (fields.printMessage) textColor(fields.printMessage, fresh && printer.error ? danger : muted);
  if (hasProgress) format(fields.printProgress, "%.0f%%", constrain(progress, 0.0f, 1.0f) * 100);
  else put(fields.printProgress, "--");
  const int barValue = hasProgress && progress > 0
      ? max(1, static_cast<int>(lroundf(constrain(progress, 0.0f, 1.0f) * 1000))) : 0;
  if (fields.progressBar) lv_bar_set_value(fields.progressBar, barValue, LV_ANIM_OFF);
  fitLargeNumber(fields.printProgress);
  if (hasJob && printer.curLayer >= 0 && printer.totalLayer > 0)
    format(fields.layer, "Layer %d/%d", printer.curLayer, printer.totalLayer);
  else if (hasJob && printer.curLayer >= 0)
    format(fields.layer, "Layer %d/--", printer.curLayer);
  else if (hasJob && printer.totalLayer > 0)
    format(fields.layer, "Layer --/%d", printer.totalLayer);
  else put(fields.layer, "Layer --");
  centerPrinterMetricLabel(fields.layer, layerTextWidth);

  const auto job = printEstimate(printer, hasJob, printing, sampleCheckedAt);
  const float elapsed = job.elapsed, remaining = job.remaining;
  const bool validElapsed = job.validElapsed, validRemaining = job.validRemaining;
  if (validElapsed) {
    const auto minutes = static_cast<long>(elapsed / 60);
    format(fields.printTime, "Time %ld:%02ld", minutes / 60, minutes % 60);
  } else put(fields.printTime, "Time --");
  if (fields.printLeft) {
    const char* title = tr("Time left");
    char timeLeftLabel[32];
    snprintf(timeLeftLabel, sizeof(timeLeftLabel), "%s --", title);
    if (validRemaining) {
      const auto minutesLeft = static_cast<long>(ceilf(remaining / 60));
      snprintf(timeLeftLabel, sizeof(timeLeftLabel), "%s %ld:%02ld", title, minutesLeft / 60, minutesLeft % 60);
    }
    const auto* font = uiFont(&lv_font_montserrat_14);
    lv_point_t textSize;
    lv_txt_get_size(&textSize, timeLeftLabel, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (textSize.x > timeLeftTextWidth) {
      timeLeftLabel[strlen(title)] = '\n';
      lv_txt_get_size(&textSize, timeLeftLabel, font, 0, 0, timeLeftTextWidth, LV_TEXT_FLAG_NONE);
    }
    put(fields.printLeft, timeLeftLabel);
    centerPrinterMetricLabel(fields.printLeft, timeLeftTextWidth);
    lv_obj_set_x(fields.printLeftIcon, width - margin - textSize.x - 32);
  }

  char finishLabel[36] = "";
  const time_t now = time(nullptr);
  if (printing && validRemaining && now >= 1700000000) {
    const time_t finish = now + static_cast<time_t>(remaining);
    tm clock{};
    if (localtime_r(&finish, &clock)) {
      char when[24];
      if (remaining >= 86400)
        snprintf(when, sizeof(when), "%s %02d:%02d", tr(weekdays[clock.tm_wday]), clock.tm_hour, clock.tm_min);
      else strftime(when, sizeof(when), "%H:%M", &clock);
      snprintf(finishLabel, sizeof(finishLabel), tr("ETA %s"), when);
    }
  }
  if (*finishLabel) putRaw(fields.printFinish, finishLabel);
  else format(fields.printFinish, "ETA %s", "--");

  if (available && printer.nozzle > -999 && printer.nozzleTarget > -999)
    format(fields.head, "Nozzle %.0f/%.0f%s", printer.nozzle, printer.nozzleTarget, Celsius);
  else if (available && printer.nozzle > -999)
    format(fields.head, "Nozzle %.0f%s", printer.nozzle, Celsius);
  else put(fields.head, "Nozzle --");
  if (available && printer.bed > -999 && printer.bedTarget > -999)
    format(fields.bed, "Bed %.0f/%.0f%s", printer.bed, printer.bedTarget, Celsius);
  else if (available && printer.bed > -999)
    format(fields.bed, "Bed %.0f%s", printer.bed, Celsius);
  else put(fields.bed, "Bed --");
  if (available && printer.fan >= 0) format(fields.fan, "Fan %.0f%%", printer.fan * 100);
  else put(fields.fan, "Fan --");
  if (available && printer.z >= 0) format(fields.z, "Z %.2f mm", printer.z);
  else put(fields.z, "Z --");
  if (hasJob && printer.modelGrams >= 0)
    format(fields.printFilament, "Filament %.1f g", printer.modelGrams);
  else put(fields.printFilament, "Filament --");
  if (plugFresh && plug.watts >= 0)
    format(fields.printPower, "Plug %.1f W", plug.watts);
  else put(fields.printPower, "Plug --");
  enabled(fields.pauseButton, canPause);
  enabled(fields.resumeButton, paused && canCancel);
  enabled(fields.cancelButton, canCancel);
  if (printConfirm != PrintConfirm::Pause)
    iconCaption(fields.pauseButton, "Pause", {LV_SYMBOL_PAUSE, canPause ? onFill : green});
  iconCaption(fields.resumeButton, "Resume", {LV_SYMBOL_PLAY, paused && canCancel ? onFill : green});
  hidden(fields.pauseButton, paused);
  hidden(fields.resumeButton, !paused);
  if (printConfirm != PrintConfirm::Cancel) {
    caption(fields.cancelButton, hasJob && !printer.cancelReady ? "No job ID" : "Cancel print");
  }
}
void uiUpdateWork() {
  if (active != Work || backlightSleeping) return;
  const bool force = workViewDirty;
  workViewDirty = false;
  if (fields.medCount) {
    static int shownCount = -1;
    static int shownDoses[WORK_MED_MAX]{};
    if (force || shownCount != g_work.medCount) {
      format(lv_obj_get_child(fields.medCount, 0), "%d/day", g_work.medCount);
      shownCount = g_work.medCount;
    }
    for (int i = 0; i < WORK_MED_MAX; ++i) {
      const auto& med = g_work.meds[i];
      const int state = (med.hour * 60 + med.minute) * 8 + med.enabled * 4 + med.taken * 2 + (i < shownCount);
      if (!force && shownDoses[i] == state) continue;
      shownDoses[i] = state;
      hidden(fields.medRow[i], i >= shownCount);
      format(fields.medTime[i], "%02d:%02d", med.hour, med.minute);
      hidden(fields.medTaken[i], !med.taken);
      toggleState(fields.medToggle[i], med.enabled);
    }
    return;
  }
  static long shownMinute = -1, shownMove = -1, shownWaterDue = -1;
  static int shownSession = -1, shownWater = -1;
  const long minute = g_work.sitSec / 60;
  if (fields.workTime && (force || shownMinute != minute)) {
    shownMinute = minute;
    format(fields.workTime, "%02ld:%02ld", minute / 60, minute % 60);
    fitLargeNumber(fields.workTime);
  }
  const int session = g_work.running ? (g_work.paused ? 2 : 1) : 0;
  if (fields.workButton && (force || shownSession != session)) {
    shownSession = session;
    put(fields.workState, g_work.paused ? "Session paused" : "Work session");
    const int workButtonWidth = g_work.running ? 96 : 200;
    if (lv_obj_get_style_width(fields.workButton, LV_PART_MAIN) != workButtonWidth)
      lv_obj_set_width(fields.workButton, workButtonWidth);
    buttonColors(fields.workButton, g_work.running ? danger : green);
    iconCaption(fields.workButton, g_work.running ? "Stop" : "Start",
                g_work.running ? ColoredIcon{LV_SYMBOL_STOP, onFill} : ColoredIcon{LV_SYMBOL_PLAY, onFill});
    buttonColors(fields.workPause, g_work.paused ? green : surface);
    caption(fields.workPause, g_work.paused ? "Resume" : "Pause");
    hidden(fields.workPause, !g_work.running);
  }
  const int water = min(WORK_WATER_MAX, g_work.waterGlasses + g_work.pendingWaterGlasses);
  if (fields.water && (force || shownWater != water)) {
    shownWater = water;
    format(fields.water, "Water %d/%d", water, WORK_WATER_GOAL);
  }
  if (!fields.move) return;
  if (g_work.running) {
    const long moveLeft = g_work.snoozeMoveAt >= 0 ? g_work.snoozeMoveAt - g_work.sitSec : WORK_MOVE_EVERY_SEC - g_work.sinceMove;
    const long waterLeft = g_work.snoozeWaterAt >= 0 ? g_work.snoozeWaterAt - g_work.sitSec : WORK_WATER_EVERY_SEC - g_work.sinceWater;
    const long moveMinutes = (max(0L, moveLeft) + 59) / 60;
    const long waterMinutes = (max(0L, waterLeft) + 59) / 60;
    if (force || shownMove != moveMinutes)
      format(fields.move, "Move in %ld %s", moveMinutes, tr(moveMinutes == 1 ? "minute" : "minutes"));
    if (force || shownWaterDue != waterMinutes)
      format(fields.waterReminder, "Water in %ld min", waterMinutes);
    shownMove = moveMinutes;
    shownWaterDue = waterMinutes;
  } else if (force || shownMove != -1) {
    shownMove = shownWaterDue = -1;
    put(fields.move, "Move every 30 minutes");
    put(fields.waterReminder, "Water every hour");
  }
}

void uiSetWifi(const char* wifiName, const char* address, const char* password) {
  const char* name = wifiName && *wifiName ? wifiName : "Offline";
  const char* newIp = address && *address ? address : "--";
  wifiViewDirty |= strcmp(ssid, name) || strcmp(ip, newIp) || strcmp(setupPassword, password);
  strlcpy(ssid, name, sizeof(ssid));
  strlcpy(ip, newIp, sizeof(ip));
  if (strcmp(setupPassword, password) != 0) {
    strlcpy(setupPassword, password, sizeof(setupPassword));
    renderedHomeMinute = renderedHomeDate = -1;
  }
  if (active == Settings && view == View::Wifi) updateSettingsWifi();
  if (active == Settings && view == View::Update) updateSettingsOtaUrl();
  if (active == Home) uiUpdateClock();
}

void uiSetUpdateAvailable(bool available) {
  githubUpdateAvailable = available;
  if (active == Settings) caption(fields.githubUpdateButton, available ? "Install update" : "Check update");
}

void uiSetWifiStatus(const char* message) {
  if (strcmp(wifiStatus, message) == 0) return;
  strlcpy(wifiStatus, message, sizeof(wifiStatus));
  wifiViewDirty = true;
  updateSettingsWifi();
}

void uiSetUpdateStatus(const char* message, WebOtaState state) {
  webOtaState = state;
  strlcpy(updateStatus, message, sizeof(updateStatus));
  if (active == Settings && view == View::Update) updateSettingsUpdateStatus();
}
