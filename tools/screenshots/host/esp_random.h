#pragma once
#include "Arduino.h"
inline uint32_t esp_random() { return 0x12345678; }
inline void esp_fill_random(void *b, size_t n) { memset(b, 0x5A, n); }
