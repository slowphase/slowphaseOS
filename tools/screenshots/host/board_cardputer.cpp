// Board stand-ins for the screenshot renderer: the parts of the Cardputer ADV port
// (boards/m5stack-cardputer/interface.cpp) and storage helpers that talk to hardware,
// replaced with fixed, deterministic values. Nothing here is part of the device firmware.
#include <Arduino.h>
#include <ESP32Time.h>
#include <LittleFS.h>
#include <SD.h>
#include <esp_heap_caps.h>
#include <globals.h>
#include "host_runtime.h"
#include "modules/slowphase/keytap.h"
#include <string>

// Representative device state shown in the screenshots.
static const int kBatteryPercent = 82;
static const long kClockStart = 10 * 3600 + 24 * 60; // 10:24:00 on the first screen

int getBattery() { return kBatteryPercent; }

// Internal flash file system: mounted and empty apart from what a scene puts there.
// The microSD card is absent unless a scene inserts one (an empty in-memory card).
bool setupLittleFS(uint8_t) { LittleFS.mounted = true; return true; }
void closeLittleFS() {}
bool setupSdCard(uint8_t) { sdcardMounted = SD.mounted = hostSdInserted(); return sdcardMounted; }
void closeSdCard() {}
bool checkLittleFsSize() { return true; }
bool checkLittleFsSizeNM() { return true; }
bool getFsStorage(FS *&fs) { fs = sdcardMounted ? (FS *)&SD : (FS *)&LittleFS; return true; }

// Real-time clock: a fixed start time that advances with the renderer's simulated clock.
ESP32Time::ESP32Time() {}
ESP32Time::ESP32Time(long) {}
void ESP32Time::setTime(unsigned long, int) {}
void ESP32Time::setTime(int, int, int, int, int, int, int) {}
void ESP32Time::setTimeStruct(tm) {}
tm ESP32Time::getTimeStruct() {
    tm t = {};
    const long s = kClockStart + (long)(millis() / 1000);
    t.tm_hour = (int)(s / 3600 % 24);
    t.tm_min = (int)(s / 60 % 60);
    t.tm_sec = (int)(s % 60);
    t.tm_mday = 14;
    t.tm_mon = 5;
    t.tm_year = 126;
    t.tm_wday = 0;
    return t;
}
unsigned long ESP32Time::getEpoch() { return 1781000000UL + millis() / 1000; }
unsigned long ESP32Time::getLocalEpoch() { return getEpoch(); }
int ESP32Time::getHour(bool) { return getTimeStruct().tm_hour; }
int ESP32Time::getMinute() { return getTimeStruct().tm_min; }
int ESP32Time::getSecond() { return getTimeStruct().tm_sec; }
int ESP32Time::getDay() { return 14; }
int ESP32Time::getMonth() { return 5; }
int ESP32Time::getYear() { return 2026; }
String ESP32Time::getTime(String) {
    char b[16];
    const tm t = getTimeStruct();
    snprintf(b, sizeof b, "%02d:%02d:%02d", t.tm_hour, t.tm_min, t.tm_sec);
    return String(b);
}
String ESP32Time::getTime() { return getTime(String()); }

// Normal boot: the 64 KiB SDR bank joins the heap (modules/wifi/sdr.cpp on the device).
void sdrBankReleaseForRadio() {
    static bool released = false;
    if (released) return;
    released = true;
    hostHeap.total += 64 * 1024;
    hostHeap.freeBytes += 64 * 1024;
}

// ---- keyboard ----
// The board's input task (taskInputHandler in src/main.cpp) runs every 10 ms: once any
// check() has read a press (AnyKeyPress cleared) or 75 ms have passed, it clears every flag.
static bool g_keyActive = false;
static uint32_t g_keyAt = 0;
static bool keyBusy() {
    if (!g_keyActive) return false;
    if (!AnyKeyPress || hostNow() - g_keyAt > 75) {
        NextPress = PrevPress = UpPress = DownPress = SelPress = EscPress = false;
        NextPagePress = PrevPagePress = AnyKeyPress = false;
        KeyStroke.Clear();
        g_keyActive = false;
    }
    return g_keyActive;
}

// One key press on the Cardputer ADV keyboard, raising the same flags the board's
// InputHandler raises (boards/m5stack-cardputer/interface.cpp): ';' up, '.' down,
// ',' left, '/' right, Enter select, '`' back. While a typing screen has raw capture on,
// the key is also queued for it, as the keyboard driver does.
static void press(const std::string &k) {
    char c = 0;
    uint8_t tap = 0;
    if (k == "up") c = ';';
    else if (k == "down") c = '.';
    else if (k == "left") c = ',';
    else if (k == "right") c = '/';
    else if (k == "back") c = '`';
    else if (k == "ok") tap = TAP_ENTER;
    else if (k == "del") tap = TAP_BACKSPACE;
    else if (k == "tab") tap = TAP_TAB;
    else if (k.rfind("fn:", 0) == 0 && k.size() == 4) { c = k[3]; tap = TAP_FN; }
    else if (k.rfind("char:", 0) == 0 && k.size() == 6) c = k[5];
    else { fprintf(stderr, "renderer: unknown key '%s'\n", k.c_str()); exit(2); }

    AnyKeyPress = true;
    const bool fn = tap & TAP_FN;
    if (tap & TAP_ENTER) SelPress = true;
    else if (tap & TAP_BACKSPACE) EscPress = true;
    else if (c == '`' && !fn) EscPress = true;
    else if (c == ';') { UpPress = true; PrevPress = true; }
    else if (c == '.') { DownPress = true; NextPress = true; }
    else if (c == ',') PrevPress = true;
    else if (c == '/') NextPress = true;
    KeyStroke.Clear();
    KeyStroke.pressed = true;
    if (tap & TAP_ENTER) KeyStroke.enter = true;
    else if (tap & TAP_BACKSPACE) KeyStroke.del = true;
    else if (c) KeyStroke.word.push_back(c);
    g_keyActive = true;
    g_keyAt = hostNow();
    if (slowphaseKeyTapEnabled) slowphaseKeyTapPush(c, tap);
}


// Registered before setup() runs (see scenes.cpp).
void cardputerKeyboard() { hostSetKeyHandlers(press, keyBusy); }
