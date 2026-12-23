#pragma once
#include <lvgl.h>
#include "gofa.h"

namespace gofa {
// The owner rebuilds the page on entry and deletes its children on exit.
lv_obj_t* build(lv_obj_t* page, bool vietnamese, bool night, lv_event_cb_t reconnect = nullptr);
void render(const Data& data, uint32_t now);
}
