#pragma once
// Stand-in for the Cardputer ADV keyboard controller (TCA8418) in slowboot, for the
// screenshot renderer: key events come from the scene script (slowboot_host.cpp).
#include <Arduino.h>
#include <Wire.h>
int hostTcaAvailable();
int hostTcaGetEvent();
class Adafruit_TCA8418 {
public:
    bool begin(uint8_t = 0x34, TwoWire * = nullptr) { return true; }
    bool matrix(uint8_t, uint8_t) { return true; }
    void flush() {}
    int available() { return hostTcaAvailable(); }
    int getEvent() { return hostTcaGetEvent(); }
};
