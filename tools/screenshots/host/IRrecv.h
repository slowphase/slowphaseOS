#pragma once
#include "Arduino.h"
#include "IRremoteESP8266.h"
enum decode_type_t { UNKNOWN = -1, UNUSED = 0 };
struct decode_results { decode_type_t decode_type; uint64_t value; uint32_t address, command; uint16_t bits; volatile uint16_t *rawbuf; uint16_t rawlen; bool overflow, repeat; uint8_t state[53]; };
class IRrecv { public: IRrecv(uint16_t, uint16_t = 100, uint8_t = 15, bool = false) {} void enableIRIn(bool = false) {} void disableIRIn() {} bool decode(decode_results *, void * = nullptr, uint8_t = 0, uint16_t = 0) { return false; } void resume() {} };
