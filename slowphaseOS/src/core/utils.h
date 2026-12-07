#ifndef __UTILS_H__
#define __UTILS_H__
#include <Arduino.h>
#include <Wire.h>
void backToMenu();
void addOptionToMainMenu();
#include <functional>
// slowphaseOS v0.0.34: run a submenu that stays open after an app quits. `build` fills the global
// `options` (ending with addOptionToMainMenu()) and returns the title. It runs again each time,
// because apps overwrite `options`; the app just used stays highlighted. Esc or "Main Menu" leaves.
void stayInSubmenu(const std::function<String()> &build);
int getBattery() __attribute__((weak));
void updateClockTimezone();
#if !defined(HAS_RTC)
void restorePersistedClock();
#endif
void updateTimeStr(struct tm timeInfo);
void showDeviceInfo();
String formatTimeDecimal(uint32_t totalMillis);
String getOptionsJSON();
void touchHeatMap(struct BruceTouchPoint t);
void i2c_bulk_write(TwoWire *wire, uint8_t addr, const uint8_t *bulk_data);
void printMemoryUsage(const char *msg = "");
String repeatString(int length, String character);
String formatBytes(uint64_t bytes);
#endif
