#pragma once
#include "Arduino.h"
class RF24 { public: RF24(int = 0, int = 0, uint32_t = 0) {} bool begin() { return false; } bool isChipConnected() { return false; } void powerDown() {} void powerUp() {} void setChannel(uint8_t) {} void stopListening() {} void startListening() {} };
