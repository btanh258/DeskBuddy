#ifdef DESKBUDDY_GOFA_PANEL
// Standalone radio and display bench test. It never selects another boot slot.
#include <Arduino.h>
#include "gofa_view.h"
#include "panel.h"
#include "device_config.h"

namespace {
bool toggle = false, active = false;
uint32_t tick, refreshed;
void change(lv_event_t*) { toggle = true; }
void show() {
  auto* screen = lv_scr_act();
  lv_obj_clean(screen);
  if (active) {
    gofa::stop();
    auto* open = lv_btn_create(screen);
    lv_obj_set_size(open, 260, 72);
    lv_obj_set_style_bg_color(open, lv_color_hex(0x162532), 0);
    lv_obj_set_style_bg_opa(open, LV_OPA_COVER, 0);
    lv_obj_center(open);
    auto* text = lv_label_create(open);
    lv_label_set_text(text, "BLE off  /  Open GOFA");
    lv_obj_set_style_text_color(text, lv_color_white(), 0);
    lv_obj_center(text);
    lv_obj_add_event_cb(open, change, LV_EVENT_SHORT_CLICKED, nullptr);
  } else {
    auto* exitButton = gofa::build(screen, true, true, [](lv_event_t*) { gofa::requestReconnect(); });
    lv_obj_add_event_cb(exitButton, change, LV_EVENT_SHORT_CLICKED, nullptr);
    if (gofa::prepare()) gofa::start();
    gofa::render(gofa::snapshot(), millis());
  }
  active = !active;
}
}

void uiCancelSwipe() {}
bool uiTrackSwipe(lv_indev_t*, lv_indev_data_t&) { return false; }

void setup() {
  deviceConfigBegin(true);
  panelBegin();
  lv_obj_remove_style_all(lv_scr_act());
  lv_obj_clear_flag(lv_scr_act(), LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0x0B141E), 0);
  lv_obj_set_style_bg_opa(lv_scr_act(), LV_OPA_COVER, 0);
  show();
  panelBacklight(55);
  tick = refreshed = millis();
}

void loop() {
  auto now = millis();
  lv_tick_inc(now - tick);
  tick = now;
  lv_timer_handler();
  if (toggle) {
    toggle = false;
    show();
  }
  if (active && now - refreshed >= 100) {
    gofa::pollReconnect();
    refreshed = now;
    gofa::render(gofa::snapshot(), millis());
  }
  delay(5);
}
#endif
