#pragma once
#include <lvgl.h>
#include "gofa.h"

namespace gofa {
// The owner rebuilds the page on entry and deletes its children on exit.
lv_obj_t* build(lv_obj_t* page, bool vietnamese);
void render(const Data& data, uint32_t now);
}
