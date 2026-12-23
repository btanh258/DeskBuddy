#pragma once
#include <stdlib.h>
#include <esp_heap_caps.h>

static inline void* gofaLvPool(size_t size) {
  void* pool = heap_caps_malloc(size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!pool) abort();  // lv_tlsf_create_with_pool cannot handle a null address.
  return pool;
}
