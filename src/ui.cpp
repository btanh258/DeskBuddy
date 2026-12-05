#include "ui.h"
#include "nhat_quy_art.h"
#include "lunar_calendar.h"
#include "ui_icons.h"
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
LV_FONT_DECLARE(desk_clock_68)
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
constexpr int bodyTop = 45;
constexpr int contentTop = 60, touchHeight = 44, actionHeight = 36, footerY = 194;
constexpr int cardRadius = 5, dialogRadius = 7, rowHeight = 52;
constexpr int rowIconInset = 10, rowTextInset = 40;
constexpr int printerMetricsCenter = 159;
constexpr int layerTextWidth = 113;
constexpr int timeLeftTextWidth = 114;

enum Page { Home, Lights, Printer, Work, Timer, Settings, PageCount };
enum class View { Main, Menu, WeatherSummary, Weather, Purifier, Hourly, Daily, Bulb, BulbPresets, BulbTimer, Terrarium, FishTank, Plug, PrintDetails, PrintJob, PrintStatus,
                  WorkReminders, Medicine, Stopwatch, Alarms, Presets, Display, Wifi, Update, System, Language, ForecastModelSettings };
constexpr bool isTimerTab(View tab) {
  return tab == View::Main || tab == View::Stopwatch || tab == View::Alarms;
}
const char* const pageNames[] = {"Home", "Devices", "3D Printer", "Work", "Timer", "Settings"};
static_assert(sizeof(pageNames) / sizeof(pageNames[0]) == PageCount);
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
  SleepToggle, SleepTime, SleepOptions, SleepAction, SleepDismiss, SetForecastModel, ToggleCalendar, DismissConfirm, AcceptConfirm, OpenView, OpenPage
};
static_assert(OpenPage < 64 && PageCount <= 8);
enum class PrintConfirm { None, Pause, Cancel };
constexpr uint32_t PrintConfirmMs = 5000;
constexpr int bulbOffDelayCount = sizeof(BulbOffDelays) / sizeof(BulbOffDelays[0]);
constexpr int weatherContentTop = 85;
constexpr int weatherContentHeight = height - margin - weatherContentTop;
constexpr int weatherTabWidth = (contentWidth - margin) / 2;
constexpr int hourColumnWidth = contentWidth / 8, dayColumnWidth = contentWidth / 7;
constexpr int HourBarBottom = 92, HourBarMaxHeight = 62;
constexpr int dayHighY = 30, dayLowY = 91, dayGlyphWidth = 34, dayGlyphHeight = 27;

constexpr int AwakeSeconds[] = {5, 10, 15, 30, 0};
constexpr int AwakeModeCount = sizeof(AwakeSeconds) / sizeof(AwakeSeconds[0]);
constexpr char Celsius[] = "\xC2\xB0" "C";
constexpr char TempCelsius[] = "Temp \xC2\xB0" "C";
constexpr const char* weekdays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

struct Fields {
  lv_obj_t *clock, *date, *temp, *weather, *weatherArt, *location, *air, *airPill, *forecastTitle;
  lv_obj_t *lunar, *weekday, *rainChance, *nextHour[4], *nextTemp[4], *nextArt[4];
  lv_obj_t *weatherValue[4];
  lv_obj_t *purifierName, *purifierPm, *purifierStatus, *purifierTemp, *purifierHumidity, *purifierFilter;
  lv_obj_t *hour[8], *hourRain[8], *hourValue[8], *bar[8], *day[7], *dayHigh[7], *dayLow[7], *dayGlyph[7];
  lv_obj_t *countdown, *cdButton, *cdState, *cdClear, *stopwatch, *stopwatchFraction, *swButton, *alarm[2], *alarmToggle[2];
  lv_obj_t *device[DeviceCount], *lightStatus[DeviceCount], *switchConnection;
  lv_obj_t *bright, *tempSlider, *power, *currentAmps, *plugReason, *plugTemps, *lightPreset[5];
  lv_obj_t *bulbTimerStatus, *bulbDelay[bulbOffDelayCount], *bulbCancelTimer;
  lv_obj_t *printerState, *file, *printProgress, *progressBar, *layer, *head, *bed;
  lv_obj_t *fan, *z, *printTime, *printLeft, *printPower, *printFinish, *printFilament, *printMessage;
  lv_obj_t *pauseButton, *resumeButton, *cancelButton, *printMetrics, *printUnavailable;
  lv_obj_t *wifi, *ip, *wifiDetail, *wifiSetupButton, *status, *brightnessValue, *otaUrl, *githubUpdateButton;
  lv_obj_t *workTime, *workState, *workButton, *workPause;
  lv_obj_t *waterTicks[8], *water, *move, *waterReminder, *medCount, *medRow[WORK_MED_MAX];
  lv_obj_t *medTime[WORK_MED_MAX], *medToggle[WORK_MED_MAX], *medTaken[WORK_MED_MAX];
} fields;

Page active = Home;
View view = View::Main;
View timerTab = View::Main;
View menuReturn = View::Main;
View bulbTimerReturn = View::Bulb;
int pendingPage = -1;
bool showLunar = false;
bool rain = false, rebuild = false;
bool githubUpdateAvailable = false;
int reminderKind = 0, reminderSlot = -1;
int awakeMode = AwakeModeCount - 1;
bool backlightSleeping = false, touchDown = false, wakingTouch = false;
bool deviceTouchMoved = false;
lv_obj_t* deviceTouchOrigin = nullptr;
uint32_t lastTouchAt = 0, backlightOffAt = 0;
uint32_t lastNightActivityAt = 0;
PlugOffState plugConfirmation = PlugOffState::Blocked;
bool printerOfflineNotified = false;
PrintConfirm printConfirm = PrintConfirm::None;
uint32_t printConfirmAt = 0, printConfirmSession = 0;
uint32_t plugArmedAt = 0, tickAt = 0;
uint32_t toastAt = 0;
bool printerRenderedFresh = false, weatherRenderedFresh = false, aqiRenderedFresh = false;
bool plugPowerRenderedFresh = false;
long stopwatchRenderedHundredths = -1;
uint32_t stopwatchPaintAt = 0;
WeatherData weatherData;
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
lv_obj_t* confirmationDialog = nullptr;
lv_obj_t* forecastHeaderButton = nullptr;
bool purifierPowerPending = false;
uint8_t tuyaPending = 0;
// Break countdown inside the reminder dialog (eye 20 s, move 5 min).
lv_obj_t* reminderAction = nullptr;  // the dialog's primary button
lv_obj_t* idlePowerMessage = nullptr;
uint32_t idlePowerPromptShown = 0;
struct Notice {
  int kind, slot, day;
  std::string title, message;
  bool audible;
  bool counting = false, finished = false;
  uint32_t started = 0, duration = 0;
};
// Keep only the front notice rendered. Older ones use no LVGL objects.
std::list<Notice> notices;
NotificationWake notificationWake;
constexpr uint32_t ReminderWakeMs = 30000;
constexpr uint32_t ToastVisibleMs = 2000;
bool alarmRinging = false;

bool alarmKind(int kind) { return kind == 5 || kind == 6; }
bool medicineKind(int kind) { return kind == 4 || kind == MissedMedicineReminder; }

void wakeForNotice(uint32_t holdMs, uint32_t now = millis()) {
  if (holdMs) notificationWake.start(now, holdMs);
  lastTouchAt = now;
  if (backlightSleeping) {
    backlightSleeping = false;
    panelBacklight(displayBrightness);
  }
}
void renderNotice(bool arriving);
void clearToast();
bool breakCounting = false;          // a break countdown is running
bool breakFinished = false;          // countdown reached 0; button shows "Done"
uint32_t breakStartedAt = 0, breakDurationMs = 0;
uint32_t breakLastShown = 0;         // last whole second shown on the button

enum class TimeEdit { Alarm, Medicine, SleepStart, SleepEnd };
lv_obj_t *timeEditor = nullptr, *editTimeLabel = nullptr, *editTimeSave = nullptr;
lv_obj_t* sleepActions = nullptr;
TimeEdit editKind = TimeEdit::Alarm;
int editSlot = -1;
int draftMinute = 0;
bool countdownPaused = false, undoRunning = false, undoPaused = false;
long undoSeconds = 0;
uint32_t undoAt = 0;
constexpr uint32_t UndoWindowMs = 5000;

void interact(lv_event_t* event);
void closeSleepActions();
enum class WeatherGlyph {
  None, Sun, MostlyClear, PartlyCloudy, MostlyCloudy, Fog, Drizzle, Rain, FreezingRain, HeavyRain,
  Flurries, HeavySnow, SnowGrains, SnowShowers, Storm
};
WeatherGlyph dayGlyphs[7] = {};
WeatherGlyph nextGlyphs[4] = {};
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
  auto* backdrop = box(lv_layer_top(), 0, 0, width, height, surface);
  lv_obj_add_flag(backdrop, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(backdrop, LV_OBJ_FLAG_GESTURE_BUBBLE);
  lv_obj_set_style_bg_opa(backdrop, LV_OPA_COVER, 0);
  return backdrop;
}

lv_obj_t* dialogFrame(lv_obj_t* parent, int x, int y, int w, int h, Ink accent) {
  auto* dialog = box(parent, x, y, w, h, canvas, dialogRadius);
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
  lv_label_set_long_mode(object, LV_LABEL_LONG_DOT);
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

void putParagraph(lv_obj_t* object, const char* value, bool translate = true) {
  if (!object) return;
  char compact[160];
  snprintf(compact, sizeof(compact), "%s", translate ? tr(value) : value);
  for (char* ch = compact; *ch; ++ch) {
    if (*ch == '\n' || *ch == '\r' || *ch == '\t') *ch = ' ';
  }
  if (strcmp(lv_label_get_text(object), compact) == 0) return;
  lv_point_t size;
  const auto w = lv_obj_get_style_width(object, LV_PART_MAIN);
  const auto h = lv_obj_get_style_height(object, LV_PART_MAIN);
  const auto* font = uiFont(&lv_font_montserrat_14);
  int spacing = 0;
  lv_txt_get_size(&size, compact, font, spacing, 0, w, LV_TEXT_FLAG_NONE);
  if (size.y > h) {
    font = uiFont(&lv_font_montserrat_12);
    lv_txt_get_size(&size, compact, font, spacing, 0, w, LV_TEXT_FLAG_NONE);
    if (size.y > h) spacing = -1;
  }
  if (lv_obj_get_style_text_font(object, LV_PART_MAIN) != font)
    lv_obj_set_style_text_font(object, font, 0);
  if (lv_obj_get_style_text_letter_space(object, LV_PART_MAIN) != spacing)
    lv_obj_set_style_text_letter_space(object, spacing, 0);
  lv_label_set_text(object, compact);
}

template <typename... Args>
void format(lv_obj_t* object, const char* fmt, Args... args) {
  char buffer[112];
  snprintf(buffer, sizeof(buffer), tr(fmt), args...);
  putRaw(object, buffer);
}

constexpr ColoredIcon menuIcon{LV_SYMBOL_BARS, accent}, backIcon{LV_SYMBOL_LEFT, accent};
constexpr ColoredIcon soundIcon{LV_SYMBOL_VOLUME_MID, purple}, wifiIcon{LV_SYMBOL_WIFI, blue};
constexpr ColoredIcon updateIcon{LV_SYMBOL_DOWNLOAD, amber}, bellIcon{LV_SYMBOL_BELL, amber};
constexpr ColoredIcon eyeIcon{LV_SYMBOL_EYE_OPEN, accent}, waterIcon{LV_SYMBOL_TINT, blue};
constexpr ColoredIcon languageIcon{LV_SYMBOL_KEYBOARD, accent};

void iconText(lv_obj_t* field, const char* value, ColoredIcon icon) {
  const auto ink = lv_obj_has_state(lv_obj_get_parent(field), LV_STATE_DISABLED) ? muted : icon.rgb;
  lv_label_set_recolor(field, true);
  format(field, "#%06lX %s# %s", static_cast<unsigned long>(night ? tones[ink].night : tones[ink].day), icon.symbol, tr(value));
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
    default: break;
  }
  color(object, fill);
  color(object, pressed, LV_STATE_PRESSED);
  textColor(object, foreground);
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
  lv_slider_set_range(object, lo, 100);
  lv_slider_set_value(object, value, LV_ANIM_OFF);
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
  const auto* fractionFont = &lv_font_montserrat_28;
  auto* timeFont = &lv_font_montserrat_48;
  const int fractionWidth = timerDigitsWidth(fractionFont, 2, '.', 1);
  const int colons = seconds >= 3600 ? 2 : 1;
  const int digits = static_cast<int>(strlen(time)) - colons;
  int timeWidth = timerDigitsWidth(timeFont, digits, ':', colons);
  if (timeWidth + fractionWidth > contentWidth) {
    timeFont = &lv_font_montserrat_28;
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
      ? &lv_font_montserrat_48 : &lv_font_montserrat_28;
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
  const bool hourly = view==View::WeatherSummary;
  bool moon=moonWeather && view!=View::Daily;
  if (hourly) for (int i=0;i<4;++i) {
    if (lv_event_get_target(event)==fields.nextArt[i]) moon=nightWeatherAt(weatherData.nextHours[i].hour);
  }
  const lv_img_dsc_t* lineIcon=nullptr;
  if (glyph==WeatherGlyph::Sun || glyph==WeatherGlyph::MostlyClear)
    lineIcon=moon ? &nhat_quy::iconMoon : &nhat_quy::iconSun;
  else if (glyph==WeatherGlyph::PartlyCloudy || glyph==WeatherGlyph::MostlyCloudy) lineIcon=&nhat_quy::iconCloud;
  else if (glyph==WeatherGlyph::Drizzle || glyph==WeatherGlyph::Rain) lineIcon=&nhat_quy::iconRain;
  if (lineIcon) {
    lv_area_t bounds,area;
    lv_obj_get_coords(lv_event_get_target(event),&bounds);
    const int x=bounds.x1+(lv_area_get_width(&bounds)-24)/2;
    const int y=bounds.y1+(lv_area_get_height(&bounds)-24)/2;
    lv_area_set(&area,x,y,x+23,y+23);
    lv_draw_img_dsc_t style;
    lv_draw_img_dsc_init(&style);
    style.recolor=pigment(accent);
    style.recolor_opa=LV_OPA_COVER;
    lv_draw_img(lv_event_get_draw_ctx(event),&style,&area,lineIcon);
    return;
  }
  if (const auto* icon = suppliedWeatherIcon(glyph)) {
    lv_area_t bounds;
    lv_obj_get_coords(lv_event_get_target(event), &bounds);
    const int height = lv_area_get_height(&bounds);
    if (height == dayGlyphHeight) drawWeatherSprite(lv_event_get_draw_ctx(event), bounds, 27, icon->forecast, moonWeather);
    else if (height < 35) drawWeatherSprite(lv_event_get_draw_ctx(event), bounds, 27, icon->forecast, moon);
    else if (height == 35) drawWeatherSprite(lv_event_get_draw_ctx(event), bounds, 35, icon->overview, moonWeather);
    else drawWeatherSprite(lv_event_get_draw_ctx(event), bounds, 44, icon->home, moonWeather);
  }
}

lv_obj_t* art(lv_obj_t* parent, const lv_img_dsc_t& picture, int x, int y, Ink ink = accent) {
  auto* image = lv_img_create(parent);
  lv_obj_remove_style_all(image);
  lv_obj_clear_flag(image, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
  lv_img_set_src(image, &picture);
  lv_obj_set_style_img_recolor(image, pigment(ink), 0);
  if (picture.header.cf == LV_IMG_CF_ALPHA_4BIT) lv_obj_set_style_img_recolor_opa(image, LV_OPA_COVER, 0);
  position(image, parent, x, y);
  return image;
}

lv_obj_t* illustrate(lv_obj_t* parent, int x, int y, Artwork key, Ink ink = accent) {
  using namespace nhat_quy;
  static const lv_img_dsc_t* const glyphs[] = {&iconHome, &iconDevices, &iconDevices, &iconLeaf,
      &iconFish, &iconPlug, &iconPrinter, &iconStack, &iconWork, &iconClock, &iconTimer, &iconWater,
      &iconCloud, &iconPrinter, &iconMeds, &iconMove, &iconSun, &iconAir, &iconSettings};
  static_assert(sizeof(glyphs)/sizeof(glyphs[0]) == static_cast<int>(Artwork::System)+1);
  return art(parent,*glyphs[static_cast<int>(key)],x+2,y+2,ink);
}

void symbolLabel(lv_obj_t* parent, int x, int y, int w, const lv_font_t* font, ColoredIcon icon) {
  auto* symbol = label(parent, icon.symbol, x, y, w, font, icon.rgb, LV_TEXT_ALIGN_CENTER);
  textColor(symbol, icon.rgb);
}

void iconLabel(lv_obj_t* parent, int x, int y, ColoredIcon icon) {
  const auto* font = &lv_font_montserrat_20;
  symbolLabel(parent, x, y + (28 - font->line_height) / 2, 28, font, icon);
}

const lv_img_dsc_t& pageArt(Page page) {
  using namespace nhat_quy;
  static const lv_img_dsc_t* const icons[] = {&iconHome, &iconDevices, &iconPrinter, &iconWork, &iconTimer, &iconSettings};
  return *icons[page];
}

lv_obj_t* navigationIcon(lv_obj_t* parent, int x, int y, int w, int h, View to, const lv_img_dsc_t& icon) {
  auto* target = box(parent, x, y, w, h, canvas);
  lv_obj_set_style_bg_opa(target, LV_OPA_TRANSP, 0);
  lv_obj_add_flag(target, LV_OBJ_FLAG_CLICKABLE);
  bind(target, LV_EVENT_CLICKED, OpenView, static_cast<int>(to));
  art(target, icon, (w-24)/2, (h-24)/2, text);
  return target;
}

void alignButtonText(lv_obj_t* object, const char* title, int w) {
  auto* name = lv_obj_get_child(object, 0);
  const int labelWidth = w - rowTextInset - 4;
  lv_label_set_long_mode(name, LV_LABEL_LONG_CLIP);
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
  auto* tab = viewButton(title, x, 46, w, 34, target, canvas);
  auto* titleLabel = lv_obj_get_child(tab,0);
  lv_obj_set_style_text_font(titleLabel,uiFont(&lv_font_montserrat_14),0);
  textColor(titleLabel,view==target ? accent : muted);
  box(tab,0,31,w,view==target ? 3 : 1,view==target ? accent : raised);
}

void header(const char* title, bool back = false) {
  const bool detail = view == View::Hourly || view == View::Daily;
  const View previous = view == View::Menu ? menuReturn : detail ? View::Weather :
      view == View::Weather ? View::WeatherSummary : view == View::Language ? View::System :
      view == View::BulbPresets ? View::Bulb : view == View::BulbTimer ? bulbTimerReturn : View::Main;
  lv_obj_clean(headerPanel);
  forecastHeaderButton = nullptr;
  if (back) navigationIcon(headerPanel, 0, 0, 36, 43, previous, nhat_quy::iconBack);
  label(headerPanel, title, back ? 38 : 12, 7, view == View::Hourly ? 155 : 236, &lv_font_montserrat_20);
  if (!back) for (int i = 0; i < PageCount; ++i)
    box(headerPanel, 13+i*9, 37, i==active ? 7 : 4, 2, i==active ? accent : raised);
  if (view != View::Menu) navigationIcon(headerPanel, 277, 0, 43, 43, View::Menu, nhat_quy::iconMenu);
  box(headerPanel, 12, 44, 296, 1, raised);
  if (view == View::Hourly)
    forecastHeaderButton = button(headerPanel, TempCelsius, 190, 3, 82, 37, ForecastMode);
}

void buildMenu() {
  header("Menu", true);
  for (int i = 0; i < PageCount; ++i) {
    auto* item = button(body, "", 12+(i%3)*100, 53+(i/3)*90, 96, 83, OpenPage, i,
                        i == active ? selectedSurface : surface);
    auto* name = lv_obj_get_child(item, 0);
    lv_obj_set_style_text_font(name, uiFont(&lv_font_montserrat_14), 0);
    lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(name, LV_ALIGN_BOTTOM_LEFT, 7, -10);
    put(name,pageNames[i]);
    art(item,pageArt(static_cast<Page>(i)),10,11);
  }
}

void buildWeatherOverview() {
  header("Weather", true);
  fields.weatherArt = box(body,10,55,44,35,canvas);
  lv_obj_add_event_cb(fields.weatherArt,drawWeatherGlyph,LV_EVENT_DRAW_MAIN,&homeGlyph);
  fields.temp=label(body,"--",53,52,90,&lv_font_montserrat_28);
  fields.weather=label(body,"",143,51,166,&lv_font_montserrat_16);
  fields.location=label(body,"",143,74,166,&desk_font_vi_12,muted);
  box(body,13,104,294,1,raised);
  const char* names[]={"Feels like","Rain chance","Humidity","Wind"};
  for (int i=0;i<4;++i) {
    const int x=13+74*i;
    label(body,names[i],x,110,73,&lv_font_montserrat_12,muted);
    fields.weatherValue[i]=label(body,"--",x,132,74,&lv_font_montserrat_16);
  }
  fields.airPill=box(body,12,161,296,27,canvas);
  fields.air=label(fields.airPill,"AQI --",4,3,286,&lv_font_montserrat_14,blue);
  viewButton("24 hours",12,194,145,36,View::Hourly);
  viewButton("7 days",162,194,146,36,View::Daily);
}

void buildPurifier() {
  header("Purifier", true);
  fields.purifierName=label(body,purifierData.name,13,50,294,&lv_font_montserrat_16);
  fields.purifierPm=label(body,"--",11,78,97,&lv_font_montserrat_48);
  label(body,"ug/m3",110,107,80,&lv_font_montserrat_14,muted);
  art(body,nhat_quy::iconAir,248,89);
  label(body,"Indoor PM2.5",13,141,158,&lv_font_montserrat_14,muted);
  fields.purifierStatus=button(body,"",174,129,133,36,NetAction,AirPurifier,surface);
  box(body,13,172,294,1,raised);
  lv_obj_t** values[] = {&fields.purifierTemp, &fields.purifierHumidity, &fields.purifierFilter};
  const char* names[] = {"Room temp", "Humidity", "Filter left"};
  for (int i = 0; i < 3; ++i) {
    auto* metric = box(body, 6 + i * 100, 178, 99, 55, canvas);
    label(metric, names[i], 8, 5, 82, &lv_font_montserrat_12, muted);
    *values[i] = label(metric, "--", 8, 23, 82, &lv_font_montserrat_20);
  }
}

bool isClockFace() {
  return active == Home && (view == View::Main || view == View::WeatherSummary);
}

void buildClockFace() {
  auto* page = box(body, 0, bodyTop, width, height, canvas);
  const bool home = view == View::Main;
  if (home) {
    art(page, night ? nhat_quy::brandNight : nhat_quy::brandDay, 10, 7);
    navigationIcon(page, 277, 0, 43, 43, View::Menu, nhat_quy::iconMenu);
    box(page, 12, 44, 296, 1, raised);
    art(page, night ? nhat_quy::dialNight : nhat_quy::dialDay, 194, 54);
    fields.weekday = label(page, "", 14, 54, 176, &lv_font_montserrat_14, accent);
    fields.clock = label(page, "--:--", 10, 89, 185, &desk_clock_68);
    lv_obj_set_style_text_letter_space(fields.clock,-4,0);
    lv_label_set_long_mode(fields.clock,LV_LABEL_LONG_CLIP);
    fields.date = label(page, "", 14, 148, 182, &lv_font_montserrat_16);
    fields.lunar = label(page, "", 14, 148, 182, &lv_font_montserrat_16);
    auto* calendar = box(page, 6, 47, 187, 133, canvas);
    lv_obj_set_style_bg_opa(calendar, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(calendar, LV_OBJ_FLAG_CLICKABLE);
    bind(calendar, LV_EVENT_CLICKED, ToggleCalendar, 0);
    auto* footer = box(page, 0, 186, width, 54, surface);
    lv_obj_add_flag(footer, LV_OBJ_FLAG_CLICKABLE);
    bind(footer, LV_EVENT_CLICKED, OpenView, static_cast<int>(View::WeatherSummary));
    box(footer, 0, 0, width, 1, raised);
    fields.weatherArt = box(footer, 2, 5, 44, 44, surface);
    lv_obj_add_event_cb(fields.weatherArt, drawWeatherGlyph, LV_EVENT_DRAW_MAIN, &homeGlyph);
    fields.temp = label(footer, "--", 47, 10, 64, &lv_font_montserrat_28);
    fields.weather = label(footer, "", 111, 3, 166, &lv_font_montserrat_16);
    fields.location = label(footer, "", 111, 29, 166, &desk_font_vi_12, muted);
    art(footer, nhat_quy::iconNext, 286, 16);
  } else {
    navigationIcon(page, 0, 0, 36, 43, View::Main, nhat_quy::iconBack);
    label(page, "Next four hours", 38, 7, 235, &lv_font_montserrat_20);
    navigationIcon(page, 277, 0, 43, 43, View::Menu, nhat_quy::iconMenu);
    box(page, 12, 44, 296, 1, raised);
    fields.weatherArt = box(page, 10, 53, 44, 44, canvas);
    lv_obj_add_event_cb(fields.weatherArt, drawWeatherGlyph, LV_EVENT_DRAW_MAIN, &homeGlyph);
    fields.temp = label(page, "--", 53, 52, 89, &lv_font_montserrat_28);
    fields.weather = label(page, "", 143, 49, 163, &lv_font_montserrat_16);
    fields.location = label(page, "", 143, 71, 163, &desk_font_vi_12, muted);
    fields.rainChance = label(page, "", 13, 91, 272, &lv_font_montserrat_12, blue);
    for (int i=0; i<4; ++i) {
      const int x=13+75*i;
      box(page,x,115,67,1,raised);
      fields.nextHour[i]=label(page,"--",x,118,67,&lv_font_montserrat_12,muted);
      fields.nextArt[i]=box(page,x,135,26,27,canvas);
      lv_obj_add_event_cb(fields.nextArt[i],drawWeatherGlyph,LV_EVENT_DRAW_MAIN,&nextGlyphs[i]);
      fields.nextTemp[i]=label(page,"--",x,163,67,&lv_font_montserrat_20);
    }
    button(page,"Clock face",12,194,145,36,OpenView,static_cast<int>(View::Main));
    button(page,"Details",162,194,146,36,OpenView,static_cast<int>(View::Weather),green);
  }
}

void buildHome() {
  if (view == View::Weather) {
    buildWeatherOverview();
    return;
  }
  if (view == View::Hourly || view == View::Daily) {
    const bool hourly = view == View::Hourly;
    header("Forecast", true);
    viewTab("24 hours", margin, weatherTabWidth, View::Hourly);
    viewTab("7 days", margin + weatherTabWidth + margin, weatherTabWidth, View::Daily);
    auto* chart = box(body, margin, weatherContentTop, contentWidth, weatherContentHeight, canvas);
    if (hourly) {
      for (int i = 0; i < 8; ++i) {
        const int x = hourColumnWidth * i;
        fields.hourValue[i] = label(chart, "--", x, 8, hourColumnWidth,
                                    &lv_font_montserrat_14, text, LV_TEXT_ALIGN_CENTER);
        fields.bar[i] = box(chart, x + (hourColumnWidth - 16) / 2, HourBarBottom - 2, 16, 2, amber, 3);
        fields.hour[i] = label(chart, "--", x, HourBarBottom + 3, hourColumnWidth,
                               &lv_font_montserrat_14, muted, LV_TEXT_ALIGN_CENTER);
      }
      for (int i=0;i<8;++i) fields.hourRain[i]=label(chart,"--",hourColumnWidth*i,119,hourColumnWidth,
                                                       &lv_font_montserrat_12,blue,LV_TEXT_ALIGN_CENTER);
      fields.forecastTitle = forecastHeaderButton;
    } else {
      label(chart,"High / Low",6,124,290,&lv_font_montserrat_12,muted);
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

  buildClockFace();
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
    header("Add time", true);
    fields.countdown = label(body,"--:--",12,56,296,&lv_font_montserrat_48);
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
  const char* names[] = {"Countdown", "Stopwatch", "Alarms"};
  for (int i = 0; i < 3; ++i) {
    viewTab(names[i], margin + 104 * i, 96, modes[i]);
  }
  if (view == View::Alarms) {
    for (int i = 0; i < 2; ++i) {
      const int y=86+70*i;
      label(body,i==0 ? "Alarm 1" : "Alarm 2",14,y,174,&lv_font_montserrat_12,muted);
      fields.alarm[i]=timeButton(body,12,y+16,165,46,AlarmTime,i,&lv_font_montserrat_28);
      auto* target=lv_obj_get_parent(fields.alarm[i]);
      buttonColors(target,canvas);
      lv_obj_set_style_text_align(fields.alarm[i],LV_TEXT_ALIGN_LEFT,0);
      fields.alarmToggle[i]=button(body,"Off",230,y+12,76,41,AlarmToggle,i);
      if (!i) box(body,13,y+65,294,1,raised);
    }
  } else if (view == View::Stopwatch) {
    fields.stopwatch = label(body, "00:00", margin, 114, contentWidth, &lv_font_montserrat_48,
                             text, LV_TEXT_ALIGN_RIGHT);
    fields.stopwatchFraction = label(body, "", margin, 114, contentWidth, &lv_font_montserrat_28,
                                    text, LV_TEXT_ALIGN_LEFT);
    lv_label_set_long_mode(fields.stopwatch, LV_LABEL_LONG_CLIP);
    lv_label_set_long_mode(fields.stopwatchFraction, LV_LABEL_LONG_CLIP);
    button(body, "Reset", margin, footerY, 148, actionHeight, StopwatchClear);
    fields.swButton = button(body, "Start", 164, footerY, 148, actionHeight, StopwatchToggle, 0, green);
  } else {
    fields.countdown = label(body, "--:--", margin, 95, contentWidth, &lv_font_montserrat_48,
                             text, LV_TEXT_ALIGN_CENTER);
    viewButton("Time", margin, footerY, 94, actionHeight, View::Presets, surface, {LV_SYMBOL_PLUS, green});
    fields.cdState = label(body, "", margin, 155, contentWidth, &lv_font_montserrat_14, muted, LV_TEXT_ALIGN_CENTER);
    fields.cdClear = button(body, "Cancel", 110, footerY, 96, actionHeight, CountdownClear);
    fields.cdButton = button(body, "Start", 214, footerY, 98, actionHeight, CountdownToggle, 0, green);
  }
}

void deviceButton(Device device, int y) {
  const auto& tile=deviceTiles[device];
  auto* row=viewButton("",12,y,296,37,tile.options,canvas);
  illustrate(row,0,4,tile.icon);
  auto* name=lv_obj_get_child(row,0);
  lv_obj_set_width(name,146);
  lv_obj_set_style_text_align(name,LV_TEXT_ALIGN_LEFT,0);
  lv_obj_align(name,LV_ALIGN_LEFT_MID,35,0);
  put(name,tile.title);
  if (device==AirPurifier) fields.purifierName=name;
  art(row,nhat_quy::iconNext,271,7);
  if (device!=AirPurifier) box(row,0,36,296,1,raised);
  auto* toggle=button(row,"",186,2,86,32,NetAction,device,surface,{},LV_EVENT_SHORT_CLICKED);
  fields.device[device]=toggle;
  fields.lightStatus[device]=lv_obj_get_child(toggle,0);
  lv_obj_set_style_text_font(fields.lightStatus[device],uiFont(&lv_font_montserrat_12),0);
  bind(toggle,LV_EVENT_LONG_PRESSED,OpenView,static_cast<int>(tile.options));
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
    header(deviceTiles[device].title, true);
    auto* card = box(body, 12, 58, 296, 125, canvas);
    illustrate(card,0,10,deviceTiles[device].icon);
    label(card, "LAN connection", 0, 96, 280, &lv_font_montserrat_14, muted);
    fields.switchConnection = label(card, "Offline", 0, 58, 280,
                                    vietnamese() ? &lv_font_montserrat_20 : &lv_font_montserrat_28);
    fields.device[device] = button(body, "Offline", margin, footerY, contentWidth, actionHeight, NetAction, device);
    fields.lightStatus[device] = lv_obj_get_child(fields.device[device], 0);
    return;
  }
  if (view == View::BulbTimer) {
    header("Bulb off timer", true);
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
                                   touchHeight, BulbOffDelay);
    return;
  }
  if (view == View::Bulb || view == View::BulbPresets) {
    const bool presets = view == View::BulbPresets;
    header(presets ? "Bulb presets" : "Bedroom options", true);
    if (presets) {
      const char* names[] = {"Warm", "Cool", "Red", "Green", "Blue"};
      constexpr Ink colors[] = {warmWhite, coolWhite, danger, greenPressed, blue};
      for (int i = 0; i < 5; ++i) {
        const bool whiteTone = i < 2;
        const int columns = whiteTone ? 2 : 3;
        const int w = (contentWidth - (columns - 1) * margin) / columns;
        const int column = whiteTone ? i : i - 2;
        fields.lightPreset[i] = button(body, names[i], margin + column * (w + margin),
                                       whiteTone ? contentTop : contentTop + 60, w, rowHeight,
                                       LightPreset, i, surface);
        box(fields.lightPreset[i],6,(rowHeight-9)/2,9,9,colors[i],LV_RADIUS_CIRCLE);
        auto* value=lv_obj_get_child(fields.lightPreset[i],0);
        lv_obj_set_style_text_font(value,uiFont(&lv_font_montserrat_12),0);
        lv_obj_set_width(value,w-20);
        lv_obj_align(value,LV_ALIGN_CENTER,7,0);
      }
    } else {
      fields.brightnessValue = label(body, "Brightness --", 12, 61, 296);
      fields.bright = slider(body, 25, 91, 270, 0, 50, Brightness);
      label(body, "White tone", 12, 119, 296);
      fields.tempSlider = slider(body, 25, 149, 270, 0, 50, Temperature);
    }
    viewButton(presets ? "Adjust" : "Presets", margin, footerY, 96, actionHeight,
               presets ? View::Bulb : View::BulbPresets, surface,
               {presets ? LV_SYMBOL_LEFT : LV_SYMBOL_RIGHT, green});
    viewButton("Off timer", 112, footerY, 96, actionHeight, View::BulbTimer, surface);
    fields.device[Bedroom] = button(body, "Offline", 216, footerY, 96, actionHeight, NetAction, Bedroom);
    fields.lightStatus[Bedroom] = lv_obj_get_child(fields.device[Bedroom], 0);
    const auto* font = uiFont(&lv_font_montserrat_12);
    lv_obj_set_style_text_font(fields.lightStatus[Bedroom], font, 0);
    lv_obj_set_height(fields.lightStatus[Bedroom], font->line_height);
    return;
  }
  if (view == View::Plug) {
    header("Printer plug", true);
    fields.plugReason=label(body,"",13,53,294,&lv_font_montserrat_20);
    label(body,"Power",13,89,137,&lv_font_montserrat_12,muted);
    label(body,"Current",158,89,146,&lv_font_montserrat_12,muted);
    fields.power=label(body,"--",13,108,138,&lv_font_montserrat_20);
    fields.currentAmps=label(body,"--",158,108,146,&lv_font_montserrat_20);
    box(body,13,137,294,1,raised);
    fields.plugTemps=label(body,"",13,143,294,&lv_font_montserrat_14);
    label(body,"Idle, heaters off, both at 40°C or below.",13,169,294,&lv_font_montserrat_12,muted);
    fields.device[PrinterPlug] = button(body, "Offline", margin, footerY, contentWidth, actionHeight, NetAction, PrinterPlug);
    fields.lightStatus[PrinterPlug] = lv_obj_get_child(fields.device[PrinterPlug], 0);
    return;
  }
  header(pageNames[Lights]);
  for (int i=0;i<DeviceCount;++i) deviceButton(static_cast<Device>(i),47+38*i);
}

void buildPrinter() {
  if (view == View::PrintDetails || view == View::PrintJob || view == View::PrintStatus) {
    header("Print details", true);
    viewTab("Metrics", margin, 96, View::PrintDetails);
    viewTab("Job", 112, 96, View::PrintJob);
    viewTab("Status", 216, 96, View::PrintStatus);

    if (view == View::PrintDetails) {
      auto* metrics = box(body, margin, 94, contentWidth, 90, canvas);
      fields.printMetrics = metrics;
      fields.printUnavailable = label(body, "", 14, 114, 292);
      lv_obj_t** values[]={&fields.head,&fields.bed,&fields.fan,&fields.z,&fields.printFilament,&fields.printFinish};
      const char* names[]={"Nozzle","Bed","Fan","Z","Filament","Finish"};
      for(int i=0;i<6;++i){
        const int x=5+99*(i%3), y=47*(i/3);
        label(metrics,names[i],x,y,96,&lv_font_montserrat_12,muted);
        *values[i]=label(metrics,"--",x,y+16,97,&lv_font_montserrat_14);
      }
    } else if (view == View::PrintJob) {
      label(body,"File",13,91,292,&lv_font_montserrat_12,muted);
      box(body,13,146,294,1,raised);
      fields.printTime = label(body, "", 14, 158, 143, &lv_font_montserrat_14);
      fields.printPower = label(body, "", 164, 158, 142, &lv_font_montserrat_14, text, LV_TEXT_ALIGN_RIGHT);
      fields.file = paragraph(body,13,110,294,35,text);
    } else {
      art(body,nhat_quy::iconPrinter,13,98);
      fields.printerState=label(body,"",49,98,255,&lv_font_montserrat_20);
      fields.printMessage = paragraph(body, 14, 124, 292, 60, muted);
    }
    fields.cancelButton = button(body, "Cancel print", margin, footerY, contentWidth, actionHeight,
                                 PrinterCancel, 0, surface);
    return;
  }
  header(pageNames[Printer]);
  fields.printerState = label(body,"Offline",13,51,198,&lv_font_montserrat_14,accent);
  art(body,night ? nhat_quy::pressNight : nhat_quy::pressDay,211,55);
  fields.printProgress=label(body,"--",10,74,190,&lv_font_montserrat_48);
  fields.layer=wrappedLabel(body,"",13,146,layerTextWidth,&lv_font_montserrat_14);
  fields.printLeft=wrappedLabel(body,"",width-13-timeLeftTextWidth,146,timeLeftTextWidth,&lv_font_montserrat_14);
  lv_obj_set_style_text_align(fields.printLeft,LV_TEXT_ALIGN_RIGHT,0);
  fields.progressBar = lv_bar_create(body);
  auto* bar = fields.progressBar;
  lv_obj_remove_style_all(bar);
  position(bar, body, 13, 137);
  lv_obj_set_size(bar, 294, 5);
  color(bar, raised);
  color(bar, green, LV_PART_INDICATOR);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_MAIN);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
  lv_bar_set_range(bar, 0, 1000);
  fields.printMessage = label(body, "", 13, 172, 294, &lv_font_montserrat_12, muted);
  viewRow("Details", margin, footerY, 148, actionHeight, View::PrintDetails, Artwork::PrintDetails);
  fields.pauseButton = button(body, "Pause", 164, footerY, 148, actionHeight, PrinterToggle, 0, green);
  fields.resumeButton = button(body, "Resume", 164, footerY, 148, actionHeight, PrinterToggle, 1, green);
}

bool printerFresh() {
  return printerSampleFresh(printerData, millis());
}

void updateAwakeCaption(lv_obj_t* button) {
  if (!uiAwakeSeconds()) caption(button, "Awake Always");
  else format(lv_obj_get_child(button, 0), "Awake %ds", uiAwakeSeconds());
}

void updateSoundButton(lv_obj_t* control) {
  const bool on = soundEnabled();
  buttonColors(control, on ? selectedSurface : surface);
  char caption[16];
  snprintf(caption, sizeof(caption), tr("Sound %u%%"), soundVolume());
  iconCaption(control, on ? caption : "Mute", on ? soundIcon : ColoredIcon{LV_SYMBOL_MUTE, purple});
}

void showBrightness(lv_obj_t* field) {
  format(field, "Brightness %d%%", displayBrightness);
}

void updateSettingsWifi() {
  putParagraph(fields.wifi, ssid, strcmp(ssid, "Offline") == 0 && strcmp(ip, "--") == 0);
  format(fields.ip, "IP: %s", ip);
  const bool setupActive = *setupPassword;
  if (setupActive) format(fields.wifiDetail, "Setup key: %s", setupPassword);
  else put(fields.wifiDetail, clockReady() ? "Time ready" : WaitingForTime);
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
  if (vietnamese()) {
    char username[16], password[11], version[24];
    char text[112];
    if (sscanf(updateStatus, "Username: %15s Password: %10s", username, password) == 2) {
      snprintf(text, sizeof(text), "Tài khoản: %s. Mật khẩu: %s (5 phút)", username, password);
      putParagraph(fields.status, text, false);
      return;
    }
    if (sscanf(updateStatus, "%23s", version) == 1 && strstr(updateStatus, " available") &&
        version[0] == 'v' && version[1] >= '0' && version[1] <= '9') {
      snprintf(text, sizeof(text), "Đã có bản %s", version);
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

lv_obj_t* listRow(const char* title, int y, int h, const lv_img_dsc_t& icon, Control control, int arg) {
  auto* row=button(body,"",12,y,296,h,control,arg,canvas);
  alignButtonText(row,title,268);
  art(row,icon,1,(h-24)/2);
  art(row,nhat_quy::iconNext,273,(h-24)/2);
  box(row,0,h-1,296,1,raised);
  return row;
}

void sleepTimeButton(const char* title, int y, int minute, bool end) {
  auto* row=listRow(title,y,46,end?nhat_quy::iconSun:nhat_quy::iconClock,SleepTime,end);
  auto* value=label(row,"",183,13,83,&lv_font_montserrat_16,muted,LV_TEXT_ALIGN_RIGHT);
  format(value,"%02d:%02d",minute/60,minute%60);
}

void settingCaption(lv_obj_t* tile, const char* title) {
  auto* value=lv_obj_get_child(tile,0);
  lv_obj_set_style_text_align(value,LV_TEXT_ALIGN_LEFT,0);
  lv_obj_align(value,LV_ALIGN_BOTTOM_LEFT,9,-6);
  label(tile,title,9,4,130,&lv_font_montserrat_12,muted);
}

void buildSettings() {
  if (view == View::Display) {
    header("Display & sound", true);
    fields.brightnessValue = label(body,"",13,52,290);
    showBrightness(fields.brightnessValue);
    auto* brightness=slider(body,15,84,286,10,displayBrightness,Backlight,LV_EVENT_VALUE_CHANGED);
    lv_obj_add_event_cb(brightness,[](lv_event_t*){persistUserState();},LV_EVENT_RELEASED,nullptr);
    auto* theme=button(body,themeCaption(),12,105,145,57,CycleTheme);
    settingCaption(theme,"Theme");
    auto* awake=button(body,"",162,105,146,57,AwakeMode);
    updateAwakeCaption(awake);
    settingCaption(awake,"Backlight");
    auto* sound=button(body,"",12,171,145,57,SoundToggle);
    updateSoundButton(sound);
    settingCaption(sound,"Volume");
    auto* rotate=button(body,"180°",162,171,146,57,FlipDisplay);
    settingCaption(rotate,"Rotate");
    lv_obj_update_layout(body);
  } else if (view == View::System) {
    header("System", true);
    auto* sleep = box(body,12,48,296,46,canvas);
    auto* sleepTitle = box(sleep,0,0,198,46,canvas);
    art(sleepTitle,nhat_quy::iconMoon,1,11);
    label(sleepTitle,"Deep sleep",40,12,152);
#if defined(ST7789_2_DRIVER) || defined(DESKBUDDY_WOKWI)
    lv_obj_add_flag(sleepTitle, LV_OBJ_FLAG_CLICKABLE);
    bind(sleepTitle, LV_EVENT_LONG_PRESSED, SleepOptions, 0);
    bind(sleepTitle, LV_EVENT_KEY, SleepOptions, 0);
#endif
    auto* toggle = button(sleep, "", 213, 4, 82, 36, SleepToggle);
    toggleState(toggle, nightSleepSettings.enabled);
    sleepTimeButton("Sleep start", 94, nightSleepSettings.startMinute, false);
    sleepTimeButton("Sleep end", 140, nightSleepSettings.endMinute, true);
    listRow("Language",186,46,nhat_quy::iconGlobe,OpenView,static_cast<int>(View::Language));
  } else if (view == View::Language) {
    header("Language", true);
    const char* names[] = {"English", "Tiếng Việt"};
    for (int i = 0; i < 2; ++i) {
      const bool selected = i == static_cast<int>(uiLanguage);
      auto* choice = button(body, names[i], margin, contentTop + i * (rowHeight + margin), contentWidth,
                            rowHeight, SetLanguage, i, selected ? selectedSurface : surface);
      alignButtonText(choice,names[i],contentWidth);
      if(selected) art(choice,nhat_quy::iconCheck,260,13);
      if (i == static_cast<int>(UiLanguage::Vietnamese)) {
        auto* caption = lv_obj_get_child(choice, 0);
        lv_obj_set_style_text_font(caption, &desk_font_vi_16, 0);
        lv_obj_set_height(caption, desk_font_vi_16.line_height);
      }
    }
  } else if (view == View::ForecastModelSettings) {
    header("Forecast model", true);
    const char* names[] = {"Auto", "ICON Global", "GFS Global"};
    const auto currentModel = forecastModel.load();
    for (int i = 0; i < 3; ++i) {
      const bool selected = static_cast<int>(currentModel) == i;
      auto* row = button(body, names[i], margin, contentTop + i * (rowHeight + margin), contentWidth,
                         rowHeight, SetForecastModel, i, selected ? selectedSurface : surface);
      alignButtonText(row,names[i],contentWidth);
      if (selected) symbolLabel(row, contentWidth - 36, (rowHeight - 20) / 2, 24,
                                &lv_font_montserrat_16, {LV_SYMBOL_OK, accent});
    }
  } else if (view == View::Wifi) {
    header("Wi-Fi", true);
    art(body,nhat_quy::iconWifi,13,56);
    fields.wifi = paragraph(body, 48, 59, 257, 32);
    box(body,13,97,294,1,raised);
    fields.ip = label(body, "", 13, 103, 294, &lv_font_montserrat_14);
    fields.wifiDetail = label(body, "", 13, 125, 294, &lv_font_montserrat_14);
    fields.status = paragraph(body, 13, 148, 294, 42, muted);
    putParagraph(fields.status, wifiStatus);
#ifdef DESKBUDDY_WOKWI
    button(body, "Connect Wi-Fi", margin, footerY, contentWidth, actionHeight, NetAction, 10, green);
#else
    fields.wifiSetupButton = button(body, "Wi-Fi setup", margin, footerY, contentWidth, actionHeight, NetAction, 10, green);
#endif
    updateSettingsWifi();
  } else if (view == View::Update) {
    header("Firmware update", true);
    art(body,nhat_quy::iconUpdate,13,56);
    label(body, "DeskBuddy v" DESKBUDDY_VERSION, 13, 88, 294,&lv_font_montserrat_20);
#ifdef DESKBUDDY_WOKWI
    fields.status = paragraph(body, 13, 118, 294, 70);
    fields.githubUpdateButton = button(body, "Check update", margin, footerY, 148, actionHeight,
                                       NetAction, 12, green);
    button(body, "Web OTA info", 164, footerY, 148, actionHeight, NetAction, 11);
#else
    fields.otaUrl = paragraph(body, 13, 118, 294, 33, muted);
    fields.status = paragraph(body, 13, 150, 294, 40);
    fields.githubUpdateButton = button(body, githubUpdateAvailable ? "Install update" : "Check update",
                                       margin, footerY, 148, actionHeight, NetAction, 12, green);
    button(body, "Open web OTA", 164, footerY, 148, actionHeight, NetAction, 11);
    updateSettingsOtaUrl();
#endif
    updateSettingsUpdateStatus();
  } else {
    header("Settings");
    using namespace nhat_quy;
    listRow("Display & sound",48,37,iconSound,OpenView,static_cast<int>(View::Display));
    listRow("Wi-Fi",85,37,iconWifi,OpenView,static_cast<int>(View::Wifi));
    listRow("Weather",122,37,iconSun,OpenView,static_cast<int>(View::ForecastModelSettings));
    listRow("System",159,37,iconSettings,OpenView,static_cast<int>(View::System));
    listRow("Update",196,37,iconUpdate,OpenView,static_cast<int>(View::Update));
  }
}

void buildWork() {
  if (view == View::Medicine) {
    header("Medicine", true);
    label(body, "Doses", 12, 55, 140);
    fields.medCount = button(body, "", 164, 48, 144, 33, MedCount, 1, activeNavigation);
    for (int i = 0; i < WORK_MED_MAX; ++i) {
      auto* row = box(body, 12 + 151 * (i % 2), 87 + 74 * (i / 2), 145, 68, surface, cardRadius);
      fields.medRow[i] = row;
      fields.medTime[i] = timeButton(row, 0, 0, 88, rowHeight, MedTime, i, &lv_font_montserrat_20);
      lv_obj_align(fields.medTime[i], LV_ALIGN_CENTER, -7, 0);
      fields.medTaken[i] = label(lv_obj_get_parent(fields.medTime[i]), LV_SYMBOL_OK, 67, 19, 14,
                                 &lv_font_montserrat_12, muted);
      lv_obj_set_style_text_font(fields.medTaken[i], &lv_font_montserrat_12, 0);
      fields.medToggle[i] = button(row, "Off", 87, 10, 54, 48, MedToggle, i, surface);
    }
    return;
  }
  if (view == View::WorkReminders) {
    header("Work reminders", true);
    constexpr int rowStep = rowHeight + margin;
    constexpr int textWidth = contentWidth - rowTextInset - margin;
    auto* move = box(body, margin, 52, contentWidth, rowHeight, canvas);
    auto* water = box(body, margin, 52 + rowStep, contentWidth, rowHeight, canvas);
    auto* eyes = box(body, margin, 52 + 2 * rowStep, contentWidth, rowHeight, canvas);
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
  header("Work");
  fields.workTime = label(body, "00:00", 12, 76, 172, &lv_font_montserrat_48);
  lv_label_set_long_mode(fields.workTime, LV_LABEL_LONG_CLIP);
  illustrate(body, 198, 66, Artwork::Water, blue);
  label(body,"Cups",204,103,104,&lv_font_montserrat_12,muted);
  fields.water = label(body, "", 229, 67, 79, &lv_font_montserrat_20, text, LV_TEXT_ALIGN_RIGHT);
  fields.workState = label(body, "", 13, 51, 182, &lv_font_montserrat_14, accent);
  for (int i=0;i<8;++i) fields.waterTicks[i]=box(body,204+12*i,126,8,4,raised,1);
  constexpr int workActionsY = 143;
  fields.workButton = button(body, "Start", margin, workActionsY, 96, 36, WorkToggle, 0, green);
  fields.workPause = button(body, "Pause", 112, workActionsY, 96, 36, WorkPause);
  button(body, "+1 cup", 216, workActionsY, 96, 36, WaterPlus, 0, blue, {waterIcon.symbol, onFill});
  viewRow("Reminders", margin, footerY, 148, actionHeight, View::WorkReminders, bellIcon);
  viewRow("Medicine", 164, footerY, 148, actionHeight, View::Medicine, Artwork::Medicine);
}

void dismissConfirmation() {
  printConfirm=PrintConfirm::None;
  plugConfirmation=PlugOffState::Blocked;
  if (!confirmationDialog) return;
  deviceTouchOrigin=nullptr;
  lv_obj_add_flag(confirmationDialog,LV_OBJ_FLAG_HIDDEN);
  lv_obj_del_async(confirmationDialog);
  confirmationDialog=nullptr;
}

void askConfirmation(const char* title, const char* detail, const char* action, bool power) {
  confirmationDialog=modalBackdrop();
  auto* dialog=dialogFrame(confirmationDialog,10,11,300,218,accent);
  art(dialog,power ? nhat_quy::iconPower : nhat_quy::iconPrinter,14,17);
  box(dialog,57,30,227,1,raised);
  label(dialog,title,14,56,272,&lv_font_montserrat_20);
  auto* message=paragraph(dialog,14,98,272,60,muted);
  putParagraph(message,detail,false);
  button(dialog,"Back",13,164,133,41,DismissConfirm);
  button(dialog,action,152,164,134,41,AcceptConfirm,0,power || printConfirm==PrintConfirm::Cancel ? danger : green);
}

void rebuildPage() {
  clearToast();
  closeSleepActions();
  dismissConfirmation();
  stopwatchRenderedHundredths = -1;
  lv_obj_clean(body);
  fields = Fields{};
  const bool fullScreen = isClockFace();
  hidden(headerPanel, fullScreen);
  lv_obj_set_y(body, fullScreen ? 0 : bodyTop);
  lv_obj_set_height(body, fullScreen ? height : height - bodyTop);
  if (view == View::Menu) {
    buildMenu();
    return;
  }
  switch (active) {
    case Home:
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
      uiUpdatePrinter(printerData, plugData);
      break;
    case Settings:
      buildSettings();
      break;
    case Work:
      buildWork();
      uiUpdateWork();
      break;
    case PageCount:
      break;
  }
#ifdef DESKBUDDY_WOKWI
  Serial.printf("Page shown %d\n", static_cast<int>(active));
#endif
}

void request(NetworkAction action, int a = 0, int b = 0, int c = 0) {
  const int device = tuyaCommandDevice(action, a);
  if (device >= 0 && (tuyaPending & (1U << device))) return;
  if (!networkRequest(action, a, b, c)) {
    uiShowToast("Network busy. Try again.");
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
    uiShowToast("Power locked. Hold plug for details.");
    return;
  }

  const uint32_t now = millis();
  if (plugConfirmation != state || plugCommandExpired(now, plugArmedAt)) {
    plugConfirmation = state;
    plugArmedAt = now;
    askConfirmation("Turn off printer power?",tr("Idle, heaters off, both at 40°C or below."),"Turn off",true);
    return;
  }

  dismissConfirmation();
  request(NetworkAction::PlugPower, 0);
}

void confirmPrinterAction(PrintConfirm action) {
  dismissConfirmation();
  printConfirm=action;
  printConfirmAt=millis();
  printConfirmSession=printerData.session;
  askConfirmation(action==PrintConfirm::Pause ? "Pause print?" : "Cancel print?",
                  printerData.filename, action==PrintConfirm::Pause ? "Pause" : "Cancel print", false);
}

void acceptConfirmation() {
  if (!confirmationDialog) return;
  if (plugConfirmation!=PlugOffState::Blocked) {
    const bool ready=plugData.ok && plugData.on && plugSampleFresh(plugData,millis(),PlugDisplayFreshMs) &&
        !(tuyaPending & (1U<<PrinterPlug)) && !plugCommandExpired(millis(),plugArmedAt) &&
        canTurnPlugOff(printerData,printerFresh()) && plugConfirmation==plugOffState(printerData,printerFresh());
    dismissConfirmation();
    if (ready) request(NetworkAction::PlugPower,0);
    return;
  }
  const auto action=printConfirm;
  const auto session=printConfirmSession;
  const bool ready=action!=PrintConfirm::None && session && session==printerData.session &&
      millis()-printConfirmAt<PrintConfirmMs && printerFresh() && printerData.jobActive && printerData.klippyReady &&
      (action==PrintConfirm::Cancel ? printerData.cancelReady : strcmp(printerData.state,"paused")!=0);
  dismissConfirmation();
  if (ready && !networkRequestForPrint(action==PrintConfirm::Cancel ? NetworkAction::PrinterCancel :
                                       NetworkAction::PrinterPause,session)) uiShowToast("Network busy. Try again.");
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

void withdrawNotices(int kind) {
  if (notices.empty()) return;
  const bool front = notices.front().kind == kind;
  notices.remove_if([kind](const Notice& n) { return n.kind == kind; });
  if (front) {
    clearNoticeView();
    renderNotice(false);
  }
}

// Begin the timed break for the eye/move dialog: the countdown is shown
// on the dialog's primary button, and the alert sound stops while the
// break runs (it starts again when the countdown reaches 0).
void startBreakCountdown(int kind) {
  const uint32_t seconds = kind == 3 ? 20 : 300;  // eye 20 s, move 5 min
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
  if (reminderKind == IdlePowerReminder) {
    replyToIdlePowerPrompt(false);
    return;
  }
  if (reminderKind < 1 || reminderKind > 4) return;
  if (reminderKind == 1) workSnoozeWater();
  if (reminderKind == 2) workSnoozeMove();
  if (reminderKind == 3) workSnoozeEye();
  if (reminderKind == 4 && workMedSnooze(reminderSlot, notices.front().day)) persistUserState();
  hideReminder();
}

void reminderActionTap() {
  if (!reminder) return;
  if (reminderKind == IdlePowerReminder) {
    replyToIdlePowerPrompt(true);
    return;
  }
  if ((reminderKind == 2 || reminderKind == 3) && breakCounting) return;
  if ((reminderKind == 2 || reminderKind == 3) && !breakFinished) {
    startBreakCountdown(reminderKind);
    return;
  }
  if (reminderKind == 1) { workAddGlass(); persistUserState(); }
  if ((reminderKind == 4 && workMedTaken(reminderSlot, notices.front().day)) ||
      (reminderKind == MissedMedicineReminder && workMedDismiss(reminderSlot, notices.front().day)))
    persistUserState();
  hideReminder();
}

void refreshEditTime() {
  format(editTimeLabel, "%02d:%02d", draftMinute / 60, draftMinute % 60);
  const bool sameStart = editKind == TimeEdit::SleepEnd && draftMinute == nightSleepSettings.startMinute;
  const bool sameEnd = editKind == TimeEdit::SleepStart && draftMinute == nightSleepSettings.endMinute;
  enabled(editTimeSave, !sameStart && !sameEnd);
}

void closeTimeEditor() {
  if (timeEditor) lv_obj_del_async(timeEditor);
  timeEditor = nullptr;
  editTimeLabel = nullptr;
  editTimeSave = nullptr;
  editSlot = -1;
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

void showSleepActions() {
  if (uiModalBusy()) return;
  sleepActions = modalBackdrop();
  bind(sleepActions, LV_EVENT_CLICKED, SleepDismiss, 0);
  auto* dialog=dialogFrame(sleepActions,0,0,width,height,accent);
  lv_obj_add_flag(dialog,LV_OBJ_FLAG_CLICKABLE);
  label(dialog,"Deep sleep",38,8,225,&lv_font_montserrat_20);
  auto* back=button(dialog,"",0,0,36,43,SleepDismiss,0,canvas);
  art(back,nhat_quy::iconBack,5,10);
  box(dialog,12,44,296,1,raised);
  art(dialog,nhat_quy::iconMoon,13,61);
  char schedule[32];
  snprintf(schedule,sizeof(schedule),"%02d:%02d - %02d:%02d",nightSleepSettings.startMinute/60,
           nightSleepSettings.startMinute%60,nightSleepSettings.endMinute/60,nightSleepSettings.endMinute%60);
  label(dialog,schedule,13,101,294,&lv_font_montserrat_28);
  label(dialog,nightSleepSettings.enabled?"On":"Off",13,148,294,&lv_font_montserrat_14,muted);
  auto* test=button(dialog,"Test deep sleep",12,194,145,36,SleepAction,0,surface);
  auto* now=button(dialog,"Deep sleep now",162,194,146,36,SleepAction,1,green);
  bind(test, LV_EVENT_KEY, SleepDismiss, 0);
  bind(now, LV_EVENT_KEY, SleepDismiss, 0);
}

void showTimeEditor(TimeEdit kind, int slot = -1) {
  if (!body || reminder || timeEditor) return;
  if (kind == TimeEdit::Alarm && (slot < 0 || slot >= 2)) return;
  if (kind == TimeEdit::Medicine && (slot < 0 || slot >= WORK_MED_MAX)) return;
  editKind = kind;
  editSlot = slot;
  timeEditor = modalBackdrop();
  auto* dialog = dialogFrame(timeEditor,0,0,width,height,accent);
  box(dialog,12,44,296,1,raised);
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
  } else {
    const bool end = kind == TimeEdit::SleepEnd;
    draftMinute = end ? nightSleepSettings.endMinute : nightSleepSettings.startMinute;
    strlcpy(title, end ? "Sleep end" : "Sleep start", sizeof(title));
    illustrate(dialog, 10, 8, Artwork::System);
  }
  label(dialog, title, 44, 8, 258, &lv_font_montserrat_20);
  editTimeLabel = label(dialog, "--:--", 12, 61, 296, &lv_font_montserrat_48, text, LV_TEXT_ALIGN_CENTER);
  button(dialog, "-1 h", 12, 134, 70, 39, TimeEditHour, -1);
  button(dialog, "+1 h", 87, 134, 70, 39, TimeEditHour, 1);
  button(dialog, "-5 m", 162, 134, 70, 39, TimeEditMinute, -5);
  button(dialog, "+5 m", 237, 134, 70, 39, TimeEditMinute, 5);
  button(dialog, "Cancel", 12, 194, 145, 36, TimeEditCancel);
  editTimeSave = button(dialog, "Save", 162, 194, 146, 36, TimeEditDone, 0, green);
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
  if (!reminderControl && control != SoundToggle && control != SleepAction && eventCode != LV_EVENT_VALUE_CHANGED) {
    beepTouch();
  }
  switch (control) {

    case DismissConfirm: dismissConfirmation(); break;
    case AcceptConfirm: if (!deviceTouchMoved && deviceTouchOrigin==source) acceptConfirmation(); break;
    case ToggleCalendar: showLunar = !showLunar; uiUpdateClock(); break;
    case OpenView: {
      const auto target = static_cast<View>(argument);
      if (view != target) {
        if (eventCode == LV_EVENT_LONG_PRESSED) {
          uiCancelSwipe();
          lv_indev_wait_release(lv_indev_get_act());
        }
        if (target == View::Menu) menuReturn = view;
        if (target == View::BulbTimer) bulbTimerReturn = view;
        if (active == Timer && isTimerTab(target)) timerTab = target;
        view = target;
        rebuild = true;
      }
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
      countdownPaused = g_timer.cdRunning;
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
        countdownPaused = undoPaused;
        undoSeconds = 0;
      } else if (g_timer.cdLeftSec) {
        undoSeconds = g_timer.cdLeftSec;
        undoRunning = g_timer.cdRunning;
        undoPaused = countdownPaused;
        undoAt = millis();
        g_timer.cdStop();
        countdownPaused = false;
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
          } else uiShowToast("Network busy. Try again.");
          break;
        case 10: request(*setupPassword ? NetworkAction::WifiCancelSetup : NetworkAction::WifiSetup); break;
        case 11: request(NetworkAction::EnableWebUpdate); break;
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
    case Brightness: request(NetworkAction::BulbBrightness, lv_slider_get_value(source)); break;
    case Temperature: request(NetworkAction::BulbTemperature, lv_slider_get_value(source)); break;
    case PrinterToggle: {
      if (!printerFresh() || !printerData.klippyReady || !printerData.jobActive) break;
      const bool paused = strcmp(printerData.state, "paused") == 0;
      if (argument == 1 && paused && printerData.cancelReady) {
        dismissConfirmation();
        if (!networkRequestForPrint(NetworkAction::PrinterResume, printerData.session)) {
          uiShowToast("Command queue busy");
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
      toggleState(source, nightSleepSettings.enabled);
      persistUserState();
      break;
    case SleepTime: showTimeEditor(argument ? TimeEdit::SleepEnd : TimeEdit::SleepStart); break;
    case SleepOptions:
      if (active != Settings || view != View::System || uiModalBusy()) break;
      if (eventCode == LV_EVENT_LONG_PRESSED) {
        uiCancelSwipe();
        if (auto* input = lv_indev_get_act()) lv_indev_wait_release(input);
      }
      showSleepActions();
      break;
    case SleepAction: {
      const auto* input = lv_indev_get_act();
      if (sleepActions && lv_obj_get_parent(lv_obj_get_parent(source)) == sleepActions &&
          (!input || lv_indev_get_type(input) != LV_INDEV_TYPE_POINTER ||
           (!deviceTouchMoved && deviceTouchOrigin == source))) runSleepAction(argument != 0);
      break;
    }
    case SleepDismiss:
      if ((sleepActions && !deviceTouchMoved && (source == sleepActions ||
           (deviceTouchOrigin==source && lv_obj_get_parent(lv_obj_get_parent(source))==sleepActions))) ||
          (eventCode == LV_EVENT_KEY && sleepActions && lv_obj_get_parent(lv_obj_get_parent(source)) == sleepActions))
        closeSleepActions();
      break;
    case Backlight: uiBacklight(lv_slider_get_value(source)); break;
    case AwakeMode:
      awakeMode = (awakeMode + 1) % AwakeModeCount;
      updateAwakeCaption(source);
      break;
    case FlipDisplay:
      panelSetFlipped(!panelFlipped());
      break;
    case SoundToggle:
      soundCycleVolume();
      updateSoundButton(source);
      if (soundEnabled()) beepTouch();
      break;
    case WorkToggle:
      if (g_work.running) workStop(); else workStart();
      persistUserState();
      break;
    case WorkPause: workPauseToggle(); persistUserState(); break;
    case WaterPlus: workAddGlass(); persistUserState(); break;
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
        if (g_work.meds[editSlot].nextMinute >= 0) uiShowToast("New time starts tomorrow");
      } else {
        int& minute = editKind == TimeEdit::SleepEnd ? nightSleepSettings.endMinute : nightSleepSettings.startMinute;
        minute = draftMinute;
        rebuild = true;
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
  if (sleepActions) closeSleepActions();
  else if (!uiModalBusy()) pendingPage = (active + 1) % PageCount;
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

void uiBegin() {
  night = useNightTheme(time(nullptr));
  panelBegin();
  panelBacklight(displayBrightness);

  auto* screen = lv_scr_act();
  lv_obj_remove_style_all(screen);
  color(screen, canvas);
  lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
  body = box(screen, 0, bodyTop, width, height - bodyTop, canvas);
  headerPanel = box(screen, 0, 0, width, 45, canvas);
  lv_obj_set_style_bg_opa(headerPanel, LV_OPA_TRANSP, 0);
  rebuildPage();
  lastNightActivityAt = lastTouchAt = tickAt = millis();
}

namespace {
bool swipeHeld = false;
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
  if (pressed || touchDown) lastNightActivityAt = lastTouchAt = millis();
  touchDown = pressed;
  if (backlightSleeping && pressed) {
    backlightSleeping = false;
    wakingTouch = true;
    uiCancelSwipe();
    panelBacklight(displayBrightness);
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

  pendingPage = (active + (dx < 0 ? 1 : PageCount - 1)) % PageCount;
#ifdef DESKBUDDY_PROFILE
  profileInput();
#endif
  // The release belongs to the swipe. Prevent a click on its last widget.
  if (input) lv_indev_reset(input, nullptr);
  return true;
}

void uiTick() {
  const uint32_t now = millis();
  lv_tick_inc(now - tickAt);
  tickAt = now;
  if ((active == Printer || fields.power) &&
      (printerRenderedFresh != printerSampleFresh(printerData, now) ||
       ((fields.printPower || fields.power) &&
        plugPowerRenderedFresh != plugSampleFresh(plugData, now, PlugDisplayFreshMs))))
    uiUpdatePrinter(printerData, plugData);
  if (!backlightSleeping && fields.stopwatch && g_timer.swRunning && now - stopwatchPaintAt >= LV_DISP_DEF_REFR_PERIOD)
    updateStopwatch(now);
  lv_timer_handler();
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
  }
  if (printConfirm != PrintConfirm::None && millis() - printConfirmAt >= PrintConfirmMs)
    dismissConfirmation();
  if (plugConfirmation != PlugOffState::Blocked && plugCommandExpired(millis(), plugArmedAt))
    dismissConfirmation();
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
    notices.splice(notices.begin(), notices, entry);
    clearNoticeView();
    wakeForNotice(ReminderWakeMs);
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
      wakeForNotice(ReminderWakeMs);
      if (!alarmRinging) alarmLoopStart();
    } else {
      const uint32_t leftSec = (breakDurationMs - elapsed + 999) / 1000;
      if (leftSec != breakLastShown) {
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
  const uint32_t timeout = static_cast<uint32_t>(uiAwakeSeconds()) * 1000;
  if (timeout && !backlightSleeping && !touchDown && notificationWake.canDim(millis(), lastTouchAt, timeout)) {
    backlightSleeping = true;
    backlightOffAt = millis();
    dismissConfirmation();
    plugConfirmation = PlugOffState::Blocked;
    panelBacklight(0);
  }
}

DisplayActivity uiDisplayActivity(uint32_t now) {
  if (!backlightSleeping) return DisplayActivity::Visible;
  constexpr uint32_t pauseAfter = 30 * 60 * 1000;
  return now - backlightOffAt >= pauseAfter ? DisplayActivity::ExtendedDark : DisplayActivity::Dark;
}

bool uiInactiveForNightSleep(uint32_t now) {
  constexpr uint32_t inactivityMs = 30 * 60 * 1000;
  // Let a short status message and the current Awake period finish without
  // treating the message as another half hour of user activity.
  const bool displayReady = backlightSleeping || (!uiAwakeSeconds() && !toast);
  return !touchDown && displayReady && now - lastNightActivityAt >= inactivityMs;
}

bool uiBlocksScheduledSleep() {
  if (timeEditor || sleepActions) return true;
  // A printer notice may be on top of a reminder that must keep the device awake.
  return std::any_of(notices.begin(), notices.end(), [](const Notice& notice) {
    return notice.kind != PrinterErrorReminder && notice.kind != PrintCompleteReminder &&
           notice.kind != IdlePowerReminder;
  });
}

void uiSetSleepBacklight(bool entering) {
  panelBacklight(entering || backlightSleeping ? 0 : displayBrightness);
}

bool uiSleepGestureInProgress() { return touchDown || wakingTouch; }

void uiBacklight(int percent) {
  displayBrightness = constrain(percent, 10, 100);
  if (!backlightSleeping) panelBacklight(displayBrightness);
  if (active == Settings) showBrightness(fields.brightnessValue);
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

void uiShowToast(const char* msg) {
  if (!body) return;
  clearToast();
  toast = box(lv_layer_top(),21,80,278,74,activeNavigation,6);
  art(toast,nhat_quy::iconCheck,12,25,onFill);
  auto* message = wrappedLabel(toast, msg, 0, 0, 216,&lv_font_montserrat_14,onFill);
  lv_obj_set_style_text_align(message, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(message,LV_ALIGN_CENTER,17,0);
  toastAt = millis();
  wakeForNotice(ToastVisibleMs, toastAt);
}

bool uiModalBusy() { return reminder || timeEditor || sleepActions || confirmationDialog; }

PendingMedicine uiPendingMedicine() {
  PendingMedicine pending{workLocalDay()};
  if (pending.day < 0) return pending;
  const auto expired = [&pending](const Notice& notice) {
    return medicineKind(notice.kind) && notice.day != pending.day;
  };
  const bool replaceFront = !notices.empty() && expired(notices.front());
  notices.remove_if(expired);
  if (replaceFront) {
    clearNoticeView();
    renderNotice(false);
  }
  for (const auto& n : notices) {
    if (medicineKind(n.kind) && n.slot >= 0 && n.slot < WORK_MED_MAX) pending.slots |= 1U << n.slot;
  }
  return pending;
}

void uiSyncIdlePowerPrompt(uint32_t prompt) {
  if (prompt == idlePowerPromptShown) return;
  withdrawNotices(IdlePowerReminder);
  idlePowerPromptShown = prompt;
  if (prompt)
    uiShowReminder(IdlePowerReminder, -1, "Printer idle",
                   "Idle for 30 min. Turn off printer power?", false);
}

void uiMutePrinterReminder() {
  for (auto& n : notices)
    if (n.kind == PrinterErrorReminder || n.kind == PrintCompleteReminder) n.audible = false;
}

bool uiShowReminder(int kind, int slot, const char* title, const char* message, bool audible, int day) {
  if (!body || (medicineKind(kind) && day < 0)) return false;
  closeSleepActions();
  clearToast();
  saveNoticeProgress();
  auto same = std::find_if(notices.begin(), notices.end(), [&](const Notice& n) {
    return n.kind == kind && n.slot == slot && n.day == day;
  });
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
  if (alarm) lastNightActivityAt = now;
  wakeForNotice(alarm ? 0 : ReminderWakeMs, now);
  renderNotice(true);
  return true;
}

namespace {
void renderNotice(bool arriving) {
  const bool pendingAlarm = std::any_of(notices.begin(), notices.end(), [](const Notice& n) {
    return alarmKind(n.kind) && n.audible;
  });
  if (!alarmRinging || !pendingAlarm) soundStopReminder();
  if (pendingAlarm && !alarmRinging) alarmLoopStart();
  alarmRinging = pendingAlarm;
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
  if (n.audible && !alarmRinging && !breakCounting) {
    if (breakFinished) alarmLoopStart();
    else if (kind == 4) medicineReminderStart(false);
    else if (kind == MissedMedicineReminder && arriving) medicineReminderStart(true);
    else if (kind >= 1 && kind <= 3) workReminderLoopStart();
    else if (kind == PrintCompleteReminder && arriving) beepPrintComplete();
    else if (kind == PrinterErrorReminder) printerErrorLoopStart();
  }
  dismissConfirmation();
  reminder = modalBackdrop();
  using namespace nhat_quy;
  const auto& symbol = medicineKind(kind) ? iconMeds : kind==1 ? iconWater : kind==2 ? iconMove :
      kind==3 ? iconEye : kind==PrinterErrorReminder ? iconWarn : kind==IdlePowerReminder ? iconPower :
      kind==PrintCompleteReminder ? iconCheck : kind==5 ? iconTimer : iconAlarm;
  auto* dialog = dialogFrame(reminder,10,11,300,218,accent);
  art(dialog,symbol,15,17,kind==PrinterErrorReminder ? danger : accent);
  box(dialog,57,30,227,1,raised);
  label(dialog,title,14,56,273,&lv_font_montserrat_20);
  auto* messageLabel=paragraph(dialog,14,95,273,59);
  putParagraph(messageLabel, message);
  if (kind == IdlePowerReminder) {
    idlePowerMessage = messageLabel;
    button(dialog, "Keep on", 13, 164, 133, 41, ReminderSnooze, 0, green);
    reminderAction = button(dialog, "Turn off", 152, 164, 134, 41, ReminderDone, 0, danger);
  } else if (kind == PrintCompleteReminder) {
    reminderAction = button(dialog, "OK", 13, 164, 273, 41, ReminderDone, 0, green);
  } else if (kind == MissedMedicineReminder) {
    reminderAction = button(dialog, "Dismiss", 13, 164, 273, 41, ReminderDone, 0, green);
  } else if (kind == 5 || kind == 6 || kind == PrinterErrorReminder) {
    // Alarm-style: one red Stop button, full width. No snooze.
    reminderAction = button(dialog, "Stop", 13, 164, 273, 41, ReminderDone, 0, danger);
  } else {
    // Water / move / eye / medicine: primary action + Snooze 10m.
    // Move and eye start a timed break: "Start" begins a countdown
    // (5 min / 20 s) shown on this button, then it becomes "Done".
    const char* action = kind == 1 ? "Log water" : kind == 4 ? "Taken" : breakFinished ? "Done" : "Start";
    reminderAction = button(dialog, action, 152, 164, 134, 41, ReminderDone, 0, kind == 1 ? blue : green);
    button(dialog, "Snooze 10m", 13, 164, 133, 41, ReminderSnooze);
  }
#ifdef DESKBUDDY_WOKWI
  Serial.printf("Dialog shown %d: %s\n", kind, title);
#endif
}
}  // namespace

void uiUpdateClock() {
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
  if (active != Home) return;
  struct tm local{};
  const bool valid = now >= ClockValidSince && localtime_r(&now, &local);
  const bool moon = !valid || nightWeatherAt(local.tm_hour);
  if (moon != moonWeather) {
    moonWeather = moon;
    if (fields.weatherArt) lv_obj_invalidate(fields.weatherArt);
    for (auto* glyph : fields.dayGlyph) if (glyph) lv_obj_invalidate(glyph);
  }
  if (!fields.clock) return;
  char date[64];
  strlcpy(date, tr(WaitingForTime), sizeof(date));
  if (valid) {
    char clock[8];
    strftime(clock, sizeof(clock), "%H:%M", &local);
    put(fields.clock, clock);
    if (vietnamese()) {
      constexpr const char* days[] = {"Chủ Nhật","Thứ Hai","Thứ Ba","Thứ Tư","Thứ Năm","Thứ Sáu","Thứ Bảy"};
      putRaw(fields.weekday, days[local.tm_wday]);
      snprintf(date, sizeof(date), "%02d tháng %d, %d", local.tm_mday, local.tm_mon+1, local.tm_year+1900);
    } else {
      char weekday[16];
      strftime(weekday,sizeof(weekday),"%A",&local);
      putRaw(fields.weekday,weekday);
      strftime(date,sizeof(date),"%B %d, %Y",&local);
    }
  } else put(fields.clock, "--:--");
  if (*setupPassword) snprintf(date, sizeof(date), tr("AP: %s"), setupPassword);
  putRaw(fields.date, date);
  const auto lunar = valid ? vietnameseLunarDate(local) : LunarDate{};
  if (lunar.day)
    format(fields.lunar, lunar.leap ? "Lunar %02u/%02u leap" : "Lunar %02u/%02u", lunar.day, lunar.month);
  else put(fields.lunar, "");
  const bool lunarVisible = showLunar && lunar.day && !*setupPassword;
  if (lunarVisible) put(fields.weekday, "Lunar calendar");
  hidden(fields.lunar, !lunarVisible);
  hidden(fields.date, lunarVisible);
}

namespace {

void showAirQualityText(const char* value) {
  const auto width = lv_obj_get_style_width(fields.air, LV_PART_MAIN);
  const auto length = strlen(value);
  const lv_font_t* font = uiFont(&lv_font_montserrat_12);
  for (const auto* candidate : {uiFont(&lv_font_montserrat_16), uiFont(&lv_font_montserrat_14)}) {
    if (lv_txt_get_width(value, length, candidate, 0, LV_TEXT_FLAG_NONE) <= width) {
      font = candidate;
      break;
    }
  }
  if (lv_obj_get_style_text_font(fields.air, LV_PART_MAIN) != font) {
    lv_obj_set_style_text_font(fields.air, font, 0);
    lv_obj_set_height(fields.air, font->line_height);
  }
  put(fields.air, value);
}

void updateAirQuality(int aqi, const char* description) {
  if (!aqiRenderedFresh) {
    color(fields.airPill, surface);
    textColor(fields.air, text);
    showAirQualityText("AQI --");
    return;
  }
  Ink background;
  Ink foreground = onFill;
  if (aqi <= 50) {
    background = canvas;
    foreground = blue;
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
  showAirQualityText(value);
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
    if (available && current.hourlyRainChance[i]>=0) format(fields.hourRain[i],"%d%%",current.hourlyRainChance[i]);
    else put(fields.hourRain[i],"--");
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
    lv_obj_set_y(fields.hourValue[i], HourBarBottom - barHeight - 20);
  }
}

void updateDailyForecast(const WeatherData& current) {
  constexpr int days=7;
  for (int i = 0; i < days; ++i) {
    const bool available = weatherRenderedFresh && current.dailyDay[i][0];
    const auto glyph = available && current.dailyCode[i] >= 0 ? glyphForCode(current.dailyCode[i]) : WeatherGlyph::None;
    if (dayGlyphs[i] != glyph) {
      dayGlyphs[i] = glyph;
      lv_obj_invalidate(fields.dayGlyph[i]);
    }
    put(fields.day[i], available ? (i == 0 ? "Today" : current.dailyDay[i]) : "--");
    if (available && isfinite(current.dailyMax[i]))
      format(fields.dayHigh[i], "%.0f\xC2\xB0", current.dailyMax[i]);
    else put(fields.dayHigh[i], "--");
    if (available && isfinite(current.dailyMin[i]))
      format(fields.dayLow[i], "%.0f\xC2\xB0", current.dailyMin[i]);
    else put(fields.dayLow[i], "--");
  }
}


}  // namespace

void uiUpdateWeather(const WeatherData& current) {
  weatherData = current;
  if (active != Home || view == View::Menu) return;
  weatherRenderedFresh = weatherFresh(current, millis());
  aqiRenderedFresh = airQualityFresh(current, millis());

  uiUpdateClock();
  if (weatherRenderedFresh && isfinite(current.temp)) format(fields.temp, "%.0f%s", current.temp, isClockFace() ? "°" : Celsius);
  else put(fields.temp, "--");
  if (isClockFace())
    putRaw(fields.location, current.location[0] ? current.location : tr("Location --"));
  if (view == View::WeatherSummary) {
    if (weatherRenderedFresh && isfinite(current.precipProb))
      format(fields.rainChance, "%s %.0f%%", tr("Rain chance"), current.precipProb);
    else format(fields.rainChance, "%s --", tr("Rain chance"));
    for (int i = 0; i < 4; ++i) {
      const auto& sample = current.nextHours[i];
      nextGlyphs[i]=weatherRenderedFresh ? glyphForCode(sample.code) : WeatherGlyph::None;
      lv_obj_invalidate(fields.nextArt[i]);
      if (weatherRenderedFresh && sample.hour >= 0) format(fields.nextHour[i], "%02dh", sample.hour);
      else put(fields.nextHour[i], "--");
      if (weatherRenderedFresh && isfinite(sample.temp)) format(fields.nextTemp[i], "%.0f°", sample.temp);
      else put(fields.nextTemp[i], "--");
    }
  }

  const char* condition = weatherRenderedFresh ? current.cond : current.ok ? "Weather stale" : "Weather offline";
  put(fields.weather, condition);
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
  if (view == View::Weather) putRaw(fields.location, current.location[0] ? current.location : tr("Location --"));
  if (fields.forecastTitle) updateHourlyForecast(current);
  if (fields.day[0]) updateDailyForecast(current);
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
  const bool paused = countdownPaused && g_timer.cdLeftSec > 0;
  const char* action = g_timer.cdRunning ? "Pause" : paused ? "Resume" : "Start";
  caption(fields.cdButton, action);
  put(fields.cdState, g_timer.cdRunning ? "Counting down" : paused ? "Paused" :
                      undoSeconds ? "Countdown canceled" : "Ready");
  caption(fields.cdClear, undoSeconds ? "Undo" : "Cancel");
  enabled(fields.cdClear, undoSeconds || g_timer.cdLeftSec > 0);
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
  if (plugConfirmation!=PlugOffState::Blocked && (!plug.ok || !plug.on)) dismissConfirmation();
  if (active != Lights) return;
  updateDeviceState(Bedroom, bulb.ok, bulb.on);
  updateDeviceState(Terrarium, switches[0].ok, switches[0].on);
  updateDeviceState(FishTank, switches[1].ok, switches[1].on);
  updateDeviceState(PrinterPlug, plug.ok, plug.on);
  updateBulbTimer();

  if (fields.bright) {
    const int brightnessPct = (constrain(bulb.bright, 10, 1000) - 10) * 100 / 990;
    const int temperaturePct = constrain(bulb.temp, 0, 1000) / 10;
    if (bulb.ok) {
      format(fields.brightnessValue, "Brightness %d%%", brightnessPct);
      if (!lv_obj_has_state(fields.bright, LV_STATE_PRESSED))
        lv_slider_set_value(fields.bright, brightnessPct, LV_ANIM_OFF);
      if (!lv_obj_has_state(fields.tempSlider, LV_STATE_PRESSED))
        lv_slider_set_value(fields.tempSlider, temperaturePct, LV_ANIM_OFF);
    } else put(fields.brightnessValue, "Brightness --");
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
    putRaw(fields.power,watts);
    putRaw(fields.currentAmps,amps);
  }
}

void uiUpdatePrinter(const PrinterData& printer, const PlugState& plug) {
  printerData = printer;
  plugData = plug;
  if (printerSampleFresh(printer, millis()) && (printer.jobActive || *printer.phase)) {
    withdrawNotices(PrintCompleteReminder);
  }
  if (active == Lights && fields.power) uiUpdateLights(bulbData, switchData, plug);
  if (active != Printer || (!fields.printerState && !fields.cancelButton)) return;
  const uint32_t sampleCheckedAt = millis();
  const bool fresh = printerSampleFresh(printer, sampleCheckedAt);
  printerRenderedFresh = fresh;
  const bool plugFresh = plugSampleFresh(plug, sampleCheckedAt, PlugDisplayFreshMs);
  plugPowerRenderedFresh = plugFresh;
  const char* unavailable = printer.issue == PrinterIssue::Unauthorized ? "Moonraker auth failed" :
                            printer.issue == PrinterIssue::NotConfigured ? "Printer not configured" : "Printer offline";
  if (!fresh && !printerOfflineNotified && printer.issue != PrinterIssue::NotConfigured) {
    printerOfflineNotified = true;
    uiShowToast(unavailable);
  } else if (fresh) {
    printerOfflineNotified = false;
  }
  const bool available = fresh && printer.klippyReady;
  const bool paused = available && strcmp(printer.state, "paused") == 0;
  const bool printing = available && !paused && printer.jobActive;
  const bool hasJob = available && printer.jobActive;
  const bool canPause = printing && printer.session;
  const bool canCancel = hasJob && printer.session && printer.cancelReady;
  if (printConfirm != PrintConfirm::None &&
      (printConfirmSession != printer.session ||
       (printConfirm == PrintConfirm::Pause && !canPause) ||
       (printConfirm == PrintConfirm::Cancel && !canCancel))) dismissConfirmation();
  char state[sizeof(printer.state)];
  snprintf(state, sizeof(state), "%s", *printer.phase ? printer.phase : printer.state);
  if (state[0] >= 'a' && state[0] <= 'z') state[0] -= 'a' - 'A';
  const char* shownState = !fresh ? unavailable :
                           !available && strcmp(printer.state, "ready") == 0 ? "Readings unavailable" : state;
  put(fields.printerState, shownState);
  if (fields.printerState) textColor(fields.printerState, fresh && printer.error ? danger : accent);
  const char* unavailableMetrics = fresh ? "Readings unavailable" : unavailable;
  hidden(fields.printMetrics, !available);
  hidden(fields.printUnavailable, available);
  put(fields.printUnavailable, unavailableMetrics);
  putParagraph(fields.file, hasJob ? printer.filename :
               available ? "No active print job" : unavailableMetrics, !hasJob);
  if (view == View::PrintStatus) {
    const bool hasMessage = fresh && *printer.message;
    putParagraph(fields.printMessage, hasMessage ? printer.message :
                 fresh ? "No printer message" : "", !hasMessage);
  } else {
    putRaw(fields.printMessage, fresh ? (*printer.message ? printer.message : hasJob ? printer.filename : "") : "");
  }
  if (fields.printMessage) textColor(fields.printMessage, fresh && printer.error ? danger : muted);
  const float progress = printer.progress >= 0 ? printer.progress : printer.fileProgress;
  const bool hasProgress = hasJob && progress >= 0 && isfinite(progress);
  if (view == View::Main && fields.printerState)
    lv_obj_set_width(fields.printerState, 195);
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
      strlcpy(finishLabel,when,sizeof(finishLabel));
    }
  }
  putRaw(fields.printFinish, *finishLabel ? finishLabel : "--");

  if (available && printer.nozzle > -999 && printer.nozzleTarget > -999)
    format(fields.head, "%.0f/%.0f%s", printer.nozzle, printer.nozzleTarget, Celsius);
  else if (available && printer.nozzle > -999)
    format(fields.head, "%.0f%s", printer.nozzle, Celsius);
  else put(fields.head, "--");
  if (available && printer.bed > -999 && printer.bedTarget > -999)
    format(fields.bed, "%.0f/%.0f%s", printer.bed, printer.bedTarget, Celsius);
  else if (available && printer.bed > -999)
    format(fields.bed, "%.0f%s", printer.bed, Celsius);
  else put(fields.bed, "--");
  if (available && printer.fan >= 0) format(fields.fan, "%.0f%%", printer.fan * 100);
  else put(fields.fan, "--");
  if (available && printer.z >= 0) format(fields.z, "%.2f mm", printer.z);
  else put(fields.z, "--");
  if (hasJob && printer.modelGrams >= 0)
    format(fields.printFilament, "%.1f g", printer.modelGrams);
  else put(fields.printFilament, "--");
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
  if (active != Work) return;
  if (fields.medCount) {
    format(lv_obj_get_child(fields.medCount, 0), "%d/day", g_work.medCount);
    for (int i = 0; i < WORK_MED_MAX; ++i) {
      hidden(fields.medRow[i], i >= g_work.medCount);
      const auto& med = g_work.meds[i];
      format(fields.medTime[i], "%02d:%02d", med.hour, med.minute);
      hidden(fields.medTaken[i], !med.taken);
      toggleState(fields.medToggle[i], med.enabled);
    }
  }
  format(fields.workTime, "%02ld:%02ld", g_work.sitSec / 3600, g_work.sitSec / 60 % 60);
  fitLargeNumber(fields.workTime);
  put(fields.workState, g_work.paused ? "Session paused" : g_work.running ? "Focusing" : "Not started");
  if (fields.workButton) {
    const int workButtonWidth = 96;
    if (lv_obj_get_style_width(fields.workButton, LV_PART_MAIN) != workButtonWidth)
      lv_obj_set_width(fields.workButton, workButtonWidth);
    buttonColors(fields.workButton, g_work.running ? danger : green);
    iconCaption(fields.workButton, g_work.running ? "Stop" : "Start",
                g_work.running ? ColoredIcon{LV_SYMBOL_STOP, onFill} : ColoredIcon{LV_SYMBOL_PLAY, onFill});
    buttonColors(fields.workPause, g_work.paused ? green : surface);
    caption(fields.workPause, g_work.paused ? "Resume" : "Pause");
    enabled(fields.workPause, g_work.running);
  }
  const int water = min(WORK_WATER_MAX, g_work.waterGlasses + g_work.pendingWaterGlasses);
  format(fields.water, "%d / %d", water, WORK_WATER_GOAL);
  if (fields.water) for (int i=0;i<8;++i) color(fields.waterTicks[i],i<water ? blue : raised);
  if (!fields.move) return;
  if (g_work.running) {
    const long moveLeft = g_work.snoozeMoveAt >= 0 ? g_work.snoozeMoveAt - g_work.sitSec : WORK_MOVE_EVERY_SEC - g_work.sinceMove;
    const long waterLeft = g_work.snoozeWaterAt >= 0 ? g_work.snoozeWaterAt - g_work.sitSec : WORK_WATER_EVERY_SEC - g_work.sinceWater;
    const long moveMinutes = (max(0L, moveLeft) + 59) / 60;
    format(fields.move, "Move in %ld %s", moveMinutes, tr(moveMinutes == 1 ? "minute" : "minutes"));
    format(fields.waterReminder, "Water in %ld min", (max(0L, waterLeft) + 59) / 60);
  } else {
    put(fields.move, "Move every 30 minutes");
    put(fields.waterReminder, "Water every hour");
  }
}

void uiSetWifi(const char* wifiName, const char* address, const char* password) {
  snprintf(ssid, sizeof(ssid), "%s", wifiName && *wifiName ? wifiName : "Offline");
  snprintf(ip, sizeof(ip), "%s", address && *address ? address : "--");
  strlcpy(setupPassword, password, sizeof(setupPassword));
  if (active == Settings && view == View::Wifi) updateSettingsWifi();
  if (active == Settings && view == View::Update) updateSettingsOtaUrl();
  if (active == Home) uiUpdateClock();
}

void uiSetUpdateAvailable(bool available) {
  githubUpdateAvailable = available;
  if (active == Settings) caption(fields.githubUpdateButton, available ? "Install update" : "Check update");
}

void uiSetWifiStatus(const char* message) {
  strlcpy(wifiStatus, message, sizeof(wifiStatus));
  if (active == Settings && view == View::Wifi) putParagraph(fields.status, wifiStatus);
}

void uiSetUpdateStatus(const char* message) {
  strlcpy(updateStatus, message, sizeof(updateStatus));
  if (active == Settings && view == View::Update) updateSettingsUpdateStatus();
}
