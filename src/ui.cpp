#include "ui.h"
#include "panel.h"
#include "runtime.h"
#include "profile.h"
#include "version.h"
#include <time.h>
#include <math.h>

namespace {
constexpr uint32_t canvas = 0xF7F1E6, surface = 0xEFE4CE, raised = 0xD9CCB0;
constexpr uint32_t text = 0x2E2620, muted = 0x8A7B6A, green = 0x2E7D5B;
constexpr uint32_t amber = 0xC07A1A, blue = 0x1F6FB2, danger = 0xB23A2E, white = 0xFFFFFF;
constexpr int width = 320, height = 240;

enum Page { Home, Lights, Printer, Work, Timer, Settings, PageCount };
enum Control {
  ForecastMode, CountdownPreset, CountdownToggle, CountdownClear,
  StopwatchToggle, StopwatchClear, AlarmTime, AlarmToggle, NetAction,
  LightPreset, LightDetails, Brightness, Temperature, PrinterToggle, PrinterCancel,
  Backlight, FlipDisplay, SoundToggle, WorkToggle, WorkPause, WaterPlus,
  MedCount, MedTime, MedToggle, ReminderDone, ReminderSnooze,
  TimeEditHour, TimeEditMinute, TimeEditDone, AwakeMode
};
enum class PrintConfirm { None, Pause, Cancel };
constexpr uint32_t PrintConfirmMs = 5000;
constexpr int PrintTrackWidth = 230, PrintTrackHeight = 14;
constexpr int HourBarBottom = 52, HourBarMaxHeight = 18;
constexpr int WeatherRowY = 80, WeatherRowHeight = 24;
constexpr int AirPillWidth = 60, AirPillHeight = 20;
constexpr int MetricWidth = 59, MetricIconWidth = 10, MetricIconHeight = 13;
constexpr int MetricValueOffset = MetricIconWidth + 2;
constexpr int MetricValueWidth = MetricWidth - MetricValueOffset;
constexpr int AwakeSeconds[] = {5, 10, 15, 30, 0};
constexpr int AwakeModeCount = sizeof(AwakeSeconds) / sizeof(AwakeSeconds[0]);
constexpr char Celsius[] = "\xC2\xB0" "C";
constexpr char TempCelsius[] = "Temp \xC2\xB0" "C";

struct Fields {
  lv_obj_t *clock, *date, *temp, *weather, *details, *air, *airPill, *forecastTitle;
  lv_obj_t *weatherMetrics, *weatherValue[4];
  lv_obj_t *hour[8], *hourValue[8], *bar[8], *day[7], *dayRange[7], *dayGlyph[7];
  lv_obj_t *countdown, *cdButton, *stopwatch, *swButton, *alarm[2], *alarmToggle[2];
  lv_obj_t *device[4], *lightStatus[4], *bright, *tempSlider, *power, *energy, *lightPreset[5];
  lv_obj_t *printerState, *file, *printProgress, *progressBar, *layer, *head, *bed;
  lv_obj_t *fanZ, *printTime, *printPower, *printFinish, *printFilament, *printMessage;
  lv_obj_t *pauseButton, *resumeButton, *cancelButton;
  lv_obj_t *wifi, *ip, *status, *brightnessValue, *otaUrl, *githubUpdateButton;
  lv_obj_t *workTime, *workState, *workButton, *workPause;
  lv_obj_t *water, *move, *eyes, *medCount, *medRow[WORK_MED_MAX];
  lv_obj_t *medTime[WORK_MED_MAX], *medToggle[WORK_MED_MAX];
} fields;

Page active = Home;
int pendingPage = -1;
bool rain = false, lightDetails = false, rebuild = false;
bool githubUpdateAvailable = false;
int backlight = 90, reminderKind = 0, reminderSlot = -1;
int awakeMode = AwakeModeCount - 1;
bool backlightSleeping = false, touchDown = false, wakingTouch = false;
uint32_t lastTouchAt = 0;
bool plugArmed = false, printerOfflineNotified = false;
PrintConfirm printConfirm = PrintConfirm::None;
uint32_t printConfirmAt = 0, printConfirmSession = 0;
uint32_t plugArmedAt = 0, toastAt = 0, tickAt = 0;
bool printerRenderedFresh = false, weatherRenderedFresh = false, aqiRenderedFresh = false;
long stopwatchRenderedMs = -1;
WeatherData weatherData;
PrinterData printerData;
BulbState bulbData;
SwitchState switchData[2];
PlugState plugData;
char ssid[36] = "Offline", ip[20] = "--", status[96] = "";
lv_obj_t *body = nullptr, *reminder = nullptr, *toast = nullptr;
// Break countdown inside the reminder dialog (eye 20 s, move 5 min).
lv_obj_t* reminderAction = nullptr;  // the dialog's primary button
bool breakCounting = false;          // a break countdown is running
bool breakFinished = false;          // countdown reached 0; button shows "Done"
uint32_t breakStartedAt = 0, breakDurationMs = 0;
uint32_t breakLastShown = 0;         // last whole second shown on the button

lv_obj_t *timeEditor = nullptr, *editTimeLabel = nullptr;
int editKind = 0, editSlot = -1;  // 1 = alarm, 2 = medicine dose

void interact(lv_event_t* event);
enum class WeatherGlyph { None, Sun, PartlyCloudy, Cloud, Fog, Rain, Snow, Storm, Feel, RainChance, Humidity, Wind };
WeatherGlyph dayGlyphs[7] = {};
WeatherGlyph metricGlyphs[] = {WeatherGlyph::Feel, WeatherGlyph::RainChance, WeatherGlyph::Humidity, WeatherGlyph::Wind};

void color(lv_obj_t* object, uint32_t rgb, lv_style_selector_t selector = 0) {
  lv_obj_set_style_bg_color(object, lv_color_hex(rgb), selector);
  lv_obj_set_style_bg_opa(object, LV_OPA_COVER, selector);
}

lv_obj_t* box(lv_obj_t* parent, int x, int y, int w, int h, uint32_t rgb, int radius = 0) {
  auto* object = lv_obj_create(parent);
  lv_obj_remove_style_all(object);
  lv_obj_clear_flag(object, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_pos(object, x, y);
  lv_obj_set_size(object, w, h);
  color(object, rgb);
  lv_obj_set_style_radius(object, radius, 0);
  return object;
}

lv_obj_t* label(lv_obj_t* parent, const char* value, int x, int y, int w,
                const lv_font_t* font = &lv_font_montserrat_12, uint32_t rgb = text,
                lv_text_align_t align = LV_TEXT_ALIGN_LEFT) {
  auto* object = lv_label_create(parent);
  lv_obj_set_pos(object, x, y);
  lv_obj_set_width(object, w);
  lv_obj_set_style_text_font(object, font, 0);
  lv_obj_set_style_text_color(object, lv_color_hex(rgb), 0);
  lv_obj_set_style_text_align(object, align, 0);
  lv_label_set_long_mode(object, LV_LABEL_LONG_DOT);
  lv_obj_set_height(object, lv_font_get_line_height(font));
  lv_label_set_text(object, value);
  return object;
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
  lv_obj_set_pos(object, x, y);
  lv_obj_set_size(object, w, h);
  color(object, rgb);
  color(object, 0x9C652B, LV_STATE_PRESSED);
  color(object, 0xBDB2A0, LV_STATE_DISABLED);
  lv_obj_set_style_radius(object, 10, 0);
  auto* caption = label(object, value, 0, 0, w - 4, h >= 28 ? &lv_font_montserrat_14 : &lv_font_montserrat_12,
                        rgb == surface ? text : white, LV_TEXT_ALIGN_CENTER);
  lv_obj_center(caption);
  bind(object, LV_EVENT_CLICKED, control, argument);
  return object;
}

void caption(lv_obj_t* object, const char* value) {
  if (object) put(lv_obj_get_child(object, 0), value);
}

void enabled(lv_obj_t* object, bool on) {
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

lv_obj_t* toggle(lv_obj_t* parent, int x, int y, Control control, int argument) {
  auto* object = button(parent, "", x, y, 44, 24, control, argument, raised);
  lv_obj_set_style_radius(object, 12, 0);
  box(object, 2, 3, 18, 18, white, 9);
  return object;
}

void checked(lv_obj_t* object, bool on) {
  color(object, on ? amber : 0xCBBFA8);
  lv_obj_set_x(lv_obj_get_child(object, 1), on ? 24 : 2);
}

lv_obj_t* slider(lv_obj_t* parent, int x, int y, int w, int lo, int value,
                 Control control, lv_event_code_t event = LV_EVENT_RELEASED) {
  auto* object = lv_slider_create(parent);
  lv_obj_remove_style_all(object);
  lv_obj_set_pos(object, x, y);
  lv_obj_set_size(object, w, 10);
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
  lv_obj_set_ext_click_area(object, 9);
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
  const long elapsed = g_timer.swElapsedMs(millis());
  const long quantum = elapsed >= 3600000 ? 1000 : 100;
  const long visibleMs = elapsed - elapsed % quantum;
  if (visibleMs == stopwatchRenderedMs) return;
  stopwatchRenderedMs = visibleMs;
  const long seconds = elapsed / 1000;
  if (seconds >= 3600) duration(fields.stopwatch, seconds);
  else format(fields.stopwatch, "%02ld:%02ld.%ld", seconds / 60, seconds % 60, elapsed / 100 % 10);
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
  lv_draw_ctx_t* draw = lv_event_get_draw_ctx(event);
  const auto rectangle = [&](int x, int y, int w, int h, int radius, uint32_t rgb) {
    lv_draw_rect_dsc_t style;
    lv_draw_rect_dsc_init(&style);
    style.radius = radius;
    style.bg_color = lv_color_hex(rgb);
    const lv_area_t area = {
        static_cast<lv_coord_t>(bounds.x1 + x), static_cast<lv_coord_t>(bounds.y1 + y),
        static_cast<lv_coord_t>(bounds.x1 + x + w - 1), static_cast<lv_coord_t>(bounds.y1 + y + h - 1)};
    lv_draw_rect(draw, &style, &area);
  };
  const auto line = [&](int x, int y, int u, int v, uint32_t rgb) {
    lv_draw_line_dsc_t style;
    lv_draw_line_dsc_init(&style);
    style.color = lv_color_hex(rgb);
    style.width = 1;
    const lv_point_t from = {static_cast<lv_coord_t>(bounds.x1 + x), static_cast<lv_coord_t>(bounds.y1 + y)};
    const lv_point_t to = {static_cast<lv_coord_t>(bounds.x1 + u), static_cast<lv_coord_t>(bounds.y1 + v)};
    lv_draw_line(draw, &style, &from, &to);
  };

  constexpr uint32_t sun = 0xC07A1A, cloud = 0x716981, wet = 0x376EA5;
  switch (glyph) {
    case WeatherGlyph::Feel:
      rectangle(3, 0, 4, 10, 2, sun);
      rectangle(1, 6, 8, 7, 4, sun);
      rectangle(4, 2, 2, 5, 0, canvas);
      return;
    case WeatherGlyph::RainChance:
      rectangle(3, 0, 6, 7, 3, cloud);
      rectangle(0, 3, 10, 5, 2, cloud);
      line(3, 9, 2, 12, wet);
      line(8, 9, 7, 12, wet);
      return;
    case WeatherGlyph::Humidity:
      line(5, 0, 1, 7, wet);
      line(5, 0, 9, 7, wet);
      rectangle(0, 5, 10, 8, 4, wet);
      rectangle(3, 10, 2, 1, 0, white);
      return;
    case WeatherGlyph::Wind:
      line(0, 4, 6, 4, cloud);
      line(6, 4, 8, 2, cloud);
      line(8, 2, 6, 0, cloud);
      line(0, 8, 9, 8, cloud);
      line(2, 12, 7, 12, cloud);
      return;
    default:
      break;
  }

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

int weatherTextWidth(const char* value, lv_coord_t letterSpace = 0) {
  return lv_txt_get_width(value, strlen(value), &lv_font_montserrat_12,
                          letterSpace, LV_TEXT_FLAG_NONE);
}

void buildHome() {
  fields.clock = label(body, "--:--", 10, 0, 158, &lv_font_montserrat_48);
  fields.temp = label(body, "--", 160, 0, 150, &lv_font_montserrat_48, text, LV_TEXT_ALIGN_RIGHT);
  fields.date = label(body, "Syncing time", 12, 58, 155, &lv_font_montserrat_12, muted);
  fields.weather = label(body, "Weather offline", 170, 58, 140, &lv_font_montserrat_14, amber, LV_TEXT_ALIGN_RIGHT);
  constexpr int pillTop = WeatherRowY + (WeatherRowHeight - AirPillHeight) / 2;
  fields.airPill = box(body, 8, pillTop, AirPillWidth, AirPillHeight, surface, AirPillHeight / 2);
  fields.air = label(fields.airPill, "AQI --", 0, 0, AirPillWidth - 4, &lv_font_montserrat_12,
                     text, LV_TEXT_ALIGN_CENTER);
  lv_obj_center(fields.air);
  constexpr int rowX = 8 + AirPillWidth + 8;
  constexpr int iconTop = (WeatherRowHeight - MetricIconHeight) / 2;
  const auto* metricFont = &lv_font_montserrat_12;
  const int labelTop = iconTop + MetricIconHeight - (metricFont->line_height - metricFont->base_line);
  fields.details = label(body, "", rowX, WeatherRowY + labelTop, 4 * MetricWidth);
  fields.weatherMetrics = box(body, rowX, WeatherRowY, 4 * MetricWidth, WeatherRowHeight, canvas);
  for (int i = 0; i < 4; ++i) {
    const int x = i * MetricWidth;
    auto* icon = box(fields.weatherMetrics, x, iconTop, MetricIconWidth, MetricIconHeight, canvas);
    lv_obj_add_event_cb(icon, drawWeatherGlyph, LV_EVENT_DRAW_MAIN, &metricGlyphs[i]);
    fields.weatherValue[i] = label(fields.weatherMetrics, "--", x + MetricValueOffset, labelTop,
                                   MetricValueWidth, metricFont);
  }
  auto* hours = box(body, 8, 111, 304, 67, surface, 12);
  label(hours, "Next 24h", 10, 2, 80, &lv_font_montserrat_12, muted);
  fields.forecastTitle = button(hours, TempCelsius, 236, 2, 64, 17, ForecastMode, 0, amber);
  for (int i = 0; i < 8; ++i) {
    const int x = 38 * i;
    fields.hourValue[i] = label(hours, "--", x, 19, 38, &lv_font_montserrat_12, text, LV_TEXT_ALIGN_CENTER);
    fields.bar[i] = box(hours, x + 12, HourBarBottom - 2, 14, 2, amber, 4);
    fields.hour[i] = label(hours, "--", x, HourBarBottom, 38, &lv_font_montserrat_12, muted, LV_TEXT_ALIGN_CENTER);
  }
  auto* days = box(body, 8, 182, 304, 54, surface, 12);
  for (int i = 0; i < 7; ++i) {
    const int x = 1 + 43 * i;
    fields.day[i] = label(days, "--", x, 4, 43, &lv_font_montserrat_12, muted, LV_TEXT_ALIGN_CENTER);
    fields.dayGlyph[i] = lv_obj_create(days);
    lv_obj_remove_style_all(fields.dayGlyph[i]);
    lv_obj_clear_flag(fields.dayGlyph[i], LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(fields.dayGlyph[i], x + 10, 20);
    lv_obj_set_size(fields.dayGlyph[i], 22, 17);
    lv_obj_add_event_cb(fields.dayGlyph[i], drawWeatherGlyph, LV_EVENT_DRAW_MAIN, &dayGlyphs[i]);
    fields.dayRange[i] = label(days, "--", x, 36, 43, &lv_font_montserrat_14, text, LV_TEXT_ALIGN_CENTER);
  }
}

void buildTimer() {
  auto* cd = box(body, 8, 8, 148, 130, surface, 12);
  auto* sw = box(body, 164, 8, 148, 130, surface, 12);
  label(cd, "Countdown", 10, 6, 128, &lv_font_montserrat_14, muted);
  label(sw, "Stopwatch", 10, 6, 128, &lv_font_montserrat_14, muted);
  fields.countdown = label(cd, "00:00", 10, 22, 128, &lv_font_montserrat_28);
  fields.stopwatch = label(sw, "00:00.0", 10, 22, 128, &lv_font_montserrat_28);
  constexpr int minutes[] = {1, 5, 10, 15};
  const char* names[] = {"+1", "+5", "+10", "+15"};
  for (int i = 0; i < 4; ++i) button(cd, names[i], 10 + i * 34, 62, 30, 24, CountdownPreset, minutes[i], green);
  fields.cdButton = button(cd, "Start", 10, 94, 62, 28, CountdownToggle);
  button(cd, "Cancel", 76, 94, 62, 28, CountdownClear, 0, danger);
  fields.swButton = button(sw, "Start", 10, 94, 62, 28, StopwatchToggle);
  button(sw, "Reset", 76, 94, 62, 28, StopwatchClear, 0, danger);
  auto* alarms = box(body, 8, 146, 304, 88, surface, 12);
  for (int i = 0; i < 2; ++i) {
    const int y = 6 + 40 * i;
    auto* adjust = button(alarms, "--:--", 9, y, 96, 34, AlarmTime, i, surface);
    fields.alarm[i] = lv_obj_get_child(adjust, 0);
    lv_obj_set_style_text_font(fields.alarm[i], &lv_font_montserrat_28, 0);
    lv_obj_set_height(fields.alarm[i], lv_font_montserrat_28.line_height);
    lv_obj_set_style_text_align(fields.alarm[i], LV_TEXT_ALIGN_LEFT, 0);
    label(alarms, i == 0 ? "Alarm 1" : "Alarm 2", 120, y + 12, 75, &lv_font_montserrat_12, muted);
    fields.alarmToggle[i] = toggle(alarms, 240, y + 4, AlarmToggle, i);
  }
}

void buildLights() {
  if (lightDetails) {
    auto* bulb = box(body, 8, 8, 304, 224, surface, 12);
    label(bulb, "Bedroom settings", 12, 10, 200, &lv_font_montserrat_20);
    button(bulb, "Back", 219, 8, 70, 28, LightDetails);
    fields.lightStatus[0] = label(bulb, "", 12, 45, 200, &lv_font_montserrat_14, muted);
    fields.device[0] = toggle(bulb, 240, 43, NetAction, 0);
    fields.brightnessValue = label(bulb, "", 12, 80, 200);
    fields.bright = slider(bulb, 19, 105, 265, 0, 50, Brightness);
    label(bulb, "White tone", 12, 131, 130);
    fields.tempSlider = slider(bulb, 19, 155, 265, 0, 50, Temperature);
    const char* presets[] = {"Warm", "Cool", "Red", "Green", "Blue"};
    for (int i = 0; i < 5; ++i) fields.lightPreset[i] = button(bulb, presets[i], 7 + 58 * i, 185, 55, 28, LightPreset, i);
    return;
  }
  const char* names[] = {"Bedroom", "Terrarium", "Fish Tank", "Plug i7"};
  for (int i = 0; i < 4; ++i) {
    auto* card = box(body, 8 + 156 * (i % 2), 8 + 118 * (i / 2), 148, 110, surface, 12);
    label(card, names[i], 10, 8, 82, &lv_font_montserrat_14);
    fields.device[i] = toggle(card, 94, 6, NetAction, i);
    fields.lightStatus[i] = label(card, "Offline", 10, 34, i == 0 ? 63 : 128, &lv_font_montserrat_12, muted);
    if (i == 0) {
      button(card, "Options", 80, 38, 58, 23, LightDetails, 0, green);
      fields.bright = slider(card, 12, 70, 124, 0, 50, Brightness);
      fields.brightnessValue = label(card, "", 10, 86, 128, &lv_font_montserrat_12, muted);
    }
    if (i == 3) {
      fields.power = label(card, "", 10, 56, 130, &lv_font_montserrat_14);
      fields.energy = label(card, "", 10, 78, 130, &lv_font_montserrat_12, muted);
    }
  }
}

void buildPrinter() {
  auto* card = box(body, 8, 8, 304, 224, surface, 12);
  fields.printerState = label(card, "Offline", 12, 8, 280, &lv_font_montserrat_20);
  fields.file = label(card, "--", 12, 34, 280, &lv_font_montserrat_14, muted);
  fields.progressBar = lv_bar_create(card);
  auto* bar = fields.progressBar;
  lv_obj_remove_style_all(bar);
  lv_obj_set_pos(bar, 12, 58);
  lv_obj_set_size(bar, PrintTrackWidth, PrintTrackHeight);
  color(bar, raised);
  color(bar, amber, LV_PART_INDICATOR);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_MAIN);
  lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
  lv_bar_set_range(bar, 0, 1000);
  fields.printProgress = label(card, "--", 250, 56, 46, &lv_font_montserrat_16, text, LV_TEXT_ALIGN_RIGHT);
  fields.layer = label(card, "", 12, 78, 140, &lv_font_montserrat_14);
  fields.printFinish = label(card, "", 156, 78, 136, &lv_font_montserrat_14);
  fields.head = label(card, "", 12, 99, 142, &lv_font_montserrat_14);
  fields.bed = label(card, "", 156, 99, 136, &lv_font_montserrat_14);
  fields.fanZ = label(card, "", 12, 120, 142, &lv_font_montserrat_14);
  fields.printFilament = label(card, "", 156, 120, 136, &lv_font_montserrat_14);
  fields.printTime = label(card, "", 12, 139, 140, &lv_font_montserrat_12, muted);
  fields.printPower = label(card, "", 156, 139, 136, &lv_font_montserrat_12, muted);
  fields.printMessage = label(card, "", 12, 156, 280, &lv_font_montserrat_12, muted);
  fields.pauseButton = button(card, "Pause", 12, 176, 88, 38, PrinterToggle);
  fields.resumeButton = button(card, "Resume", 108, 176, 88, 38, PrinterToggle, 1);
  fields.cancelButton = button(card, "Cancel", 204, 176, 88, 38, PrinterCancel, 0, danger);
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

void buildSettings() {
  auto* card = box(body, 8, 8, 304, 224, surface, 12);
  fields.wifi = label(card, "", 12, 10, 171, &lv_font_montserrat_14);
  fields.ip = label(card, "", 12, 32, 171, &lv_font_montserrat_14);
  button(card, "Wi-Fi setup", 184, 10, 108, 28, NetAction, 10, green);
  label(card, "Backlight", 12, 64, 86, &lv_font_montserrat_14);
  slider(card, 100, 68, 190, 10, backlight, Backlight, LV_EVENT_VALUE_CHANGED);
  fields.githubUpdateButton = button(card, githubUpdateAvailable ? "Install update" : "Check update",
                                     12, 94, 120, 32, NetAction, 12);
  updateAwakeCaption(button(card, "", 140, 94, 152, 32, AwakeMode, 0, green));
  fields.status = label(card, "", 12, 130, 280, &lv_font_montserrat_12, muted);
  fields.otaUrl = label(card, "", 12, 150, 280, &lv_font_montserrat_12, muted);
  // Even 8 px gaps; the row ends at x=292 like the other controls
  // (Wi-Fi setup, Work Start/Stop) instead of running to 308,
  // where Rotate sat flush on the card edge and looked clipped.
  button(card, "Open web OTA", 12, 172, 112, 25, NetAction, 11, green);
  button(card, soundEnabled() ? "Sound On" : "Mute", 132, 172, 88, 25,
         SoundToggle, 0, soundEnabled() ? green : danger);
  button(card, "Rotate", 228, 172, 64, 25, FlipDisplay, 0, green);
  label(card, "Desk Buddy v" DESKBUDDY_VERSION, 12, 202, 280, &lv_font_montserrat_14, amber);
}

void buildWork() {
  auto* session = box(body, 8, 8, 304, 66, surface, 12);
  fields.workState = label(session, "Work session", 12, 6, 126, &lv_font_montserrat_14, muted);
  fields.workTime = label(session, "00:00", 12, 22, 126, &lv_font_montserrat_28);
  fields.workButton = button(session, "Start", 214, 12, 78, 30, WorkToggle, 0, green);
  fields.workPause = button(session, "Pause", 144, 12, 64, 30, WorkPause, 0, green);
  fields.move = label(session, "", 12, 50, 280, &lv_font_montserrat_12, muted);
  auto* water = box(body, 8, 80, 148, 58, surface, 12);
  fields.water = label(water, "", 10, 6, 128, &lv_font_montserrat_14);
  label(water, "250 ml/h", 10, 35, 72, &lv_font_montserrat_12, muted);
  button(water, "+1 cup", 82, 30, 58, 24, WaterPlus);
  auto* eyes = box(body, 164, 80, 148, 58, surface, 12);
  label(eyes, "Eyes 20-20-20", 10, 6, 128, &lv_font_montserrat_14);
  fields.eyes = label(eyes, "Every 20 min look 20 ft away for 20 s", 10, 26, 128, &lv_font_montserrat_12, muted);
  lv_label_set_long_mode(fields.eyes, LV_LABEL_LONG_WRAP);
  lv_obj_set_height(fields.eyes, 30);
  auto* med = box(body, 8, 144, 304, 90, surface, 12);
  label(med, "Medicine", 12, 6, 128, &lv_font_montserrat_14);
  fields.medCount = button(med, "", 226, 4, 66, 22, MedCount, 1, green);
  auto* doses = box(med, 0, 31, 304, 54, surface);
  lv_obj_set_flex_flow(doses, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(doses, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(doses, 8, 0);
  for (int i = 0; i < WORK_MED_MAX; ++i) {
    auto* row = box(doses, 0, 0, 66, 54, surface);
    fields.medRow[i] = row;
    auto* adjust = button(row, "--:--", 0, 0, 66, 24, MedTime, i, surface);
    fields.medTime[i] = lv_obj_get_child(adjust, 0);
    lv_obj_set_style_text_font(fields.medTime[i], &lv_font_montserrat_16, 0);
    lv_obj_set_height(fields.medTime[i], lv_font_montserrat_16.line_height);
    fields.medToggle[i] = toggle(row, 11, 29, MedToggle, i);
  }
}
void rebuildPage() {
  printConfirm = PrintConfirm::None;
  plugArmed = false;
  stopwatchRenderedMs = -1;
  lv_obj_clean(body);
  fields = Fields{};
  switch (active) {
    case Home:
      buildHome();
      uiUpdateClock();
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
      format(fields.wifi, "WiFi: %s", ssid);
      format(fields.ip, "IP: %s", ip);
      if (strcmp(ip, "--") == 0) put(fields.otaUrl, "Web OTA: connect to Wi-Fi");
      else format(fields.otaUrl, "Web OTA: http://%s/update", ip);
      put(fields.status, status);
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

void clearPrinterConfirmation() {
  if (printConfirm == PrintConfirm::Pause) caption(fields.pauseButton, "Pause");
  if (printConfirm == PrintConfirm::Cancel) caption(fields.cancelButton, "Cancel");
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
  timeEditor = box(lv_layer_top(), 0, 0, width, height, canvas);
  lv_obj_add_flag(timeEditor, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(timeEditor, LV_OBJ_FLAG_GESTURE_BUBBLE);
  color(timeEditor, text);
  lv_obj_set_style_bg_opa(timeEditor, LV_OPA_50, 0);
  auto* dialog = box(timeEditor, 20, 40, 280, 160, surface, 12);
  lv_obj_set_style_border_width(dialog, 2, 0);
  lv_obj_set_style_border_color(dialog, lv_color_hex(amber), 0);
  char title[24];
  if (kind == 1) snprintf(title, sizeof(title), "Alarm %d", slot + 1);
  else snprintf(title, sizeof(title), "Medicine %d", slot + 1);
  label(dialog, title, 14, 10, 248, &lv_font_montserrat_20);
  editTimeLabel = label(dialog, "--:--", 14, 40, 248, &lv_font_montserrat_28, text, LV_TEXT_ALIGN_CENTER);
  button(dialog, "H-", 14, 80, 58, 32, TimeEditHour, -1, green);
  button(dialog, "H+", 80, 80, 58, 32, TimeEditHour, 1, green);
  button(dialog, "M-", 146, 80, 58, 32, TimeEditMinute, -5, green);
  button(dialog, "M+", 212, 80, 58, 32, TimeEditMinute, 5, green);
  button(dialog, "Done", 14, 122, 248, 28, TimeEditDone, 0, green);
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
        case 3:
          // The plug powers the printer: turning it off mid-print ruins
          // the job, so the first tap only arms, like PrinterCancel.
          // A second tap within 5 s confirms. Turning on needs no confirm.
          if (plugData.on && !(plugArmed && millis() - plugArmedAt < 5000)) {
            plugArmed = true;
            plugArmedAt = millis();
            uiShowToast("Tap again to turn off Plug i7");
          } else {
            plugArmed = false;
            request(NetworkAction::PlugPower, !plugData.on);
          }
          break;
        case 10: request(NetworkAction::WifiSetup); break;
        case 11: request(NetworkAction::EnableWebUpdate); break;
        case 12:
          request(githubUpdateAvailable ? NetworkAction::GithubInstallUpdate : NetworkAction::GithubCheckUpdate);
          break;
      }
      break;
    case LightDetails: lightDetails = !lightDetails; rebuild = true; break;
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
        med.snoozeUntil = 0;
      } else break;
      refreshEditTime();
      break;
    }
    case TimeEditDone:
      if (editKind == 1) alarmScheduleChanged(editSlot);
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
  body = box(screen, 0, 0, width, height, canvas);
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
      eligible = !uiModalBusy() && (!target || !lv_obj_check_type(target, &lv_slider_class));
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
    if (active != pendingPage) {
      active = static_cast<Page>(pendingPage);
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
  if (plugArmed && millis() - plugArmedAt >= 5000) plugArmed = false;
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
    plugArmed = false;
    panelBacklight(0);
  }
}

void uiBacklight(int percent) {
  backlight = constrain(percent, 10, 100);
  if (!backlightSleeping) panelBacklight(backlight);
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
  toast = box(lv_layer_top(), 28, 96, 264, 48, surface, 12);
  auto* dialog = toast;
  lv_obj_set_style_border_width(dialog, 2, 0);
  lv_obj_set_style_border_color(dialog, lv_color_hex(amber), 0);
  auto* message = label(dialog, msg, 14, 0, 236, &lv_font_montserrat_12, text, LV_TEXT_ALIGN_CENTER);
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
  if (kind == 4) beepMed();
  else if (kind == PrintCompleteReminder) beepPrintComplete();
  else alarmLoopStart();
  reminder = box(lv_layer_top(), 0, 0, width, height, canvas);
  lv_obj_add_flag(reminder, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(reminder, LV_OBJ_FLAG_GESTURE_BUBBLE);
  color(reminder, text);
  lv_obj_set_style_bg_opa(reminder, LV_OPA_50, 0);
  auto* dialog = box(reminder, 20, 50, 280, 140, surface, 12);
  lv_obj_set_style_border_width(dialog, 2, 0);
  lv_obj_set_style_border_color(dialog, lv_color_hex(amber), 0);
  label(dialog, kind == 4 ? "Medicine" : title, 14, 10, 248, &lv_font_montserrat_20);
  // Printer alerts carry the error text, so they get the smaller font
  // to fit two lines in the dialog.
  auto* description = label(dialog, message, 14, 44, 248,
                            (kind == 7 || kind == PrintCompleteReminder) ? &lv_font_montserrat_12 : &lv_font_montserrat_14, text);
  lv_label_set_long_mode(description, LV_LABEL_LONG_WRAP);
  lv_obj_set_height(description, 36);
  if (kind == PrintCompleteReminder) {
    reminderAction = button(dialog, "OK", 14, 84, 248, 38, ReminderDone, 0, green);
  } else if (kind == 5 || kind == 6 || kind == 7) {
    // Alarm-style: one red Stop button, full width. No snooze.
    reminderAction = button(dialog, "Stop", 14, 84, 248, 38, ReminderDone, 0, danger);
  } else {
    // Water / move / eye / medicine: primary action + Snooze 10m.
    // Move and eye start a timed break: "Start" begins a countdown
    // (5 min / 20 s) shown on this button, then it becomes "Done".
    const char* action = kind == 1 ? "Log water" : kind == 4 ? "Taken" : "Start";
    reminderAction = button(dialog, action, 14, 84, 118, 38, ReminderDone, 0, green);
    button(dialog, "Snooze 10m", 144, 84, 118, 38, ReminderSnooze);
  }
#ifdef DESKBUDDY_WOKWI
  Serial.printf("Dialog shown %d: %s\n", kind, title);
#endif
  return true;
}

void uiUpdateClock() {
  if (active != Home || !fields.clock) return;
  char date[20] = "Syncing time";
  const time_t now = time(nullptr);
  if (now > 1700000000) {
    struct tm local;
    localtime_r(&now, &local);
    char clock[8];
    strftime(clock, sizeof(clock), "%H:%M", &local);
    put(fields.clock, clock);
    strftime(date, sizeof(date), "%a %d %b", &local);
  }
  const char* comma = strchr(weatherData.location, ',');
  const int length = comma ? static_cast<int>(comma - weatherData.location) : static_cast<int>(strlen(weatherData.location));
  if (length > 0) format(fields.date, "%s - %.*s", date, length, weatherData.location);
  else put(fields.date, date);
}
void uiUpdateWeather(const WeatherData& current) {
  weatherData = current;
  if (active != Home || !fields.weather) return;
  weatherRenderedFresh = weatherFresh(current, millis());
  aqiRenderedFresh = airQualityFresh(current, millis());
  if (weatherRenderedFresh) {
    lv_obj_clear_flag(fields.weatherMetrics, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(fields.details, LV_OBJ_FLAG_HIDDEN);
    format(fields.temp, "%.0f%s", current.temp, Celsius);
    put(fields.weather, current.cond);
    format(fields.weatherValue[0], "%.0f\xC2\xB0", current.feels);
    format(fields.weatherValue[1], "%.0f%%", current.precipProb);
    format(fields.weatherValue[2], "%.0f%%", current.humidity);
    char wind[24];
    snprintf(wind, sizeof(wind), "%.0f km/h", current.wind);
    const lv_coord_t windLetterSpace = weatherTextWidth(wind) <= MetricValueWidth ? 0 : -1;
    if (weatherTextWidth(wind, windLetterSpace) > MetricValueWidth)
      snprintf(wind, sizeof(wind), "%.0fkm/h", current.wind);
    lv_obj_set_style_text_letter_space(fields.weatherValue[3], windLetterSpace, 0);
    put(fields.weatherValue[3], wind);
  } else {
    lv_obj_add_flag(fields.weatherMetrics, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(fields.details, LV_OBJ_FLAG_HIDDEN);
    put(fields.temp, "--");
    put(fields.weather, current.ok ? "Weather stale" : "Weather offline");
    put(fields.details, current.location);
  }
  uiUpdateClock();
  if (aqiRenderedFresh) {
    uint32_t background;
    uint32_t foreground = white;
    if (current.aqi <= 50) {
      background = 0x2E7D5B;
    } else if (current.aqi <= 100) {
      background = 0xF1C35D;
      foreground = text;
    } else if (current.aqi <= 150) {
      background = 0xE8964F;
      foreground = text;
    } else if (current.aqi <= 200) {
      background = 0xB23A2E;
    } else if (current.aqi <= 300) {
      background = 0x795091;
    } else {
      background = 0x792F49;
    }
    color(fields.airPill, background);
    lv_obj_set_style_text_color(fields.air, lv_color_hex(foreground), 0);
    format(fields.air, "AQI %d", current.aqi);
  } else {
    color(fields.airPill, surface);
    lv_obj_set_style_text_color(fields.air, lv_color_hex(text), 0);
    put(fields.air, "AQI --");
  }
  caption(fields.forecastTitle, rain ? "Rain mm" : TempCelsius);
  color(fields.forecastTitle, rain ? blue : amber);
  lv_obj_set_style_bg_color(fields.forecastTitle, lv_color_hex(rain ? 0x175A8F : 0x9C652B), LV_STATE_PRESSED);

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
      format(fields.hourValue[i], rain ? "%.1f" : "%.0f", val);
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
  for (int i = 0; i < 7; ++i) {
    const bool available = weatherRenderedFresh && current.dailyDay[i][0];
    dayGlyphs[i] = available ? glyphForCode(current.dailyCode[i]) : WeatherGlyph::None;
    lv_obj_invalidate(fields.dayGlyph[i]);
    if (available) {
      put(fields.day[i], i == 0 ? "Today" : current.dailyDay[i]);
      format(fields.dayRange[i], "%.0f", current.dailyMax[i]);
    } else {
      put(fields.day[i], "--");
      put(fields.dayRange[i], "--");
    }
  }
}
void uiUpdateTimer() {
  if (active != Timer || !fields.countdown) return;
  duration(fields.countdown, g_timer.cdLeftSec);
  updateStopwatch();
  caption(fields.cdButton, g_timer.cdRunning ? "Stop" : "Start");
  caption(fields.swButton, g_timer.swRunning ? "Stop" : "Start");
  for (int i = 0; i < 2; ++i) {
    const auto& alarm = g_timer.alarms[i];
    format(fields.alarm[i], "%02d:%02d", alarm.hour, alarm.minute);
    checked(fields.alarmToggle[i], alarm.enabled);
  }
}

void uiUpdateLights(const BulbState& bulb, const SwitchState switches[2], const PlugState& plug) {
  bulbData = bulb;
  switchData[0] = switches[0];
  switchData[1] = switches[1];
  plugData = plug;
  if (active != Lights || !fields.bright) return;
  put(fields.lightStatus[0], bulb.ok ? bulb.on ? "On" : "Off" : "Offline");
  const int brightnessPct = (constrain(bulb.bright, 10, 1000) - 10) * 100 / 990;
  const int temperaturePct = constrain(bulb.temp, 0, 1000) / 10;
  if (bulb.ok) format(fields.brightnessValue, "Brightness %d%%", brightnessPct);
  else put(fields.brightnessValue, "Brightness --");
  if (bulb.ok && !lv_obj_has_state(fields.bright, LV_STATE_PRESSED))
    lv_slider_set_value(fields.bright, brightnessPct, LV_ANIM_OFF);
  enabled(fields.bright, bulb.ok);
  if (fields.tempSlider) {
    if (bulb.ok && !lv_obj_has_state(fields.tempSlider, LV_STATE_PRESSED))
      lv_slider_set_value(fields.tempSlider, temperaturePct, LV_ANIM_OFF);
    enabled(fields.tempSlider, bulb.ok);
    for (auto* preset : fields.lightPreset) enabled(preset, bulb.ok);
  }
  checked(fields.device[0], bulb.on);
  enabled(fields.device[0], bulb.ok);
  if (lightDetails) return;
  for (int i = 0; i < 2; ++i) {
    put(fields.lightStatus[i + 1], switches[i].ok ? switches[i].on ? "On" : "Off" : "Offline");
    checked(fields.device[i + 1], switches[i].on);
    enabled(fields.device[i + 1], switches[i].ok);
  }
  put(fields.lightStatus[3], plug.ok ? plug.on ? "On" : "Off" : "Offline");
  char watts[16] = "-- W", amps[16] = "-- A";
  if (plug.ok && plug.watts >= 0) snprintf(watts, sizeof(watts), "%.1f W", plug.watts);
  if (plug.ok && plug.amps >= 0) snprintf(amps, sizeof(amps), "%.2f A", plug.amps);
  format(fields.power, "%s  %s", watts, amps);
  if (plug.todayKwh >= 0) format(fields.energy, "%.3f kWh today", plug.todayKwh);
  else put(fields.energy, "-- kWh today");
  checked(fields.device[3], plug.on);
  enabled(fields.device[3], plug.ok);
}

void uiUpdatePrinter(const PrinterData& printer, const PlugState& plug) {
  printerData = printer;
  plugData = plug;
  if (active != Printer || !fields.printerState) return;
  const bool fresh = printerFresh();
  printerRenderedFresh = fresh;
  if (!fresh && !printerOfflineNotified) {
    printerOfflineNotified = true;
    uiShowToast("Printer offline");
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
  put(fields.printerState, fresh ? state : "Printer offline");
  lv_obj_set_style_text_color(fields.printerState,
                              lv_color_hex(fresh && printer.error ? danger : text), 0);
  put(fields.file, hasJob ? printer.filename : "--");
  put(fields.printMessage, fresh ? printer.message : "");
  lv_obj_set_style_text_color(fields.printMessage,
                              lv_color_hex(fresh && printer.error ? danger : muted), 0);
  const float progress = printer.progress >= 0 ? printer.progress : printer.fileProgress;
  const bool hasProgress = hasJob && progress >= 0 && isfinite(progress);
  if (hasProgress) format(fields.printProgress, "%.0f%%", constrain(progress, 0.0f, 1.0f) * 100);
  else put(fields.printProgress, "--");
  const int barValue = hasProgress && progress > 0
      ? max(1, static_cast<int>(lroundf(constrain(progress, 0.0f, 1.0f) * 1000))) : 0;
  lv_bar_set_value(fields.progressBar, barValue, LV_ANIM_OFF);
  if (hasJob && printer.curLayer >= 0 && printer.totalLayer > 0)
    format(fields.layer, "Layer %d/%d", printer.curLayer, printer.totalLayer);
  else if (hasJob && printer.curLayer >= 0)
    format(fields.layer, "Layer %d/--", printer.curLayer);
  else if (hasJob && printer.totalLayer > 0)
    format(fields.layer, "Layer --/%d", printer.totalLayer);
  else put(fields.layer, "Layer --");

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
    if (validRemaining) {
      const auto minutesLeft = static_cast<long>(ceilf(remaining / 60));
      format(fields.printTime, "Time %ld:%02ld | -%ld:%02ld",
             minutes / 60, minutes % 60, minutesLeft / 60, minutesLeft % 60);
    } else format(fields.printTime, "Time %ld:%02ld", minutes / 60, minutes % 60);
  } else put(fields.printTime, "Time --");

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
    format(fields.head, "Nozzle %.0f/%.0f", printer.nozzle, printer.nozzleTarget);
  else if (available && printer.nozzle > -999)
    format(fields.head, "Nozzle %.0f", printer.nozzle);
  else put(fields.head, "Nozzle --");
  if (available && printer.bed > -999 && printer.bedTarget > -999)
    format(fields.bed, "Bed %.0f/%.0f", printer.bed, printer.bedTarget);
  else if (available && printer.bed > -999)
    format(fields.bed, "Bed %.0f", printer.bed);
  else put(fields.bed, "Bed --");
  char fan[16] = "--", z[16] = "--";
  if (available && printer.fan >= 0) snprintf(fan, sizeof(fan), "%.0f%%", printer.fan * 100);
  if (available && printer.z >= 0) snprintf(z, sizeof(z), "%.2f", printer.z);
  format(fields.fanZ, "Fan %s  Z %s", fan, z);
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
  if (printConfirm != PrintConfirm::Cancel) {
    caption(fields.cancelButton, hasJob && !printer.cancelReady ? "No job ID" : "Cancel");
  }
}
void uiUpdateWork() {
  if (active != Work || !fields.workTime) return;
  char doses[12];
  snprintf(doses, sizeof(doses), "%d/day", g_work.medCount);
  caption(fields.medCount, doses);
  for (int i = 0; i < WORK_MED_MAX; ++i) {
    if (i >= g_work.medCount) lv_obj_add_flag(fields.medRow[i], LV_OBJ_FLAG_HIDDEN);
    else lv_obj_clear_flag(fields.medRow[i], LV_OBJ_FLAG_HIDDEN);
    const auto& med = g_work.meds[i];
    format(fields.medTime[i], "%02d:%02d", med.hour, med.minute);
    lv_obj_set_style_text_color(fields.medTime[i], lv_color_hex(med.taken ? green : text), 0);
    checked(fields.medToggle[i], med.enabled);
  }
  format(fields.workTime, "%02ld:%02ld", g_work.sitSec / 3600, g_work.sitSec / 60 % 60);
  put(fields.workState, g_work.paused ? "Session paused" : "Work session");
  caption(fields.workButton, g_work.running ? "Stop" : "Start");
  color(fields.workButton, g_work.running ? danger : green);
  lv_obj_set_style_bg_color(fields.workButton,
                            lv_color_hex(g_work.running ? 0x8E2B20 : 0x256B4C), LV_STATE_PRESSED);

  caption(fields.workPause, g_work.paused ? "Resume" : "Pause");
  if (g_work.running) lv_obj_clear_flag(fields.workPause, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(fields.workPause, LV_OBJ_FLAG_HIDDEN);
  format(fields.water, "Water %d/%d", g_work.waterGlasses, WORK_WATER_GOAL);
  if (g_work.running) {
    const long moveLeft = g_work.snoozeMoveAt >= 0 ? g_work.snoozeMoveAt - g_work.sitSec : WORK_MOVE_EVERY_SEC - g_work.sinceMove;
    const long waterLeft = g_work.snoozeWaterAt >= 0 ? g_work.snoozeWaterAt - g_work.sitSec : WORK_WATER_EVERY_SEC - g_work.sinceWater;
    format(fields.move, "Move in %ld min   Water in %ld min", (max(0L, moveLeft) + 59) / 60, (max(0L, waterLeft) + 59) / 60);
  } else put(fields.move, "Move every 30 min   Water every hour");
}

void uiSetWifi(const char* wifiName, const char* address) {
  snprintf(ssid, sizeof(ssid), "%s", wifiName && *wifiName ? wifiName : "Offline");
  snprintf(ip, sizeof(ip), "%s", address && *address ? address : "--");
  if (active == Settings) {
    format(fields.wifi, "WiFi: %s", ssid);
    format(fields.ip, "IP: %s", ip);
    if (strcmp(ip, "--") == 0) put(fields.otaUrl, "Web OTA: connect to Wi-Fi");
    else format(fields.otaUrl, "Web OTA: http://%s/update", ip);
  }
}

void uiSetUpdateAvailable(bool available) {
  githubUpdateAvailable = available;
  if (active == Settings) caption(fields.githubUpdateButton, available ? "Install update" : "Check update");
}

void uiSetStatus(const String& message) {
  snprintf(status, sizeof(status), "%s", message.c_str());
  if (active == Settings) put(fields.status, status);
}
