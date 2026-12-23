#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <esp_heap_caps.h>
#include <multi_heap.h>

// Included by lv_mem.c only. DeskBuddy runs all LVGL work on the UI task.
// Reserve the common working set, allowing bigger pages to grow on demand.
// Keep the ESP-IDF heap and the private arena separate when freeing/resizing.
enum { gofaArenaSize = 26 * 1024 };
static uint8_t* gofaArena;
static multi_heap_handle_t gofaHeap;

static inline int gofaLvOwns(const void* p) {
  return gofaArena && (uintptr_t)p - (uintptr_t)gofaArena < gofaArenaSize;
}

static inline void* gofaLvAlloc(size_t size) {
  if (!gofaArena) {
    gofaArena = heap_caps_malloc(gofaArenaSize, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (gofaArena) {
      gofaHeap = multi_heap_register(gofaArena, gofaArenaSize);
      if (!gofaHeap) {
        heap_caps_free(gofaArena);
        gofaArena = NULL;
      }
    }
  }
  void* p = gofaHeap ? multi_heap_malloc(gofaHeap, size) : NULL;
  return p ? p : malloc(size);
}

static inline void gofaLvFree(void* p) {
  if (gofaLvOwns(p)) multi_heap_free(gofaHeap, p);
  else free(p);
}

static inline void* gofaLvRealloc(void* p, size_t size) {
  if (!p) return gofaLvAlloc(size);
  if (!size) {
    gofaLvFree(p);
    return NULL;
  }
  if (!gofaLvOwns(p)) return realloc(p, size);
  void* resized = multi_heap_realloc(gofaHeap, p, size);
  if (resized) return resized;
  // A failed growth must leave the old allocation valid.
  resized = malloc(size);
  if (resized) {
    const size_t old = multi_heap_get_allocated_size(gofaHeap, p);
    memcpy(resized, p, old < size ? old : size);
    multi_heap_free(gofaHeap, p);
  }
  return resized;
}
