#include "ui.h"
#include "panel.h"
#include "printer_power.h"
#include "runtime.h"
#include "profile.h"
#include "version.h"
#include <time.h>
#include <math.h>

namespace {
constexpr uint32_t canvas = 0xF7F1E6, surface = 0xEFE4CE, raised = 0xD9CCB0;
constexpr uint32_t text = 0x2E2620, muted = 0x625449, green = 0x2E7D5B;
constexpr uint32_t amber = 0x8F510D, blue = 0x1F6FB2, danger = 0xB23A2E, white = 0xFFFFFF;
constexpr int width = 320, height = 240;
constexpr int margin = 8, contentWidth = width - 2 * margin;
constexpr int bodyTop = 48;
constexpr int contentTop = 60, touchHeight = 44, actionHeight = 48, footerY = 184;
constexpr int printerMetricsCenter = 122;
constexpr int layerTextWidth = 113;
constexpr int timeLeftTextWidth = 114;

enum Page { Home, Lights, Printer, Work, Timer, Settings, PageCount };
enum class View { Main, Menu, Conditions, Purifier, Hourly, Daily, Bulb, Plug, PrintDetails,
                  WorkReminders, Medicine, Stopwatch, Alarms, Presets, Display, Wifi, Update };
const char* const pageNames[] = {"Home", "Lights", "Printer", "Work", "Timer", "Settings"};
static_assert(sizeof(pageNames) / sizeof(pageNames[0]) == PageCount);
enum Control {
  ForecastMode, CountdownPreset, CountdownToggle, CountdownClear,
  StopwatchToggle, StopwatchClear, AlarmTime, AlarmToggle, NetAction,
  LightPreset, Brightness, Temperature, PrinterToggle, PrinterCancel,
  Backlight, FlipDisplay, SoundToggle, WorkToggle, WorkPause, WaterPlus,
  MedCount, MedTime, MedToggle, ReminderDone, ReminderSnooze,
  TimeEditHour, TimeEditMinute, TimeEditDone, AwakeMode, OpenView, OpenPage
};
static_assert(OpenPage < 64 && PageCount <= 8);
enum class PrintConfirm { None, Pause, Cancel };
constexpr uint32_t PrintConfirmMs = 5000;
constexpr int HourBarBottom = 76, HourBarMaxHeight = 46;
constexpr int AwakeSeconds[] = {5, 10, 15, 30, 0};
constexpr int AwakeModeCount = sizeof(AwakeSeconds) / sizeof(AwakeSeconds[0]);
constexpr char Celsius[] = "\xC2\xB0" "C";
constexpr char TempCelsius[] = "Temp \xC2\xB0" "C";

struct Fields {
  lv_obj_t *clock, *date, *temp, *weather, *weatherArt, *location, *air, *airPill, *forecastTitle;
  lv_obj_t *weatherValue[4];
  lv_obj_t *purifierPm, *purifierStatus, *purifierTemp, *purifierHumidity, *purifierFilter;
  lv_obj_t *hour[8], *hourValue[8], *bar[8], *day[7], *dayRange[7], *dayGlyph[7];
  lv_obj_t *countdown, *cdButton, *stopwatch, *swButton, *alarm[2], *alarmToggle[2];
  lv_obj_t *device[4], *lightStatus[4], *bright, *tempSlider, *power, *energy, *lightPreset[5];
  lv_obj_t *printerState, *file, *printProgress, *progressBar, *layer, *head, *bed;
  lv_obj_t *fan, *z, *printTime, *printLeft, *printPower, *printFinish, *printLeftIcon, *printFilament, *printMessage;
  lv_obj_t *pauseButton, *resumeButton, *cancelButton;
  lv_obj_t *wifi, *ip, *wifiDetail, *status, *brightnessValue, *otaUrl, *githubUpdateButton;
  lv_obj_t *workTime, *workState, *workButton, *workPause;
  lv_obj_t *water, *move, *waterReminder, *medCount, *medRow[WORK_MED_MAX];
  lv_obj_t *medTime[WORK_MED_MAX], *medToggle[WORK_MED_MAX];
} fields;

Page active = Home;
View view = View::Main;
View menuReturn = View::Main;
int pendingPage = -1;
bool rain = false, rebuild = false;
bool githubUpdateAvailable = false;
int backlight = 90, reminderKind = 0, reminderSlot = -1;
int awakeMode = AwakeModeCount - 1;
bool backlightSleeping = false, touchDown = false, wakingTouch = false;
uint32_t lastTouchAt = 0;
PlugOffState plugConfirmation = PlugOffState::Blocked;
bool printerOfflineNotified = false;
PrintConfirm printConfirm = PrintConfirm::None;
uint32_t printConfirmAt = 0, printConfirmSession = 0;
uint32_t plugArmedAt = 0, toastAt = 0, tickAt = 0;
bool printerRenderedFresh = false, weatherRenderedFresh = false, aqiRenderedFresh = false;
long stopwatchRenderedSeconds = -1;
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
lv_obj_t *body = nullptr, *headerPanel = nullptr, *reminder = nullptr, *toast = nullptr;
lv_obj_t* forecastHeaderButton = nullptr;
bool purifierPowerPending = false;
// Break countdown inside the reminder dialog (eye 20 s, move 5 min).
lv_obj_t* reminderAction = nullptr;  // the dialog's primary button
bool breakCounting = false;          // a break countdown is running
bool breakFinished = false;          // countdown reached 0; button shows "Done"
uint32_t breakStartedAt = 0, breakDurationMs = 0;
uint32_t breakLastShown = 0;         // last whole second shown on the button

lv_obj_t *timeEditor = nullptr, *editTimeLabel = nullptr;
int editKind = 0, editSlot = -1;  // 1 = alarm, 2 = medicine dose
int initialAlarmMinute = 0;

void interact(lv_event_t* event);
enum class WeatherGlyph { None, Sun, PartlyCloudy, Cloud, Fog, Rain, Snow, Storm };
WeatherGlyph dayGlyphs[7] = {};
WeatherGlyph homeGlyph = WeatherGlyph::None;
enum class Artwork { House, Lamp, Plant, Fish, Plug, Printer, Layers, Work, Timer, Water, Clock };

void color(lv_obj_t* object, uint32_t rgb, lv_style_selector_t selector = 0) {
  lv_style_value_t previous{};
  const lv_color_t value = lv_color_hex(rgb);
  if (lv_obj_get_local_style_prop(object, LV_STYLE_BG_COLOR, &previous, selector) != LV_STYLE_RES_FOUND ||
      previous.color.full != value.full)
    lv_obj_set_style_bg_color(object, value, selector);
  if (lv_obj_get_local_style_prop(object, LV_STYLE_BG_OPA, &previous, selector) != LV_STYLE_RES_FOUND ||
      previous.num != LV_OPA_COVER)
    lv_obj_set_style_bg_opa(object, LV_OPA_COVER, selector);
}

void textColor(lv_obj_t* object, uint32_t rgb) {
  const lv_color_t value = lv_color_hex(rgb);
  if (lv_obj_get_style_text_color(object, LV_PART_MAIN).full != value.full)
    lv_obj_set_style_text_color(object, value, 0);
}

void position(lv_obj_t* object, lv_obj_t* parent, int x, int y) {
  lv_obj_set_pos(object, x, parent == body ? y - bodyTop : y);
}

lv_obj_t* box(lv_obj_t* parent, int x, int y, int w, int h, uint32_t rgb, int radius = 0) {
  auto* object = lv_obj_create(parent);
  lv_obj_remove_style_all(object);
  lv_obj_clear_flag(object, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
  position(object, parent, x, y);
  lv_obj_set_size(object, w, h);
  color(object, rgb);
  lv_obj_set_style_radius(object, radius, 0);
  return object;
}

lv_obj_t* label(lv_obj_t* parent, const char* value, int x, int y, int w,
                const lv_font_t* font = &lv_font_montserrat_16, uint32_t rgb = text,
                lv_text_align_t align = LV_TEXT_ALIGN_LEFT) {
  auto* object = lv_label_create(parent);
  position(object, parent, x, y);
  lv_obj_set_width(object, w);
  lv_obj_set_style_text_font(object, font, 0);
  lv_obj_set_style_text_color(object, lv_color_hex(rgb), 0);
  lv_obj_set_style_text_align(object, align, 0);
  lv_label_set_long_mode(object, LV_LABEL_LONG_DOT);
  lv_obj_set_height(object, lv_font_get_line_height(font));
  lv_label_set_text(object, value);
  return object;
}

lv_obj_t* wrappedLabel(lv_obj_t* parent, const char* value, int x, int y, int w,
                       const lv_font_t* font = &lv_font_montserrat_16, uint32_t rgb = text) {
  auto* object = label(parent, value, x, y, w, font, rgb);
  lv_label_set_long_mode(object, LV_LABEL_LONG_WRAP);
  lv_obj_set_height(object, LV_SIZE_CONTENT);
  return object;
}

void centerPrinterMetricLabel(lv_obj_t* label, int textWidth) {
  if (!label) return;
  const auto* font = &lv_font_montserrat_14;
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

void allowVerticalScroll(lv_obj_t* object) {
  lv_obj_add_flag(object, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(object, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(object, LV_SCROLLBAR_MODE_AUTO);
  color(object, muted, LV_PART_SCROLLBAR);
  lv_obj_set_style_width(object, 3, LV_PART_SCROLLBAR);
  lv_obj_set_style_radius(object, 2, LV_PART_SCROLLBAR);
}

lv_obj_t* list(lv_obj_t* parent, int y, int h) {
  auto* object = box(parent, margin, y, contentWidth, h, canvas);
  lv_obj_set_flex_flow(object, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(object, 6, 0);
  lv_obj_set_style_pad_left(object, 4, 0);
  allowVerticalScroll(object);
  return object;
}

void hidden(lv_obj_t* object, bool hide) {
  if (!object) return;
  if (hide) lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_clear_flag(object, LV_OBJ_FLAG_HIDDEN);
}

void put(lv_obj_t* object, const char* value) {
  if (object && strcmp(lv_label_get_text(object), value) != 0) lv_label_set_text(object, value);
}

template <typename... Args>
void format(lv_obj_t* object, const char* fmt, Args... args) {
  char buffer[112];
  snprintf(buffer, sizeof(buffer), fmt, args...);
  put(object, buffer);
}

void bind(lv_obj_t* object, lv_event_code_t event, Control control, int argument) {
  lv_obj_add_event_cb(object, interact, event,
                      reinterpret_cast<void*>(static_cast<intptr_t>(1 + control + (argument + 8) * 64)));
}

lv_obj_t* button(lv_obj_t* parent, const char* value, int x, int y, int w, int h,
                 Control control, int argument = 0, uint32_t rgb = amber) {
  auto* object = lv_btn_create(parent);
  lv_obj_remove_style_all(object);
  position(object, parent, x, y);
  lv_obj_set_size(object, w, h);
  color(object, rgb);
  color(object, rgb == surface ? raised : 0x70410C, LV_STATE_PRESSED);
  color(object, 0xBDB2A0, LV_STATE_DISABLED);
  lv_obj_set_style_radius(object, 10, 0);
  auto* caption = label(object, value, 0, 0, w - 8, &lv_font_montserrat_16,
                        rgb == surface ? text : white, LV_TEXT_ALIGN_CENTER);
  lv_obj_center(caption);
  bind(object, LV_EVENT_CLICKED, control, argument);
  return object;
}

void caption(lv_obj_t* object, const char* value) {
  if (object) put(lv_obj_get_child(object, 0), value);
}

void enabled(lv_obj_t* object, bool on) {
  if (!object || lv_obj_has_state(object, LV_STATE_DISABLED) == !on) return;
  if (on) lv_obj_clear_state(object, LV_STATE_DISABLED);
  else lv_obj_add_state(object, LV_STATE_DISABLED);
  auto* caption = lv_obj_get_child(object, 0);
  if (lv_obj_check_type(object, &lv_slider_class)) return;
  if (caption && lv_obj_check_type(caption, &lv_label_class) &&
      lv_label_get_text(caption)[0] != '\0') {
    // Buttons: do not dim with opacity. LVGL blends the button and its
    // caption label as separate layers, which leaves a visible band
    // behind the text (the stripes on dimmed Pause/Resume/Cancel).
    // A flat disabled colour + muted caption is uniform instead.
    lv_obj_set_style_opa(object, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(caption, lv_color_hex(on ? white : muted), 0);
  } else {
    // Sliders and toggles have no text caption, so opacity dimming is fine.
    lv_obj_set_style_opa(object, on ? LV_OPA_COVER : LV_OPA_50, 0);
  }
}

void toggleState(lv_obj_t* object, bool on) {
  if (!object) return;
  caption(object, on ? "On" : "Off");
  color(object, on ? green : surface);
  color(object, on ? 0x256B4C : raised, LV_STATE_PRESSED);
  textColor(lv_obj_get_child(object, 0), on ? white : text);
}

lv_obj_t* slider(lv_obj_t* parent, int x, int y, int w, int lo, int value,
                 Control control, lv_event_code_t event = LV_EVENT_RELEASED) {
  auto* object = lv_slider_create(parent);
  lv_obj_remove_style_all(object);
  position(object, parent, x, y);
  lv_obj_set_size(object, w, 12);
  color(object, raised);
  color(object, amber, LV_PART_INDICATOR);
  color(object, amber, LV_PART_KNOB);
  constexpr auto disabled = static_cast<lv_style_selector_t>(LV_STATE_DISABLED);
  color(object, 0xDED6C8, disabled);
  color(object, 0xBDB2A0, LV_PART_INDICATOR | disabled);
  color(object, 0xBDB2A0, LV_PART_KNOB | disabled);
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

void updateStopwatch() {
  if (!fields.stopwatch) return;
  const long seconds = g_timer.swElapsedMs(millis()) / 1000;
  if (seconds == stopwatchRenderedSeconds) return;
  stopwatchRenderedSeconds = seconds;
  duration(fields.stopwatch, seconds);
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
  if (code == 0 || code == 1) return WeatherGlyph::Sun;
  if (code == 2) return WeatherGlyph::PartlyCloudy;
  if (code == 45 || code == 48) return WeatherGlyph::Fog;
  if ((code >= 71 && code <= 77) || code == 85 || code == 86) return WeatherGlyph::Snow;
  if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82)) return WeatherGlyph::Rain;
  if (code >= 95 && code <= 99) return WeatherGlyph::Storm;
  return WeatherGlyph::Cloud;
}

void drawWeatherGlyph(lv_event_t* event) {
  const auto glyph = *static_cast<WeatherGlyph*>(lv_event_get_user_data(event));
  if (glyph == WeatherGlyph::None) return;

  lv_area_t bounds;
  lv_obj_get_coords(lv_event_get_target(event), &bounds);
  const int glyphWidth = lv_area_get_width(&bounds);
  const auto scale = [glyphWidth](int coordinate) { return (coordinate * glyphWidth + 11) / 22; };
  lv_draw_ctx_t* draw = lv_event_get_draw_ctx(event);
  const auto rectangle = [&](int x, int y, int w, int h, int radius, uint32_t rgb) {
    lv_draw_rect_dsc_t style;
    lv_draw_rect_dsc_init(&style);
    style.radius = scale(radius);
    style.bg_color = lv_color_hex(rgb);
    const lv_area_t area = {
        static_cast<lv_coord_t>(bounds.x1 + scale(x)), static_cast<lv_coord_t>(bounds.y1 + scale(y)),
        static_cast<lv_coord_t>(bounds.x1 + scale(x + w) - 1),
        static_cast<lv_coord_t>(bounds.y1 + scale(y + h) - 1)};
    lv_draw_rect(draw, &style, &area);
  };
  const auto line = [&](int x, int y, int u, int v, uint32_t rgb) {
    lv_draw_line_dsc_t style;
    lv_draw_line_dsc_init(&style);
    style.color = lv_color_hex(rgb);
    style.width = scale(1);
    const lv_point_t from = {static_cast<lv_coord_t>(bounds.x1 + scale(x)), static_cast<lv_coord_t>(bounds.y1 + scale(y))};
    const lv_point_t to = {static_cast<lv_coord_t>(bounds.x1 + scale(u)), static_cast<lv_coord_t>(bounds.y1 + scale(v))};
    lv_draw_line(draw, &style, &from, &to);
  };

  constexpr uint32_t sun = 0xC07A1A, cloud = 0x716981, wet = 0x376EA5;

  if (glyph == WeatherGlyph::Sun) {
    rectangle(7, 4, 8, 8, 4, sun);
    line(11, 0, 11, 2, sun);
    line(11, 13, 11, 15, sun);
    line(3, 8, 5, 8, sun);
    line(16, 8, 18, 8, sun);
    line(5, 2, 7, 4, sun);
    line(15, 4, 17, 2, sun);
    line(5, 14, 7, 12, sun);
    line(15, 12, 17, 14, sun);
    return;
  }

  if (glyph == WeatherGlyph::PartlyCloudy) rectangle(3, 0, 9, 9, 4, sun);
  const bool cloudOnly = glyph == WeatherGlyph::Cloud || glyph == WeatherGlyph::PartlyCloudy;
  const int top = cloudOnly ? 4 : 1;
  rectangle(8, top, 9, 9, 4, cloud);
  rectangle(4, top + 4, 15, 6, 3, cloud);

  if (glyph == WeatherGlyph::Fog) {
    line(4, 12, 17, 12, cloud);
    line(6, 15, 19, 15, cloud);
  } else if (glyph == WeatherGlyph::Rain) {
    for (int x = 7; x <= 16; x += 4) line(x, 12, x - 1, 15, wet);
  } else if (glyph == WeatherGlyph::Snow) {
    rectangle(6, 12, 2, 2, 1, wet);
    rectangle(11, 14, 2, 2, 1, wet);
    rectangle(16, 12, 2, 2, 1, wet);
  } else if (glyph == WeatherGlyph::Storm) {
    line(12, 10, 9, 13, sun);
    line(9, 13, 13, 13, sun);
    line(13, 13, 10, 16, sun);
  }
}

void drawArtwork(lv_event_t* event) {
  lv_area_t bounds;
  lv_obj_get_coords(lv_event_get_target(event), &bounds);
  auto* draw = lv_event_get_draw_ctx(event);
  const auto shape = [&](int x, int y, int w, int h, int radius, uint32_t fill) {
    lv_draw_rect_dsc_t style;
    lv_draw_rect_dsc_init(&style);
    style.bg_color = lv_color_hex(fill);
    style.radius = radius;
    const lv_area_t area = {
      static_cast<lv_coord_t>(bounds.x1 + x), static_cast<lv_coord_t>(bounds.y1 + y),
      static_cast<lv_coord_t>(bounds.x1 + x + w - 1), static_cast<lv_coord_t>(bounds.y1 + y + h - 1)
    };
    lv_draw_rect(draw, &style, &area);
  };
  const auto stroke = [&](int x, int y, int u, int v, uint32_t fill) {
    lv_draw_line_dsc_t style;
    lv_draw_line_dsc_init(&style);
    style.color = lv_color_hex(fill);
    style.width = 2;
    style.round_start = style.round_end = true;
    const lv_point_t start{static_cast<lv_coord_t>(bounds.x1 + x), static_cast<lv_coord_t>(bounds.y1 + y)};
    const lv_point_t end{static_cast<lv_coord_t>(bounds.x1 + u), static_cast<lv_coord_t>(bounds.y1 + v)};
    lv_draw_line(draw, &style, &start, &end);
  };
  constexpr uint32_t gold = 0xD89027, teal = 0x28796E, sky = 0xDCEEF5;
  const auto art = static_cast<Artwork>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
  switch (art) {
    case Artwork::House:
      shape(6, 11, 16, 13, 3, teal);
      stroke(3, 12, 14, 3, teal);
      stroke(14, 3, 25, 12, teal);
      shape(12, 16, 5, 8, 2, surface);
      break;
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
      shape(14, 4, 10, 7, 4, teal);
      shape(7, 17, 14, 8, 2, amber);
      break;
    case Artwork::Fish:
      shape(8, 7, 17, 13, 7, blue);
      stroke(3, 8, 10, 14, blue);
      stroke(3, 20, 10, 14, blue);
      shape(19, 11, 3, 3, 2, white);
      break;
    case Artwork::Plug:
      shape(6, 9, 16, 12, 5, teal);
      stroke(10, 4, 10, 11, teal);
      stroke(18, 4, 18, 11, teal);
      stroke(14, 20, 14, 25, teal);
      break;
    case Artwork::Printer:
      shape(4, 3, 20, 3, 1, teal);
      shape(4, 4, 3, 19, 1, teal);
      shape(21, 4, 3, 19, 1, teal);
      stroke(7, 10, 21, 10, teal);
      shape(11, 8, 7, 6, 2, teal);
      shape(13, 14, 3, 2, 1, gold);
      shape(11, 17, 7, 3, 1, gold);
      shape(7, 20, 14, 2, 1, amber);
      shape(2, 22, 24, 4, 2, teal);
      shape(19, 23, 5, 2, 1, sky);
      break;
    case Artwork::Layers:
      shape(4, 6, 20, 4, 2, teal);
      shape(4, 12, 20, 4, 2, teal);
      shape(4, 18, 20, 4, 2, gold);
      break;
    case Artwork::Work:
      shape(3, 5, 22, 15, 3, teal);
      shape(6, 8, 16, 9, 1, sky);
      stroke(14, 20, 14, 24, teal);
      stroke(9, 24, 19, 24, teal);
      break;
    case Artwork::Timer:
      shape(4, 6, 20, 20, 10, amber);
      shape(7, 9, 14, 14, 7, surface);
      stroke(14, 1, 14, 6, amber);
      stroke(14, 12, 14, 16, amber);
      stroke(14, 16, 18, 16, amber);
      break;
    case Artwork::Clock:
      shape(4, 4, 20, 20, 10, amber);
      shape(6, 6, 16, 16, 8, canvas);
      stroke(14, 9, 14, 14, amber);
      stroke(14, 14, 18, 14, amber);
      break;
    case Artwork::Water:
      shape(5, 11, 18, 15, 8, blue);
      stroke(14, 3, 7, 15, blue);
      stroke(14, 3, 21, 15, blue);
      shape(10, 10, 8, 10, 3, blue);
      stroke(9, 17, 10, 21, sky);
      break;
  }
}

lv_obj_t* illustrate(lv_obj_t* parent, int x, int y, Artwork art) {
  auto* image = box(parent, x, y, 28, 28, surface);
  lv_obj_set_style_bg_opa(image, LV_OPA_TRANSP, 0);
  lv_obj_add_event_cb(image, drawArtwork, LV_EVENT_DRAW_MAIN,
                      reinterpret_cast<void*>(static_cast<intptr_t>(art)));
  return image;
}

void pageIcon(lv_obj_t* parent, Page page, int x, int y) {
  constexpr Artwork icons[] = {Artwork::House, Artwork::Lamp, Artwork::Printer, Artwork::Work, Artwork::Timer};
  if (page == Settings) {
    label(parent, LV_SYMBOL_SETTINGS, x, y + 2, 28, &lv_font_montserrat_20, green, LV_TEXT_ALIGN_CENTER);
  } else {
    illustrate(parent, x, y, icons[page]);
  }
}

void alignButtonText(lv_obj_t* object, int w, int inset) {
  auto* name = lv_obj_get_child(object, 0);
  lv_obj_set_width(name, w - inset - 6);
  lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_LEFT, 0);
  lv_obj_align(name, LV_ALIGN_LEFT_MID, inset, 0);
}

lv_obj_t* viewButton(const char* title, int x, int y, int w, int h, View target,
                     uint32_t fill = surface) {
  return button(body, title, x, y, w, h, OpenView, static_cast<int>(target), fill);
}

void header(const char* title, bool back = false, int controlX = 232, int controlWidth = 80) {
  static const char* lastTitle = nullptr;
  static int lastX = 0, lastWidth = 0;
  static Page lastPage = PageCount;
  static View lastTarget = View::Main, lastIcon = View::Main;
  const View target = !back ? View::Menu : view == View::Menu ? menuReturn : View::Main;
  const View icon = view == View::Menu || view == View::Plug ? view : View::Main;
  if (lastTitle && strcmp(lastTitle, title) == 0 && lastX == controlX && lastWidth == controlWidth &&
      lastPage == active && lastTarget == target && lastIcon == icon) return;
  lastTitle = title;
  lastX = controlX;
  lastWidth = controlWidth;
  lastPage = active;
  lastTarget = target;
  lastIcon = icon;
  lv_obj_clean(headerPanel);
  forecastHeaderButton = nullptr;
  int titleX = margin;
  if (controlX == 232) {
    if (icon == View::Menu) label(headerPanel, LV_SYMBOL_LIST, 10, 17, 28, &lv_font_montserrat_20, green);
    else if (icon == View::Plug) illustrate(headerPanel, margin, 15, Artwork::Plug);
    else pageIcon(headerPanel, active, margin, 15);
    titleX = 42;
  }
  label(headerPanel, title, titleX, 17, controlX - titleX - margin, &lv_font_montserrat_20);
  button(headerPanel, back ? LV_SYMBOL_LEFT " Back" : LV_SYMBOL_LIST " Menu",
         controlX, margin, controlWidth, touchHeight, OpenView, static_cast<int>(target), surface);
  if (view == View::Hourly)
    forecastHeaderButton = button(headerPanel, TempCelsius, 204, margin, 108, touchHeight,
                                  ForecastMode, 0, amber);
}

void buildMenu() {
  header("Menu", true);
  for (int i = 0; i < PageCount; ++i) {
    auto* item = button(body, pageNames[i], margin + 156 * (i % 2), contentTop + 58 * (i / 2),
                        148, 54, OpenPage, i, surface);
    color(item, i == active ? 0xD6E6D9 : surface);
    color(item, raised, LV_STATE_PRESSED);
    pageIcon(item, static_cast<Page>(i), 12, 13);
    alignButtonText(item, 148, 50);
  }
}

void buildHome() {
  if (view == View::Conditions || view == View::Purifier) {
    header("Conditions", true);
    const bool indoor = view == View::Purifier;
    viewButton("Weather", margin, contentTop, 148, touchHeight, View::Conditions, indoor ? surface : green);
    viewButton(purifierData.name, 164, contentTop, 148, touchHeight, View::Purifier, indoor ? green : surface);
    if (indoor) {
      auto* pm = box(body, margin, 111, contentWidth, 66, 0xDCECE0, 8);
      label(pm, "Indoor PM2.5", 10, 5, 135, &lv_font_montserrat_14, muted);
      fields.purifierPm = label(pm, "--", 10, 25, 74, &lv_font_montserrat_28);
      label(pm, "ug/m3", 75, 39, 55, &lv_font_montserrat_14);
      fields.purifierStatus = button(pm, "", 148, 11, 146, touchHeight, NetAction, 4, surface);
      lv_obj_t** values[] = {&fields.purifierTemp, &fields.purifierHumidity, &fields.purifierFilter};
      const char* names[] = {"Room temp", "Humidity", "Filter left"};
      for (int i = 0; i < 3; ++i) {
        auto* metric = box(body, margin + i * 104, 183, 96, 49, surface, 8);
        label(metric, names[i], 8, 5, 82, &lv_font_montserrat_12, muted);
        *values[i] = label(metric, "--", 8, 23, 82, &lv_font_montserrat_20);
      }
      uiUpdatePurifier(purifierData);
      return;
    }
    auto* rows = list(body, 106, 126);
    auto* place = box(rows, 0, 0, 292, 32, canvas);
    fields.location = wrappedLabel(place, "", 0, 0, 144, &lv_font_montserrat_14);
    fields.weather = wrappedLabel(place, "", 148, 0, 144, &lv_font_montserrat_14);
    lv_obj_align(fields.location, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_align(fields.weather, LV_ALIGN_LEFT_MID, 148, 0);
    lv_obj_set_style_text_align(fields.location, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_align(fields.weather, LV_TEXT_ALIGN_CENTER, 0);
    constexpr int cardHeight = 42, cardGap = 4;
    auto* metrics = box(rows, 0, 0, 292, 2 * cardHeight + cardGap, canvas);
    const char* names[] = {"Feels like", "Rain chance", "Humidity", "Wind"};
    for (int i = 0; i < 4; ++i) {
      auto* row = box(metrics, 148 * (i % 2), (cardHeight + cardGap) * (i / 2), 144, cardHeight, surface, 6);
      label(row, names[i], 8, 4, 128, &lv_font_montserrat_14, muted);
      fields.weatherValue[i] = label(row, "--", 8, 21, 128, &lv_font_montserrat_16);
    }
    return;
  }

  if (view == View::Hourly || view == View::Daily) {
    const bool hourly = view == View::Hourly;
    if (hourly) header("Forecast", true, 120, 76);
    else header("Forecast", true);
    viewButton("24 hours", margin, contentTop, 148, touchHeight, View::Hourly, hourly ? green : surface);
    viewButton("7 days", 164, contentTop, 148, touchHeight, View::Daily, hourly ? surface : green);
    if (hourly) {
      auto* hours = box(body, margin, 110, contentWidth, 105, surface, 10);
      for (int i = 0; i < 8; ++i) {
        const int x = 38 * i;
        fields.hourValue[i] = label(hours, "--", x, 6, 38, &lv_font_montserrat_14, text, LV_TEXT_ALIGN_CENTER);
        fields.bar[i] = box(hours, x + 11, HourBarBottom - 2, 16, 2, amber, 3);
        fields.hour[i] = label(hours, "--", x, HourBarBottom + 3, 38, &lv_font_montserrat_14, muted, LV_TEXT_ALIGN_CENTER);
      }
      fields.forecastTitle = forecastHeaderButton;
    } else {
      auto* days = box(body, margin, 116, contentWidth, 100, surface, 10);
      for (int i = 0; i < 7; ++i) {
        const int x = 1 + 43 * i;
        fields.day[i] = label(days, "--", x, 10, 43, &lv_font_montserrat_14, muted, LV_TEXT_ALIGN_CENTER);
        fields.dayGlyph[i] = box(days, x + 4, 32, 34, 27, surface);
        lv_obj_add_event_cb(fields.dayGlyph[i], drawWeatherGlyph, LV_EVENT_DRAW_MAIN, &dayGlyphs[i]);
        fields.dayRange[i] = label(days, "--", x, 64, 43, &lv_font_montserrat_16, text, LV_TEXT_ALIGN_CENTER);
      }
    }
    return;
  }

  header("Home");
  fields.clock = label(body, "--:--", margin, contentTop, 164, &lv_font_montserrat_48);
  fields.temp = label(body, "--", 174, contentTop, 138, &lv_font_montserrat_48, text, LV_TEXT_ALIGN_RIGHT);
  lv_label_set_long_mode(fields.temp, LV_LABEL_LONG_CLIP);
  fields.weather = label(body, "Weather offline", 154, 117, 158, &lv_font_montserrat_16,
                         muted, LV_TEXT_ALIGN_RIGHT);
  fields.weatherArt = box(body, 267, 143, 44, 34, canvas);
  lv_obj_add_event_cb(fields.weatherArt, drawWeatherGlyph, LV_EVENT_DRAW_MAIN, &homeGlyph);
  fields.date = label(body, "Syncing time", 10, 117, 138, &lv_font_montserrat_16, muted);
  fields.airPill = box(body, margin, 151, 148, 27, surface, 10);
  fields.air = label(fields.airPill, "AQI --", 0, 0, 140, &lv_font_montserrat_16,
                     text, LV_TEXT_ALIGN_CENTER);
  lv_obj_center(fields.air);
  viewButton(LV_SYMBOL_GPS " Conditions", margin, footerY, 148, actionHeight, View::Conditions);
  viewButton(LV_SYMBOL_LIST " Forecast", 164, footerY, 148, actionHeight, View::Hourly);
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
    header("Add minutes", true);
    fields.countdown = label(body, "--:--", margin, 62, contentWidth, &lv_font_montserrat_28,
                             text, LV_TEXT_ALIGN_CENTER);
    constexpr int minutes[] = {1, 5, 10, 15};
    const char* names[] = {"+1 minute", "+5 minutes", "+10 minutes", "+15 minutes"};
    for (int i = 0; i < 4; ++i) {
      button(body, names[i], margin + 156 * (i % 2), 110 + 60 * (i / 2),
             148, 52, CountdownPreset, minutes[i], green);
    }
    return;
  }
  header("Timer");
  constexpr View modes[] = {View::Main, View::Stopwatch, View::Alarms};
  const char* names[] = {"Timer", "Stopwatch", "Alarms"};
  for (int i = 0; i < 3; ++i) {
    viewButton(names[i], margin + 104 * i, contentTop, 96, touchHeight, modes[i],
               view == modes[i] ? green : surface);
  }
  if (view == View::Alarms) {
    for (int i = 0; i < 2; ++i) {
      const int y = 116 + 58 * i;
      label(body, i == 0 ? "Alarm 1" : "Alarm 2", 12, y + 15, 79);
      fields.alarm[i] = timeButton(body, 94, y, 126, 50, AlarmTime, i, &lv_font_montserrat_28);
      fields.alarmToggle[i] = button(body, "Off", 228, y, 84, 50, AlarmToggle, i, surface);
    }
  } else if (view == View::Stopwatch) {
    fields.stopwatch = label(body, "--:--", margin, 114, contentWidth, &lv_font_montserrat_48,
                             text, LV_TEXT_ALIGN_CENTER);
    button(body, LV_SYMBOL_REFRESH " Reset", margin, footerY, 148, actionHeight, StopwatchClear, 0, danger);
    fields.swButton = button(body, "Start", 164, footerY, 148, actionHeight, StopwatchToggle, 0, green);
  } else {
    fields.countdown = label(body, "--:--", margin, 114, contentWidth, &lv_font_montserrat_48,
                             text, LV_TEXT_ALIGN_CENTER);
    viewButton(LV_SYMBOL_PLUS " Time", margin, footerY, 94, actionHeight, View::Presets);
    button(body, "Cancel", 110, footerY, 96, actionHeight, CountdownClear, 0, danger);
    fields.cdButton = button(body, "Start", 214, footerY, 98, actionHeight, CountdownToggle, 0, green);
  }
}

void deviceButton(const char* title, int index, int x, int y, int w, int h) {
  constexpr Artwork icons[] = {Artwork::Lamp, Artwork::Plant, Artwork::Fish, Artwork::Plug};
  auto* device = button(body, "", x, y, w, h, NetAction, index, surface);
  fields.device[index] = device;
  fields.lightStatus[index] = label(device, "Offline", 10, h - 26, w - 48, &lv_font_montserrat_16, muted);
  label(device, title, 10, 4, w - 48, &lv_font_montserrat_16);
  illustrate(device, w - 36, 14, icons[index]);
}

void buildLights() {
  if (view == View::Bulb) {
    header("Bedroom options", true);
    auto* rows = list(body, contentTop, height - contentTop - margin);
    auto* power = button(rows, "Off", 0, 0, 292, touchHeight, NetAction, 0, surface);
    fields.device[0] = power;
    fields.lightStatus[0] = lv_obj_get_child(power, 0);
    auto* sliders = box(rows, 0, 0, 292, 134, canvas);
    fields.brightnessValue = label(sliders, "Brightness --", 4, 0, 284);
    fields.bright = slider(sliders, 18, 39, 254, 0, 50, Brightness);
    label(sliders, "White tone", 4, 67, 284);
    fields.tempSlider = slider(sliders, 18, 106, 254, 0, 50, Temperature);
    const char* presets[] = {"Warm", "Cool", "Red", "Green", "Blue"};
    auto* grid = box(rows, 0, 0, 292, 148, canvas);
    for (int i = 0; i < 5; ++i) {
      fields.lightPreset[i] = button(grid, presets[i], 150 * (i % 2), 50 * (i / 2),
                                     142, touchHeight, LightPreset, i);
    }
    return;
  }
  if (view == View::Plug) {
    header("Plug i7", true);
    fields.power = label(body, "-- W  -- A", 12, 72, 296, &lv_font_montserrat_28);
    fields.energy = label(body, "-- kWh today", 12, 116, 296, &lv_font_montserrat_20);
    fields.device[3] = button(body, "Offline", margin, footerY, contentWidth, actionHeight, NetAction, 3);
    fields.lightStatus[3] = lv_obj_get_child(fields.device[3], 0);
    return;
  }
  header("Lights");
  const char* names[] = {"Bedroom", "Terrarium", "Fish Tank", "Plug i7"};
  for (int i = 0; i < 4; ++i) {
    deviceButton(names[i], i, margin + 156 * (i % 2), 56 + 64 * (i / 2), 148, 56);
  }
  viewButton(LV_SYMBOL_SETTINGS " Bulb options", margin, footerY, 148, actionHeight, View::Bulb);
  viewButton(LV_SYMBOL_CHARGE " Plug details", 164, footerY, 148, actionHeight, View::Plug);
}

void buildPrinter() {
  if (view == View::PrintDetails) {
    header("Print details", true);
    auto* rows = list(body, contentTop, 116);
    auto* metrics = box(rows, 0, 0, 292, 82, surface, 10);
    fields.head = label(metrics, "", 8, 8, 132, &lv_font_montserrat_14);
    fields.bed = label(metrics, "", 162, 8, 122, &lv_font_montserrat_14);
    fields.fan = label(metrics, "", 8, 33, 132, &lv_font_montserrat_14);
    fields.z = label(metrics, "", 162, 33, 122, &lv_font_montserrat_14);
    fields.printFilament = label(metrics, "", 8, 58, 132, &lv_font_montserrat_14);
    fields.printFinish = label(metrics, "", 162, 58, 122, &lv_font_montserrat_14);
    fields.printerState = wrappedLabel(rows, "", 0, 0, 286, &lv_font_montserrat_20);
    fields.file = wrappedLabel(rows, "--", 0, 0, 286);
    fields.printMessage = wrappedLabel(rows, "", 0, 0, 286, &lv_font_montserrat_16, muted);
    fields.printTime = label(rows, "", 0, 0, 286);
    fields.printPower = label(rows, "", 0, 0, 286);
    fields.cancelButton = button(body, "Cancel print", margin, footerY, contentWidth, actionHeight,
                                 PrinterCancel, 0, danger);
    return;
  }
  header("Printer");
  fields.printerState = label(body, "Offline", 12, 62, 152, &lv_font_montserrat_20);
  lv_obj_set_height(fields.printerState, 2 * lv_font_montserrat_20.line_height);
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
  fields.printMessage = label(body, "", 12, 161, 296, &lv_font_montserrat_14, muted);
  viewButton(LV_SYMBOL_LIST " Details", margin, footerY, 148, actionHeight, View::PrintDetails);
  fields.pauseButton = button(body, LV_SYMBOL_PAUSE " Pause", 164, footerY, 148, actionHeight, PrinterToggle, 0, green);
  fields.resumeButton = button(body, LV_SYMBOL_PLAY " Resume", 164, footerY, 148, actionHeight, PrinterToggle, 1, green);
}

bool weatherFresh(const WeatherData& data, uint32_t now) {
  return data.ok && now - data.updatedMs < WeatherFreshMs;
}

bool airQualityFresh(const WeatherData& data, uint32_t now) {
  return data.aqi >= 0 && now - data.aqiUpdatedMs < AirQualityFreshMs;
}

bool printerFresh() {
  return printerData.ok && millis() - printerData.updatedMs <= PrinterFreshMs;
}

void updateAwakeCaption(lv_obj_t* button) {
  if (!uiAwakeSeconds()) caption(button, "Awake Always");
  else format(lv_obj_get_child(button, 0), "Awake %ds", uiAwakeSeconds());
}

void updateSettingsWifi() {
  format(fields.wifi, "Wi-Fi: %s", ssid);
  format(fields.ip, "IP: %s", ip);
  if (*setupPassword) format(fields.wifiDetail, "Setup key: %s", setupPassword);
  else put(fields.wifiDetail, clockReady() ? "Time ready" : WaitingForTime);
}

void updateSettingsOtaUrl() {
  if (strcmp(ip, "--") == 0) put(fields.otaUrl, "Web OTA: connect to Wi-Fi");
  else format(fields.otaUrl, "Web OTA: http://%s/update", ip);
}

void buildSettings() {
  if (view == View::Display) {
    header("Display & sound", true);
    fields.brightnessValue = label(body, "", 12, 63, 296);
    format(fields.brightnessValue, "Brightness %d%%", backlight);
    slider(body, 25, 103, 270, 10, backlight, Backlight, LV_EVENT_VALUE_CHANGED);
    auto* awake = button(body, "", margin, 130, contentWidth, touchHeight, AwakeMode, 0, green);
    updateAwakeCaption(awake);
    button(body, soundEnabled() ? "Sound On" : "Mute", margin, footerY, 148, actionHeight,
           SoundToggle, 0, soundEnabled() ? green : danger);
    button(body, "Rotate 180°", 164, footerY, 148, actionHeight, FlipDisplay, 0, green);
  } else if (view == View::Wifi) {
    header("Wi-Fi", true);
    auto* rows = list(body, contentTop, 116);
    fields.wifi = wrappedLabel(rows, "", 0, 0, 286, &lv_font_montserrat_20);
    fields.ip = label(rows, "", 0, 0, 286);
    fields.wifiDetail = label(rows, "", 0, 0, 286, &lv_font_montserrat_16);
    fields.status = wrappedLabel(rows, wifiStatus, 0, 0, 286, &lv_font_montserrat_16, muted);
#ifdef DESKBUDDY_WOKWI
    button(body, "Connect Wi-Fi", margin, footerY, contentWidth, actionHeight, NetAction, 10, green);
#else
    button(body, "Wi-Fi setup", margin, footerY, contentWidth, actionHeight, NetAction, 10, green);
#endif
    updateSettingsWifi();
  } else if (view == View::Update) {
    header("Firmware update", true);
    label(body, "DeskBuddy v" DESKBUDDY_VERSION, 12, 59, 296);
#ifdef DESKBUDDY_WOKWI
    auto* rows = list(body, 94, 82);
    fields.status = wrappedLabel(rows, *updateStatus ? updateStatus : "Rebuild and restart Wokwi to install.",
                                 0, 0, 280);
    fields.githubUpdateButton = button(body, "Check update", margin, footerY, 148, actionHeight,
                                       NetAction, 12, green);
    button(body, "Web OTA info", 164, footerY, 148, actionHeight, NetAction, 11);
#else
    fields.otaUrl = wrappedLabel(body, "", 12, 83, 296, &lv_font_montserrat_14, muted);
    auto* rows = list(body, 126, 50);
    fields.status = wrappedLabel(rows, updateStatus, 0, 0, 280);
    fields.githubUpdateButton = button(body, githubUpdateAvailable ? "Install update" : "Check update",
                                       margin, footerY, 148, actionHeight, NetAction, 12, green);
    button(body, "Open web OTA", 164, footerY, 148, actionHeight, NetAction, 11, green);
    updateSettingsOtaUrl();
#endif
  } else {
    header("Settings");
    viewButton(LV_SYMBOL_VOLUME_MID "  Display & sound", margin, 60, contentWidth, 52, View::Display);
    viewButton(LV_SYMBOL_WIFI "  Wi-Fi", margin, 120, contentWidth, 52, View::Wifi);
    viewButton(LV_SYMBOL_DOWNLOAD "  Update", margin, 180, contentWidth, 52, View::Update);
  }
}

void buildWork() {
  if (view == View::Medicine) {
    header("Medicine", true);
    label(body, "Doses", 12, 73, 140);
    fields.medCount = button(body, "", 164, 60, 148, touchHeight, MedCount, 1, green);
    for (int i = 0; i < WORK_MED_MAX; ++i) {
      auto* row = box(body, margin + 156 * (i % 2), 112 + 60 * (i / 2), 148, 52, canvas);
      fields.medRow[i] = row;
      fields.medTime[i] = timeButton(row, 0, 0, 88, 52, MedTime, i, &lv_font_montserrat_20);
      fields.medToggle[i] = button(row, "Off", 94, 0, 54, 52, MedToggle, i, surface);
    }
    return;
  }
  if (view == View::WorkReminders) {
    header("Work reminders", true);
    auto* rows = list(body, contentTop, height - contentTop - margin);
    fields.move = label(rows, "", 0, 0, 292);
    fields.waterReminder = label(rows, "", 0, 0, 292);
    label(rows, "Water goal: 250 ml/h", 0, 0, 292, &lv_font_montserrat_16, muted);
    label(rows, LV_SYMBOL_EYE_OPEN "  Eyes 20-20-20", 0, 0, 292, &lv_font_montserrat_20);
    wrappedLabel(rows, "Every 20 min, look 20 ft away for 20 s.", 0, 0, 286);
    return;
  }
  header("Work");
  fields.workTime = label(body, "00:00", 12, 49, 172, &lv_font_montserrat_48);
  lv_label_set_long_mode(fields.workTime, LV_LABEL_LONG_CLIP);
  illustrate(body, 278, 89, Artwork::Water);
  fields.water = label(body, "", 191, 62, 121, &lv_font_montserrat_20, text, LV_TEXT_ALIGN_RIGHT);
  fields.workState = label(body, "", 12, 104, 172, &lv_font_montserrat_14, muted);
  fields.move = label(body, "", 12, 121, 148, &lv_font_montserrat_14);
  fields.waterReminder = label(body, "", 164, 121, 148, &lv_font_montserrat_14);
  fields.workButton = button(body, "Start", margin, 140, 96, touchHeight, WorkToggle, 0, green);
  fields.workPause = button(body, "Pause", 112, 140, 96, touchHeight, WorkPause, 0, green);
  auto* addWater = button(body, LV_SYMBOL_TINT " +1 cup", 216, 140, 96, touchHeight, WaterPlus, 0, blue);
  color(addWater, 0x175A8F, LV_STATE_PRESSED);
  viewButton(LV_SYMBOL_BELL " Reminders", margin, 192, 148, touchHeight, View::WorkReminders);
  viewButton(LV_SYMBOL_PLUS " Medicine", 164, 192, 148, touchHeight, View::Medicine);
}

void rebuildPage() {
  printConfirm = PrintConfirm::None;
  plugConfirmation = PlugOffState::Blocked;
  stopwatchRenderedSeconds = -1;
  if (toast) {
    lv_obj_del(toast);
    toast = nullptr;
  }
  lv_obj_clean(body);
  fields = Fields{};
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
  // No toast on success: the switch/slider itself shows the new state.
  if (!networkRequest(action, a, b, c)) uiShowToast("Network busy. Try again.");
}

void togglePlugPower() {
  if (!plugData.ok) return;
  if (!plugData.on) {
    plugConfirmation = PlugOffState::Blocked;
    request(NetworkAction::PlugPower, 1);
    return;
  }

  const auto state = plugOffState(printerData, printerFresh());
  if (state == PlugOffState::Blocked) {
    plugConfirmation = PlugOffState::Blocked;
    uiShowToast("Plug stays on: printer not confirmed idle");
    return;
  }

  const uint32_t now = millis();
  if (plugConfirmation != state || plugCommandExpired(now, plugArmedAt)) {
    plugConfirmation = state;
    plugArmedAt = now;
    uiShowToast(state == PlugOffState::Offline ? "Printer offline.\nTap again to cut power." :
                                               "Tap again to turn off Plug i7");
    return;
  }

  plugConfirmation = PlugOffState::Blocked;
  request(NetworkAction::PlugPower, 0, state == PlugOffState::Offline);
}

void clearPrinterConfirmation() {
  if (printConfirm == PrintConfirm::Pause) caption(fields.pauseButton, LV_SYMBOL_PAUSE " Pause");
  if (printConfirm == PrintConfirm::Cancel) caption(fields.cancelButton, "Cancel print");
  printConfirm = PrintConfirm::None;
}

void confirmPrinterAction(PrintConfirm action) {
  const uint32_t now = millis();
  if (printConfirm == action && printConfirmSession == printerData.session &&
      now - printConfirmAt < PrintConfirmMs) {
    clearPrinterConfirmation();
    const auto command = action == PrintConfirm::Pause ? NetworkAction::PrinterPause : NetworkAction::PrinterCancel;
    if (!networkRequestForPrint(command, printerData.session)) uiShowToast("Network busy. Try again.");
    return;
  }
  clearPrinterConfirmation();
  printConfirm = action;
  printConfirmAt = now;
  printConfirmSession = printerData.session;
  caption(action == PrintConfirm::Pause ? fields.pauseButton : fields.cancelButton, "Confirm?");
}

void hideReminder() {
#ifdef DESKBUDDY_WOKWI
  if (reminder) Serial.printf("Dialog closed %d\n", reminderKind);
#endif
  if (reminder) lv_obj_del_async(reminder);
  reminder = nullptr;
  reminderKind = 0;
  reminderSlot = -1;
  reminderAction = nullptr;
  breakCounting = false;
  breakFinished = false;
  alarmLoopStop();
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
  alarmLoopStop();
}

// What tapping the dialog's primary button does (shared by the real tap
// handler and the sim-only dialog button, since touch does not work in
// the simulator).
void reminderSnoozeTap() {
  if (!reminder || reminderKind < 1 || reminderKind > 4) return;
  if (reminderKind == 1) workSnoozeWater();
  if (reminderKind == 2) workSnoozeMove();
  if (reminderKind == 3) workSnoozeEye();
  if (reminderKind == 4) workMedSnooze(reminderSlot);
  hideReminder();
}

void reminderActionTap() {
  if (!reminder) return;
  if ((reminderKind == 2 || reminderKind == 3) && breakCounting) return;
  if ((reminderKind == 2 || reminderKind == 3) && !breakFinished) {
    startBreakCountdown(reminderKind);
    return;
  }
  if (reminderKind == 1) workAddGlass();
  if (reminderKind == 4) workMedTaken(reminderSlot);
  if (reminderKind == MissedMedicineReminder) workMedDismiss(reminderSlot);
  hideReminder();
}

// ---------- Time editor: tap a time (alarm / medicine) to open it. ----------
// The old behaviour (+10 min per tap, no way back) took up to 144 taps to
// reach a time. The editor has H-/H+ and M-/M+ (5 min steps) plus Done,
// so any time is at most ~12 hour taps + ~11 minute taps away, and it can
// also go backwards. It reuses the reminder overlay pattern.
void refreshEditTime() {
  if (!editTimeLabel) return;
  if (editKind == 1 && editSlot >= 0 && editSlot < 2) {
    const auto& alarm = g_timer.alarms[editSlot];
    format(editTimeLabel, "%02d:%02d", alarm.hour, alarm.minute);
  } else if (editKind == 2 && editSlot >= 0 && editSlot < WORK_MED_MAX) {
    const auto& med = g_work.meds[editSlot];
    format(editTimeLabel, "%02d:%02d", med.hour, med.minute);
  }
}

void closeTimeEditor() {
  if (timeEditor) lv_obj_del_async(timeEditor);
  timeEditor = nullptr;
  editTimeLabel = nullptr;
  editKind = 0;
  editSlot = -1;
}

void showTimeEditor(int kind, int slot) {
  if (!body || reminder || timeEditor) return;
  if (kind == 1 && (slot < 0 || slot >= 2)) return;
  if (kind == 2 && (slot < 0 || slot >= WORK_MED_MAX)) return;
  editKind = kind;
  editSlot = slot;
  if (kind == 1) {
    const auto& alarm = g_timer.alarms[slot];
    initialAlarmMinute = alarm.hour * 60 + alarm.minute;
  }
  timeEditor = box(lv_layer_top(), 0, 0, width, height, canvas);
  lv_obj_add_flag(timeEditor, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(timeEditor, LV_OBJ_FLAG_GESTURE_BUBBLE);
  color(timeEditor, text);
  lv_obj_set_style_bg_opa(timeEditor, LV_OPA_50, 0);
  auto* dialog = box(timeEditor, margin, 12, contentWidth, 216, surface, 12);
  lv_obj_set_style_border_width(dialog, 2, 0);
  lv_obj_set_style_border_color(dialog, lv_color_hex(amber), 0);
  char title[24];
  if (kind == 1) snprintf(title, sizeof(title), "Alarm %d", slot + 1);
  else snprintf(title, sizeof(title), "Medicine %d", slot + 1);
  label(dialog, title, 12, 10, 280, &lv_font_montserrat_20);
  editTimeLabel = label(dialog, "--:--", 12, 40, 280, &lv_font_montserrat_48, text, LV_TEXT_ALIGN_CENTER);
  button(dialog, "H-", 12, 102, 64, 50, TimeEditHour, -1, green);
  button(dialog, "H+", 84, 102, 64, 50, TimeEditHour, 1, green);
  button(dialog, "M-", 156, 102, 64, 50, TimeEditMinute, -5, green);
  button(dialog, "M+", 228, 102, 64, 50, TimeEditMinute, 5, green);
  button(dialog, "Done", 12, 160, 280, 48, TimeEditDone, 0, green);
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
  const bool reminderControl = control == ReminderDone || control == ReminderSnooze;
  if (!reminderControl && control != SoundToggle && lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) {
    beepTouch();
  }
  switch (control) {

    case OpenView: {
      const auto target = static_cast<View>(argument);
      if (view != target) {
        if (target == View::Menu) menuReturn = view;
        view = target;
        rebuild = true;
      }
      break;
    }
    case OpenPage: pendingPage = argument; break;
    case ForecastMode: rain = !rain; uiUpdateWeather(weatherData); break;
    case CountdownPreset:
      // Add minutes to the countdown instead of replacing it, so the
      // presets can be tapped repeatedly (1+5+10...). Works whether
      // the countdown is stopped or already running; capped at 24h.
      g_timer.cdLeftSec = min(g_timer.cdLeftSec + argument * 60L, 24L * 3600);
      g_timer.cdTotalSec = g_timer.cdLeftSec;
      break;
    case CountdownToggle:
      if (g_timer.cdRunning) g_timer.cdRunning = false;
      else if (g_timer.cdLeftSec > 0) {
        g_timer.cdRunning = true;
        g_timer.cdLastTickMs = millis();
      } else g_timer.cdStart(300);
      break;
    case CountdownClear: g_timer.cdStop(); break;
    case StopwatchToggle:
      if (g_timer.swRunning) g_timer.swAccumMs += millis() - g_timer.swStartMs;
      else g_timer.swStartMs = millis();
      g_timer.swRunning = !g_timer.swRunning;
      break;
    case StopwatchClear: g_timer.swRunning = false; g_timer.swAccumMs = 0; break;
    case AlarmTime: showTimeEditor(1, argument); break;
    case AlarmToggle:
      g_timer.alarms[argument].enabled = !g_timer.alarms[argument].enabled;
      alarmScheduleChanged(argument);
      break;
    case NetAction:
      switch (argument) {
        case 0: request(NetworkAction::BulbPower, !bulbData.on); break;
        case 1: case 2: request(NetworkAction::SwitchPower, argument - 1, !switchData[argument - 1].on); break;
        case 3: togglePlugPower(); break;
        case 4:
          if (purifierPowerPending || !purifierData.online || purifierData.on < 0) break;
          if (networkRequest(NetworkAction::PurifierPower, purifierData.on == 0)) {
            purifierPowerPending = true;
            uiUpdatePurifier(purifierData);
          } else uiShowToast("Network busy. Try again.");
          break;
        case 10: request(NetworkAction::WifiSetup); break;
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
    case Brightness: request(NetworkAction::BulbBrightness, lv_slider_get_value(source)); break;
    case Temperature: request(NetworkAction::BulbTemperature, lv_slider_get_value(source)); break;
    case PrinterToggle: {
      if (!printerFresh() || !printerData.klippyReady || !printerData.jobActive) break;
      const bool paused = strcmp(printerData.state, "paused") == 0;
      if (argument == 1 && paused && printerData.cancelReady) {
        clearPrinterConfirmation();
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
    case Backlight: uiBacklight(lv_slider_get_value(source)); break;
    case AwakeMode:
      awakeMode = (awakeMode + 1) % AwakeModeCount;
      updateAwakeCaption(source);
      break;
    case FlipDisplay:
      panelSetFlipped(!panelFlipped());
      break;
    case SoundToggle:
      soundSetEnabled(!soundEnabled());
      color(source, soundEnabled() ? green : danger);
      caption(source, soundEnabled() ? "Sound On" : "Mute");
      if (soundEnabled()) beepAlarm();
      break;
    case WorkToggle: if (g_work.running) workStop(); else workStart(); break;
    case WorkPause: workPauseToggle(); break;
    case WaterPlus: workAddGlass(); break;
    case MedCount: workSetMedCount(g_work.medCount % WORK_MED_MAX + 1); break;
    case MedTime: showTimeEditor(2, argument); break;
    case MedToggle: g_work.meds[argument].enabled = !g_work.meds[argument].enabled; break;
    case TimeEditHour: {
      if (!timeEditor) break;
      if (editKind == 1 && editSlot >= 0 && editSlot < 2) {
        auto& alarm = g_timer.alarms[editSlot];
        alarm.hour = (alarm.hour + argument + 24) % 24;
      } else if (editKind == 2 && editSlot >= 0 && editSlot < WORK_MED_MAX) {
        auto& med = g_work.meds[editSlot];
        med.hour = (med.hour + argument + 24) % 24;
        med.taken = false;
        med.firedYday = -1;
        med.dismissedDay = -1;
        med.snoozeUntil = 0;
      } else break;
      refreshEditTime();
      break;
    }
    case TimeEditMinute: {
      if (!timeEditor) break;
      if (editKind == 1 && editSlot >= 0 && editSlot < 2) {
        auto& alarm = g_timer.alarms[editSlot];
        const int total = (alarm.hour * 60 + alarm.minute + argument + 24 * 60) % (24 * 60);
        alarm.hour = total / 60;
        alarm.minute = total % 60;
      } else if (editKind == 2 && editSlot >= 0 && editSlot < WORK_MED_MAX) {
        auto& med = g_work.meds[editSlot];
        const int total = (med.hour * 60 + med.minute + argument + 24 * 60) % (24 * 60);
        med.hour = total / 60;
        med.minute = total % 60;
        med.taken = false;
        med.firedYday = -1;
        med.dismissedDay = -1;
        med.snoozeUntil = 0;
      } else break;
      refreshEditTime();
      break;
    }
    case TimeEditDone:
      if (editKind == 1) {
        const auto& alarm = g_timer.alarms[editSlot];
        alarmScheduleChanged(editSlot, alarm.hour * 60 + alarm.minute != initialAlarmMinute);
      }
      closeTimeEditor();
      break;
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
  if (!reminder && !timeEditor) pendingPage = (active + 1) % PageCount;
}

// Sim only: act as if the dialog's primary button was tapped (Start /
// Done / Stop / Log water / Taken). reminderActionTap() lives in the
// anonymous namespace above, but it is callable from here (same file).
void uiSimReminderAction() {
  if (!reminder) return;
  reminderActionTap();
  beepTouch();
}
void uiSimReminderSnooze() {
  if (!reminder) return;
  reminderSnoozeTap();
  beepTouch();
}
#endif

void uiBegin() {
  panelBegin();
  auto* screen = lv_scr_act();
  lv_obj_remove_style_all(screen);
  color(screen, canvas);
  lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
  body = box(screen, 0, bodyTop, width, height - bodyTop, canvas);
  headerPanel = box(screen, 0, 0, width, margin + touchHeight, canvas);
  lv_obj_set_style_bg_opa(headerPanel, LV_OPA_TRANSP, 0);
  rebuildPage();
  lastTouchAt = tickAt = millis();
}

namespace {
bool swipeHeld = false;
}

void uiCancelSwipe() { swipeHeld = false; }

bool uiTrackSwipe(lv_indev_t* input, lv_indev_data_t& sample) {
  static lv_point_t start{}, last{};
  static bool eligible = false;
  static int verticalTravel = 0;
#ifdef DESKBUDDY_WOKWI
  static unsigned samples = 0;
#endif
  const bool pressed = sample.state == LV_INDEV_STATE_PRESSED;
  if (pressed || touchDown) lastTouchAt = millis();
  touchDown = pressed;
  if (backlightSleeping && pressed) {
    backlightSleeping = false;
    wakingTouch = true;
    uiCancelSwipe();
    panelBacklight(backlight);
  }
  if (wakingTouch) {
    if (!pressed) wakingTouch = false;
    sample.state = LV_INDEV_STATE_RELEASED;
    return false;
  }
  if (pressed) {
    if (!swipeHeld) {
      start = sample.point;
      auto* target = lv_indev_search_obj(lv_scr_act(), &start);
      eligible = view == View::Main && !uiModalBusy() &&
                 (!target || !lv_obj_check_type(target, &lv_slider_class));
      verticalTravel = 0;
#ifdef DESKBUDDY_WOKWI
      samples = 0;
#endif
    }
#ifdef DESKBUDDY_WOKWI
    ++samples;
#endif
    swipeHeld = true;
    last = sample.point;
    verticalTravel = max(verticalTravel, abs(static_cast<int>(last.y - start.y)));
    if (uiModalBusy()) eligible = false;
    return false;
  }
  if (!swipeHeld) return false;
  swipeHeld = false;
  const int dx = last.x - start.x;
#ifdef DESKBUDDY_WOKWI
  Serial.printf("Touch path dx=%d dy=%d samples=%u\r\n", dx, last.y - start.y, samples);
#endif
  if (!eligible || uiModalBusy() || abs(dx) < 42 || abs(dx) * 2 < verticalTravel * 3) return false;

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
  if (active == Timer && g_timer.swRunning) updateStopwatch();
  lv_timer_handler();
  if (pendingPage >= 0) {
    if (active != pendingPage || view != View::Main) {
      active = static_cast<Page>(pendingPage);
      view = View::Main;
      rebuild = true;
    }
    pendingPage = -1;
  }
  if (rebuild) {
    rebuild = false;
    rebuildPage();
  }
  if (printConfirm != PrintConfirm::None && millis() - printConfirmAt >= PrintConfirmMs)
    clearPrinterConfirmation();
  if (plugConfirmation != PlugOffState::Blocked && plugCommandExpired(millis(), plugArmedAt))
    plugConfirmation = PlugOffState::Blocked;
  if (toast && millis() - toastAt >= 2000) {
    lv_obj_del(toast);
    toast = nullptr;
  }
  if (active == Printer && printerRenderedFresh && !printerFresh()) uiUpdatePrinter(printerData, plugData);
  if (active == Home &&
      (weatherRenderedFresh != weatherFresh(weatherData, now) ||
       aqiRenderedFresh != airQualityFresh(weatherData, now))) uiUpdateWeather(weatherData);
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
      alarmLoopStart();  // break over: sound until the user taps Done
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
  if (timeout && !backlightSleeping && !touchDown && millis() - lastTouchAt >= timeout) {
    backlightSleeping = true;
    clearPrinterConfirmation();
    plugConfirmation = PlugOffState::Blocked;
    panelBacklight(0);
  }
}

void uiBacklight(int percent) {
  backlight = constrain(percent, 10, 100);
  if (!backlightSleeping) panelBacklight(backlight);
  if (active == Settings) format(fields.brightnessValue, "Brightness %d%%", backlight);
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
  if (!body || reminder) return;
  if (toast) lv_obj_del(toast);
  toast = box(lv_layer_top(), 16, 84, 288, 72, surface, 12);
  auto* dialog = toast;
  lv_obj_set_style_border_width(dialog, 2, 0);
  lv_obj_set_style_border_color(dialog, lv_color_hex(amber), 0);
  auto* message = wrappedLabel(dialog, msg, 0, 0, 260);
  lv_obj_set_style_text_align(message, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_center(message);
  toastAt = millis();
}

bool uiReminderShowing() { return reminder != nullptr; }
bool uiModalBusy() { return reminder || timeEditor; }

bool uiShowReminder(int kind, int slot, const char* title, const char* message) {
  if (!body || uiModalBusy()) return false;
  reminderKind = kind;
  reminderSlot = slot;
  if (toast) {
    lv_obj_del(toast);
    toast = nullptr;
  }
  if (kind == 4 || kind == MissedMedicineReminder) beepMed();
  else if (kind == PrintCompleteReminder) beepPrintComplete();
  else alarmLoopStart();
  reminder = box(lv_layer_top(), 0, 0, width, height, canvas);
  lv_obj_add_flag(reminder, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(reminder, LV_OBJ_FLAG_GESTURE_BUBBLE);
  color(reminder, text);
  lv_obj_set_style_bg_opa(reminder, LV_OPA_50, 0);
  auto* dialog = box(reminder, margin, 22, contentWidth, 196, surface, 12);
  lv_obj_set_style_border_width(dialog, 2, 0);
  lv_obj_set_style_border_color(dialog, lv_color_hex(amber), 0);
  const char* icon = LV_SYMBOL_BELL;
  uint32_t iconColor = amber;
  if (kind == 1) {
    icon = LV_SYMBOL_TINT;
    iconColor = blue;
  } else if (kind == 3) {
    icon = LV_SYMBOL_EYE_OPEN;
    iconColor = green;
  } else if (kind == 4 || kind == MissedMedicineReminder) {
    icon = LV_SYMBOL_PLUS;
    iconColor = green;
  } else if (kind == 7) {
    icon = LV_SYMBOL_WARNING;
    iconColor = danger;
  } else if (kind == PrintCompleteReminder) {
    icon = LV_SYMBOL_OK;
    iconColor = green;
  }
  label(dialog, icon, 12, 12, 26, &lv_font_montserrat_20, iconColor);
  label(dialog, title, 44, 12, 248, &lv_font_montserrat_20);
  auto* details = box(dialog, 12, 49, 280, 77, surface);
  allowVerticalScroll(details);
  wrappedLabel(details, message, 0, 0, 270);
  if (kind == PrintCompleteReminder) {
    reminderAction = button(dialog, "OK", 12, 132, 280, 52, ReminderDone, 0, green);
  } else if (kind == MissedMedicineReminder) {
    reminderAction = button(dialog, "Dismiss", 12, 132, 280, 52, ReminderDone, 0, green);
  } else if (kind == 5 || kind == 6 || kind == 7) {
    // Alarm-style: one red Stop button, full width. No snooze.
    reminderAction = button(dialog, "Stop", 12, 132, 280, 52, ReminderDone, 0, danger);
  } else {
    // Water / move / eye / medicine: primary action + Snooze 10m.
    // Move and eye start a timed break: "Start" begins a countdown
    // (5 min / 20 s) shown on this button, then it becomes "Done".
    const char* action = kind == 1 ? "Log water" : kind == 4 ? "Taken" : "Start";
    reminderAction = button(dialog, action, 12, 132, 136, 52, ReminderDone, 0, green);
    button(dialog, "Snooze 10m", 156, 132, 136, 52, ReminderSnooze);
  }
#ifdef DESKBUDDY_WOKWI
  Serial.printf("Dialog shown %d: %s\n", kind, title);
#endif
  return true;
}

void uiUpdateClock() {
  if (active == Settings && view == View::Wifi) updateSettingsWifi();
  if (active != Home || !fields.clock) return;
  char date[20];
  strlcpy(date, WaitingForTime, sizeof(date));
  const time_t now = time(nullptr);
  if (now >= ClockValidSince) {
    struct tm local;
    localtime_r(&now, &local);
    char clock[8];
    strftime(clock, sizeof(clock), "%H:%M", &local);
    put(fields.clock, clock);
    strftime(date, sizeof(date), "%a %d %b", &local);
  } else put(fields.clock, "--:--");
  if (*setupPassword) snprintf(date, sizeof(date), "AP: %s", setupPassword);
  put(fields.date, date);
}

namespace {

void updateAirQuality(int aqi, const char* description) {
  if (!aqiRenderedFresh) {
    color(fields.airPill, surface);
    textColor(fields.air, text);
    put(fields.air, "AQI --");
    return;
  }
  uint32_t background;
  uint32_t foreground = white;
  if (aqi <= 50) {
    background = green;
  } else if (aqi <= 100) {
    background = 0xF1C35D;
    foreground = text;
  } else if (aqi <= 150) {
    background = 0xE8964F;
    foreground = text;
  } else if (aqi <= 200) {
    background = danger;
  } else if (aqi <= 300) {
    background = 0x795091;
  } else {
    background = 0x792F49;
  }
  color(fields.airPill, background);
  textColor(fields.air, foreground);
  char value[48];
  if (strcmp(description, "Very unhealthy") == 0) description = "Very bad";
  if (*description && strcmp(description, "--") != 0)
    snprintf(value, sizeof(value), "AQI %d " LV_SYMBOL_BULLET " %s", aqi, description);
  else snprintf(value, sizeof(value), "AQI %d", aqi);
  const auto* font = lv_txt_get_width(value, strlen(value), &lv_font_montserrat_16, 0, LV_TEXT_FLAG_NONE) <= 140
                         ? &lv_font_montserrat_16 : &lv_font_montserrat_14;
  if (lv_obj_get_style_text_font(fields.air, LV_PART_MAIN) != font)
    lv_obj_set_style_text_font(fields.air, font, 0);
  put(fields.air, value);
}

void updateHourlyForecast(const WeatherData& current) {
  caption(fields.forecastTitle, rain ? LV_SYMBOL_TINT " Rain mm" : TempCelsius);
  color(fields.forecastTitle, rain ? blue : amber);
  color(fields.forecastTitle, rain ? 0x175A8F : 0x70410C, LV_STATE_PRESSED);

  float low = INFINITY, high = -INFINITY;
  for (int i = 0; i < 8 && weatherRenderedFresh; ++i) {
    const float val = rain ? current.hourlyPrecipMm[i] : current.hourlyTemp[i];
    if (val < low) low = val;
    if (val > high) high = val;
  }
  for (int i = 0; i < 8; ++i) {
    const float val = rain ? current.hourlyPrecipMm[i] : current.hourlyTemp[i];
    int barHeight = 2;
    if (weatherRenderedFresh && isfinite(val)) {
      format(fields.hour[i], "%dh", current.hourlyHour[i]);
      char value[24];
      snprintf(value, sizeof(value), rain ? "%.1f" : "%.0f", val);
      const auto* font = lv_txt_get_width(value, strlen(value), &lv_font_montserrat_14, 0, LV_TEXT_FLAG_NONE) <= 38
          ? &lv_font_montserrat_14 : &lv_font_montserrat_12;
      if (lv_obj_get_style_text_font(fields.hourValue[i], LV_PART_MAIN) != font)
        lv_obj_set_style_text_font(fields.hourValue[i], font, 0);
      put(fields.hourValue[i], value);
      const int heightRange = HourBarMaxHeight - 4;
      barHeight = rain
        ? (high > 0 ? 4 + static_cast<int>(heightRange * val / high) : 4)
        : (high > low ? 4 + static_cast<int>(heightRange * (val - low) / (high - low)) : 8);
      barHeight = constrain(barHeight, 2, HourBarMaxHeight);
    } else {
      put(fields.hour[i], "--");
      put(fields.hourValue[i], "--");
    }
    color(fields.bar[i], rain ? blue : amber);
    lv_obj_set_height(fields.bar[i], barHeight);
    lv_obj_set_y(fields.bar[i], HourBarBottom - barHeight);
  }
}

void updateDailyForecast(const WeatherData& current) {
  for (int i = 0; i < 7; ++i) {
    const bool available = weatherRenderedFresh && current.dailyDay[i][0];
    const auto glyph = available ? glyphForCode(current.dailyCode[i]) : WeatherGlyph::None;
    if (dayGlyphs[i] != glyph) {
      dayGlyphs[i] = glyph;
      lv_obj_invalidate(fields.dayGlyph[i]);
    }
    if (available) {
      put(fields.day[i], i == 0 ? "Today" : current.dailyDay[i]);
      format(fields.dayRange[i], "%.0f\xC2\xB0", current.dailyMax[i]);
    } else {
      put(fields.day[i], "--");
      put(fields.dayRange[i], "--");
    }
  }
}

}  // namespace

void uiUpdateWeather(const WeatherData& current) {
  weatherData = current;
  if (active != Home || view == View::Menu) return;
  weatherRenderedFresh = weatherFresh(current, millis());
  aqiRenderedFresh = airQualityFresh(current, millis());

  uiUpdateClock();
  if (weatherRenderedFresh) format(fields.temp, "%.0f%s", current.temp, Celsius);
  else put(fields.temp, "--");
  fitLargeNumber(fields.temp);
  put(fields.weather, weatherRenderedFresh ? current.cond :
                      current.ok ? "Weather stale" : "Weather offline");
  if (fields.weatherArt) {
    const auto glyph = weatherRenderedFresh ? glyphForCode(current.code) : WeatherGlyph::None;
    if (glyph != homeGlyph) {
      homeGlyph = glyph;
      lv_obj_invalidate(fields.weatherArt);
    }
  }
  put(fields.location, current.location[0] ? current.location : "Location --");

  if (fields.weatherValue[0]) {
    if (weatherRenderedFresh) {
      format(fields.weatherValue[0], "%.0f%s", current.feels, Celsius);
      format(fields.weatherValue[1], "%.0f%%", current.precipProb);
      format(fields.weatherValue[2], "%.0f%%", current.humidity);
      format(fields.weatherValue[3], "%.0f km/h", current.wind);
    } else {
      for (auto* value : fields.weatherValue) put(value, "--");
    }
  }
  if (fields.air) updateAirQuality(current.aqi, current.aqiText);
  if (fields.forecastTitle) updateHourlyForecast(current);
  if (fields.day[0]) updateDailyForecast(current);
}

void uiUpdatePurifier(const PurifierData& data) {
  purifierData = data;
  if (!fields.purifierPm) return;
  auto* power = fields.purifierStatus;
  auto* powerLabel = lv_obj_get_child(power, 0);
  const bool canSwitch = data.online && data.on >= 0 && !purifierPowerPending;
  enabled(power, canSwitch);
  color(power, canSwitch && data.on == 1 ? green : surface);
  color(power, data.on == 1 ? 0x256B4C : raised, LV_STATE_PRESSED);
  color(power, surface, LV_STATE_DISABLED);
  textColor(powerLabel, canSwitch && data.on == 1 ? white : canSwitch ? text : muted);
  if (!data.online) {
    caption(power, !data.configured ? "Not configured" : data.sampled ? "Offline" : "Connecting...");
    put(fields.purifierPm, "--");
    put(fields.purifierTemp, "--");
    put(fields.purifierHumidity, "--");
    put(fields.purifierFilter, "--");
    return;
  }
  const char* modes[] = {"Auto", "Sleep", "Favorite", "Manual"};
  if (purifierPowerPending) caption(power, "Switching...");
  else if (data.on == 1 && data.mode >= 0 && data.mode < 4)
    format(powerLabel, LV_SYMBOL_POWER " On " LV_SYMBOL_BULLET " %s", modes[data.mode]);
  else caption(power, data.on == 1 ? LV_SYMBOL_POWER " On" : data.on == 0 ? LV_SYMBOL_POWER " Off" : "Online");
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
  updateStopwatch();
  caption(fields.cdButton, g_timer.cdRunning ? LV_SYMBOL_STOP " Stop" : LV_SYMBOL_PLAY " Start");
  caption(fields.swButton, g_timer.swRunning ? LV_SYMBOL_STOP " Stop" : LV_SYMBOL_PLAY " Start");
  for (int i = 0; i < 2; ++i) {
    const auto& alarm = g_timer.alarms[i];
    format(fields.alarm[i], "%02d:%02d", alarm.hour, alarm.minute);
    toggleState(fields.alarmToggle[i], alarm.enabled);
  }
}

namespace {

void updateDeviceState(int index, bool online, bool on) {
  auto* device = fields.device[index];
  if (!device) return;
  const bool tile = view == View::Main;
  if (online) lv_obj_clear_state(device, LV_STATE_DISABLED);
  else lv_obj_add_state(device, LV_STATE_DISABLED);
  color(device, !tile && online && on ? green : surface);
  color(device, !tile && online && on ? 0x256B4C : raised, LV_STATE_PRESSED);
  color(device, surface, LV_STATE_DISABLED);
  auto* state = fields.lightStatus[index];
  put(state, online ? on ? "On" : "Off" : "Offline");
  textColor(state, online && on ? tile ? 0x256B4C : white : muted);
}

}  // namespace

void uiUpdateLights(const BulbState& bulb, const SwitchState switches[2], const PlugState& plug) {
  bulbData = bulb;
  switchData[0] = switches[0];
  switchData[1] = switches[1];
  plugData = plug;
  if (!plug.ok || !plug.on) plugConfirmation = PlugOffState::Blocked;
  if (active != Lights) return;
  updateDeviceState(0, bulb.ok, bulb.on);
  for (int i = 0; i < 2; ++i) updateDeviceState(i + 1, switches[i].ok, switches[i].on);
  updateDeviceState(3, plug.ok, plug.on);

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
    enabled(fields.bright, bulb.ok);
    enabled(fields.tempSlider, bulb.ok);
    for (auto* preset : fields.lightPreset) enabled(preset, bulb.ok);
  }

  if (fields.power) {
    char watts[16] = "-- W", amps[16] = "-- A";
    if (plug.ok && plug.watts >= 0) snprintf(watts, sizeof(watts), "%.1f W", plug.watts);
    if (plug.ok && plug.amps >= 0) snprintf(amps, sizeof(amps), "%.2f A", plug.amps);
    format(fields.power, "%s  %s", watts, amps);
    if (plug.todayKwh >= 0) format(fields.energy, "%.3f kWh today", plug.todayKwh);
    else put(fields.energy, "-- kWh today");
  }
}

void uiUpdatePrinter(const PrinterData& printer, const PlugState& plug) {
  printerData = printer;
  plugData = plug;
  if (active != Printer || !fields.printerState) return;
  const bool fresh = printerFresh();
  printerRenderedFresh = fresh;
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
       (printConfirm == PrintConfirm::Cancel && !canCancel))) clearPrinterConfirmation();
  char state[sizeof(printer.state)];
  snprintf(state, sizeof(state), "%s", *printer.phase ? printer.phase : printer.state);
  if (state[0] >= 'a' && state[0] <= 'z') state[0] -= 'a' - 'A';
  put(fields.printerState, fresh ? state : unavailable);
  textColor(fields.printerState, fresh && printer.error ? danger : text);
  put(fields.file, hasJob ? printer.filename : "--");
  put(fields.printMessage, fresh ? printer.message : "");
  textColor(fields.printMessage, fresh && printer.error ? danger : muted);
  const float progress = printer.progress >= 0 ? printer.progress : printer.fileProgress;
  const bool hasProgress = hasJob && progress >= 0 && isfinite(progress);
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

  const float elapsed = printer.printDuration > 0 ? printer.printDuration : printer.totalDuration;
  constexpr float maxDuration = 31536000;
  const bool validElapsed = hasJob && isfinite(elapsed) && elapsed >= 0 && elapsed < maxDuration;
  float remaining = validElapsed ? printer.estTime - elapsed : -1;
  if (validElapsed && (!isfinite(remaining) || remaining <= 0) && elapsed > 0 &&
      progress >= 0.02f && progress < 1.0f) {
    remaining = elapsed * (1.0f / progress - 1.0f);
  }
  const bool validRemaining = isfinite(remaining) && remaining > 0 && remaining < maxDuration;
  if (validRemaining && printing) {
    const uint32_t sampleAge = (millis() - printer.updatedMs) / 1000;
    remaining = max(0.0f, remaining - sampleAge);
  }
  if (validElapsed) {
    const auto minutes = static_cast<long>(elapsed / 60);
    format(fields.printTime, "Time %ld:%02ld", minutes / 60, minutes % 60);
  } else put(fields.printTime, "Time --");
  if (fields.printLeft) {
    constexpr char title[] = "Time left";
    char timeLeftLabel[32] = "Time left --";
    if (validRemaining) {
      const auto minutesLeft = static_cast<long>(ceilf(remaining / 60));
      snprintf(timeLeftLabel, sizeof(timeLeftLabel), "%s %ld:%02ld", title, minutesLeft / 60, minutesLeft % 60);
    }
    const auto* font = &lv_font_montserrat_14;
    lv_point_t textSize;
    lv_txt_get_size(&textSize, timeLeftLabel, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (textSize.x > timeLeftTextWidth) {
      timeLeftLabel[sizeof(title) - 1] = '\n';
      lv_txt_get_size(&textSize, timeLeftLabel, font, 0, 0, timeLeftTextWidth, LV_TEXT_FLAG_NONE);
    }
    put(fields.printLeft, timeLeftLabel);
    centerPrinterMetricLabel(fields.printLeft, timeLeftTextWidth);
    lv_obj_set_x(fields.printLeftIcon, width - margin - textSize.x - 32);
  }

  char finishLabel[36] = "Finish --";
  const time_t now = time(nullptr);
  if (printing && validRemaining && remaining > 0 && now >= 1700000000) {
    const time_t finish = now + static_cast<time_t>(remaining);
    tm clock{};
    if (localtime_r(&finish, &clock)) {
      char when[24];
      strftime(when, sizeof(when), remaining >= 86400 ? "%a %H:%M" : "%H:%M", &clock);
      snprintf(finishLabel, sizeof(finishLabel), "Finish %s", when);
    }
  }
  put(fields.printFinish, finishLabel);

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
  if (plug.ok && plug.watts >= 0 && plug.todayKwh >= 0)
    format(fields.printPower, "%.1f W | %.3f kWh", plug.watts, plug.todayKwh);
  else if (plug.ok && plug.watts >= 0)
    format(fields.printPower, "Plug %.1f W", plug.watts);
  else if (plug.todayKwh >= 0)
    format(fields.printPower, "%.3f kWh", plug.todayKwh);
  else put(fields.printPower, "");
  enabled(fields.pauseButton, canPause);
  enabled(fields.resumeButton, paused && canCancel);
  enabled(fields.cancelButton, canCancel);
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
      textColor(fields.medTime[i], med.taken ? 0x256B4C : text);
      toggleState(fields.medToggle[i], med.enabled);
    }
  }
  format(fields.workTime, "%02ld:%02ld", g_work.sitSec / 3600, g_work.sitSec / 60 % 60);
  fitLargeNumber(fields.workTime);
  put(fields.workState, g_work.paused ? "Session paused" : "Work session");
  if (fields.workButton) {
    caption(fields.workButton, g_work.running ? "Stop" : "Start");
    color(fields.workButton, g_work.running ? danger : green);
    color(fields.workButton, g_work.running ? 0x8E2B20 : 0x256B4C, LV_STATE_PRESSED);
    caption(fields.workPause, g_work.paused ? "Resume" : "Pause");
    hidden(fields.workPause, !g_work.running);
  }
  format(fields.water, "Water %d/%d", g_work.waterGlasses, WORK_WATER_GOAL);
  if (fields.move && g_work.running) {
    const long moveLeft = g_work.snoozeMoveAt >= 0 ? g_work.snoozeMoveAt - g_work.sitSec : WORK_MOVE_EVERY_SEC - g_work.sinceMove;
    const long waterLeft = g_work.snoozeWaterAt >= 0 ? g_work.snoozeWaterAt - g_work.sitSec : WORK_WATER_EVERY_SEC - g_work.sinceWater;
    format(fields.move, "Move in %ld min", (max(0L, moveLeft) + 59) / 60);
    format(fields.waterReminder, "Water in %ld min", (max(0L, waterLeft) + 59) / 60);
  } else {
    put(fields.move, "Move every 30 min");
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
  if (active == Settings && view == View::Wifi) put(fields.status, wifiStatus);
}

void uiSetUpdateStatus(const char* message) {
  strlcpy(updateStatus, message, sizeof(updateStatus));
  if (active == Settings && view == View::Update) put(fields.status, updateStatus);
}
