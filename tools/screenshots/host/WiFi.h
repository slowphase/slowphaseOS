#pragma once
#include "Arduino.h"
#include "WiFiType.h"
#include "IPAddress.h"
#include "esp_wifi.h"
class WiFiClient : public Stream { public: int connect(const char *, uint16_t) { return 0; } int connect(IPAddress, uint16_t) { return 0; } void stop() {} uint8_t connected() { return 0; } operator bool() { return false; }
    size_t write(uint8_t) override { return 1; } int available() override { return 0; } int read() override { return -1; } int peek() override { return -1; } };
class WiFiServer { public: WiFiServer(uint16_t = 80) {} void begin() {} void stop() {} WiFiClient available() { return WiFiClient(); } WiFiClient accept() { return WiFiClient(); } };
class WiFiUDP : public UDP {};
// Simulated Wi-Fi state for the screenshot scenes.
struct WiFiAPClass { bool started() { return false; } };
struct WiFiClass {
    WiFiAPClass AP;
    bool hostConnected = false; wifi_mode_t hostMode = WIFI_MODE_NULL;
    bool mode(wifi_mode_t m) { hostMode = m; return true; } wifi_mode_t getMode() { return hostMode; }
    bool isConnected() { return hostConnected; } wl_status_t status() { return hostConnected ? WL_CONNECTED : WL_DISCONNECTED; }
    IPAddress localIP() { return hostConnected ? IPAddress(192, 0, 2, 20) : IPAddress(); } IPAddress softAPIP() { return IPAddress(172, 0, 0, 1); }
    IPAddress gatewayIP() { return IPAddress(192, 0, 2, 1); } IPAddress subnetMask() { return IPAddress(255, 255, 255, 0); }
    String SSID() { return hostConnected ? "ExampleNet" : ""; } int32_t RSSI() { return -58; } String macAddress() { return "02:00:5E:10:00:01"; }
    bool disconnect(bool = false, bool = false) { hostConnected = false; return true; } bool softAPdisconnect(bool = false) { return true; }
    int16_t scanNetworks(bool = false, bool = false, bool = false, uint32_t = 300, uint8_t = 0, const char * = nullptr, const uint8_t * = nullptr) { return 0; }
    void scanDelete() {} String SSID(uint8_t) { return ""; } int32_t RSSI(uint8_t) { return 0; } wifi_auth_mode_t encryptionType(uint8_t) { return WIFI_AUTH_OPEN; } int32_t channel(uint8_t = 0) { return 6; } uint8_t *BSSID(uint8_t = 0) { static uint8_t b[6]; return b; } String BSSIDstr(uint8_t = 0) { return ""; }
    wl_status_t begin(const char *, const char * = nullptr, int32_t = 0, const uint8_t * = nullptr, bool = true) { return WL_DISCONNECTED; }
    bool softAP(const char *, const char * = nullptr, int = 1, int = 0, int = 4, bool = false) { return true; } bool softAPConfig(IPAddress, IPAddress, IPAddress) { return true; } bool config(IPAddress, IPAddress, IPAddress, IPAddress = IPAddress(), IPAddress = IPAddress()) { return true; }
    bool setHostname(const char *) { return true; } const char *getHostname() { return "slowphase"; } void setSleep(bool) {} bool setTxPower(int) { return true; } void persistent(bool) {} void setAutoReconnect(bool) {}
    uint8_t softAPgetStationNum() { return 0; } int onEvent(void *, int = 0) { return 0; } void removeEvent(int) {} void setScanMethod(int) {} void setSortMethod(int) {}
};
extern WiFiClass WiFi;
