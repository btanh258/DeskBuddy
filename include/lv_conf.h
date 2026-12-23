// LVGL 8.3 config for Desk Buddy on CYD (no PSRAM, 4 MB flash).
// Only the current page and navigation controls occupy the LVGL pool.
#ifndef LV_CONF_H
#define LV_CONF_H
#define LV_CONF_INCLUDE_SIMPLE 1
#define LV_COLOR_DEPTH 16
#if defined(DESKBUDDY_GOFA) && defined(ESP_PLATFORM)
// Keep small objects in a dedicated arena and return page overflow to ESP-IDF.
#define LV_MEM_CUSTOM 1
#define LV_MEM_CUSTOM_INCLUDE "gofa_lv_pool.h"
#define LV_MEM_CUSTOM_ALLOC gofaLvAlloc
#define LV_MEM_CUSTOM_REALLOC gofaLvRealloc
#define LV_MEM_CUSTOM_FREE gofaLvFree
#else
#define LV_MEM_SIZE (44U * 1024U)
#define LV_MEM_ADR 0
#endif
#define LV_USE_PERF_MONITOR 0
#define LV_USE_LOG 0
#ifdef DESKBUDDY_GOFA
// DeskBuddy positions widgets explicitly, including the HUD.
#define LV_USE_GRID 0
#define LV_USE_FLEX 0
#define LV_USE_WIN 0
#define LV_USE_LIST 0
#define LV_USE_MENU 0
#define LV_USE_MSGBOX 0
#define LV_USE_TABVIEW 0
#define LV_USE_CALENDAR 0
#define LV_FONT_MONTSERRAT_12 0
#define LV_FONT_MONTSERRAT_14 0
#define LV_FONT_MONTSERRAT_16 0
#define LV_FONT_MONTSERRAT_20 0
#define LV_FONT_MONTSERRAT_28_COMPRESSED 0
#define LV_FONT_CUSTOM_DECLARE LV_FONT_DECLARE(lv_font_montserrat_12) LV_FONT_DECLARE(lv_font_montserrat_14) \
    LV_FONT_DECLARE(lv_font_montserrat_16) LV_FONT_DECLARE(lv_font_montserrat_20) \
    LV_FONT_DECLARE(lv_font_montserrat_28_compressed) LV_FONT_DECLARE(lv_font_montserrat_48)
#else
#define LV_FONT_MONTSERRAT_12 1
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_16 1
#define LV_FONT_MONTSERRAT_20 1
#define LV_FONT_MONTSERRAT_28_COMPRESSED 1
#define LV_FONT_CUSTOM_DECLARE LV_FONT_DECLARE(lv_font_montserrat_48)
#endif
#define LV_FONT_MONTSERRAT_24 0
#define LV_FONT_MONTSERRAT_28 0
#define LV_FONT_MONTSERRAT_32 0
#define LV_FONT_MONTSERRAT_48 0
#define LV_FONT_DEFAULT &lv_font_montserrat_14
#define LV_USE_FONT_COMPRESSED 1
#define LV_USE_ARC 1
#define LV_USE_BAR 1
#define LV_USE_BTN 1
#define LV_USE_CHART 0
#define LV_USE_LABEL 1
#define LV_USE_SLIDER 1
#define LV_USE_SWITCH 1
#define LV_USE_TILEVIEW 0
#define LV_USE_IMG 1
#define LV_TICK_CUSTOM 0
#define LV_DISP_DEF_REFR_PERIOD 30
#define LV_INDEV_DEF_READ_PERIOD 30
#define LV_USE_THEME_DEFAULT 0
#endif /* LV_CONF_H */
