#pragma once
#include "Arduino.h"
struct CRGB { uint8_t r = 0, g = 0, b = 0; CRGB() {} CRGB(uint8_t a, uint8_t c, uint8_t d) : r(a), g(c), b(d) {} CRGB(uint32_t c) : r(c >> 16), g(c >> 8), b(c) {} enum { Black = 0, White = 0xFFFFFF, Red = 0xFF0000, Green = 0x00FF00, Blue = 0x0000FF }; };
struct CHSV { uint8_t h, s, v; CHSV(uint8_t a, uint8_t b, uint8_t c) : h(a), s(b), v(c) {} };
struct CFastLED { template <class... A> void addLeds(A...) {} void show() {} void setBrightness(uint8_t) {} void clear(bool = false) {} };
extern CFastLED FastLED;
