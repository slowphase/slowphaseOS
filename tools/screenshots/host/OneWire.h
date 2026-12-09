#pragma once
#include "Arduino.h"
class OneWire { public: OneWire(uint8_t = 0) {} uint8_t reset() { return 0; } void write(uint8_t, uint8_t = 0) {} uint8_t read() { return 0; } void skip() {} void reset_search() {} bool search(uint8_t *) { return false; } static uint8_t crc8(const uint8_t *, uint8_t) { return 0; } };
