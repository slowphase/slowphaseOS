#pragma once
#include "Arduino.h"
class IRsend { public: IRsend(uint16_t, bool = false, bool = true) {} void begin() {} void sendRaw(const uint16_t *, uint16_t, uint16_t) {} };
