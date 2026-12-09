#pragma once
#include "Arduino.h"
// Opaque NimBLE types: the renderer never starts Bluetooth.
class NimBLECharacteristic; class NimBLEServer; class NimBLEService; class NimBLEAdvertising; class NimBLEConnInfo;
class NimBLERemoteCharacteristic; class NimBLERemoteService; class NimBLEClient; class NimBLEScan; class NimBLEHIDDevice;
class NimBLEDevice { public: static void deinit(bool = false) {} static void init(const std::string &) {} };
enum esp_power_level_t { ESP_PWR_LVL_N12 = 0, ESP_PWR_LVL_N9, ESP_PWR_LVL_N6, ESP_PWR_LVL_N3, ESP_PWR_LVL_N0, ESP_PWR_LVL_P3, ESP_PWR_LVL_P6, ESP_PWR_LVL_P9 };
class NimBLEUUID { public: NimBLEUUID() {} NimBLEUUID(const char *) {} NimBLEUUID(uint16_t) {} std::string toString() const { return ""; } };
class NimBLEAddress { public: NimBLEAddress() {} std::string toString() const { return ""; } };
class NimBLEAdvertisedDevice { public: NimBLEAdvertisedDevice() {} std::string getName() const { return ""; } NimBLEAddress getAddress() const { return NimBLEAddress(); } int getRSSI() const { return 0; } };
typedef NimBLEDevice BLEDevice; typedef NimBLEScan BLEScan; typedef NimBLEAdvertisedDevice BLEAdvertisedDevice; typedef NimBLEServer BLEServer; typedef NimBLECharacteristic BLECharacteristic; typedef NimBLEUUID BLEUUID; typedef NimBLEAddress BLEAddress; typedef NimBLEClient BLEClient;
