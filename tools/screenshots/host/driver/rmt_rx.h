#pragma once
#include "Arduino.h"
typedef struct { uint16_t duration0 : 15; uint16_t level0 : 1; uint16_t duration1 : 15; uint16_t level1 : 1; } rmt_symbol_word_t;
typedef void *rmt_channel_handle_t;
