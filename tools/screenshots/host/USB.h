#pragma once
#include "Arduino.h"
struct ESPUSB { bool begin() { return true; } };
extern ESPUSB USB;
#include "Bad_Usb_Lib.h"
