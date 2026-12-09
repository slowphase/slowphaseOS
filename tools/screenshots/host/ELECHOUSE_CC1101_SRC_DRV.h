#pragma once
#include "Arduino.h"
class ELECHOUSE_CC1101 { public: bool getCC1101() { return false; } void Init() {} void setMHZ(float) {} void SetRx() {} void SetTx() {} void setSidle() {} void goSleep() {} int getRssi() { return -100; } void setPA(int) {} void setModulation(int) {} void setDRate(float) {} void setRxBW(float) {} void setPktFormat(int) {} void setSpiPin(int, int, int, int) {} void setGDO0(int) {} void setGDO(int, int) {} void setCCMode(int) {} void setDeviation(float) {} };
extern ELECHOUSE_CC1101 ELECHOUSE_cc1101;
