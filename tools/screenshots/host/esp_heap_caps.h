#pragma once
#include "Arduino.h"
#define MALLOC_CAP_EXEC (1 << 0)
#define MALLOC_CAP_32BIT (1 << 1)
#define MALLOC_CAP_8BIT (1 << 2)
#define MALLOC_CAP_DMA (1 << 3)
#define MALLOC_CAP_SPIRAM (1 << 10)
#define MALLOC_CAP_INTERNAL (1 << 11)
#define MALLOC_CAP_DEFAULT (1 << 12)
// Sample heap figures for the screenshots (before the 64 KiB SDR bank joins the heap;
// see sdrBankReleaseForRadio in board_cardputer.cpp). Not measurements from a device.
struct HostHeap { size_t freeBytes = 112268, minFree = 86412, largest = 98292, largestDma = 98292, total = 239660; };
extern HostHeap hostHeap;
inline size_t heap_caps_get_free_size(uint32_t) { return hostHeap.freeBytes; }
inline size_t heap_caps_get_minimum_free_size(uint32_t) { return hostHeap.minFree; }
inline size_t heap_caps_get_largest_free_block(uint32_t caps) { return caps & MALLOC_CAP_DMA ? hostHeap.largestDma : hostHeap.largest; }
inline size_t heap_caps_get_total_size(uint32_t) { return hostHeap.total; }
inline void *heap_caps_malloc(size_t n, uint32_t) { return malloc(n); }
inline void *heap_caps_calloc(size_t a, size_t b, uint32_t) { return calloc(a, b); }
inline void heap_caps_free(void *p) { free(p); }
inline bool heap_caps_check_integrity_all(bool) { return true; }
typedef struct { size_t total_free_bytes, total_allocated_bytes, largest_free_block, minimum_free_bytes, allocated_blocks, free_blocks, total_blocks; } multi_heap_info_t;
inline void heap_caps_get_info(multi_heap_info_t *i, uint32_t) { memset(i, 0, sizeof *i); i->total_free_bytes = hostHeap.freeBytes; i->largest_free_block = hostHeap.largest; i->minimum_free_bytes = hostHeap.minFree; }
inline esp_err_t heap_caps_add_region_with_caps(const uint32_t *, intptr_t, intptr_t) { return ESP_OK; }
inline esp_err_t heap_caps_add_region(intptr_t, intptr_t) { return ESP_OK; }
