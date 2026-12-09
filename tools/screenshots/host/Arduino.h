#pragma once
// Host stand-in for the Arduino core, just enough for TFT_eSPI's generic processor path.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <string>
#include <algorithm>
#include <cerrno>
#include <sys/time.h>
#include <unistd.h>
typedef bool boolean; typedef uint8_t byte;
#define PROGMEM
#define PSTR(s) (s)
#define pgm_read_byte(a) (*(const uint8_t *)(a))
#define pgm_read_word(a) (*(const uint16_t *)(a))
#define pgm_read_dword(a) (*(const uint32_t *)(a))
#define pgm_read_ptr(a) (*(void *const *)(a))
#define pgm_read_float(a) (*(const float *)(a))
#define HIGH 1
#define LOW 0
#define OUTPUT 1
#define INPUT 0
#define INPUT_PULLUP 2
#define MSBFIRST 1
#define LSBFIRST 0
typedef int BitOrder;
#define SPI_MODE0 0
#define SPI_MODE3 3
#define DEC 10
#define HEX 16
#ifndef PI
#define PI 3.14159265358979323846
#endif
#define DEG_TO_RAD 0.017453292519943295
#define RAD_TO_DEG 57.29577951308232
#define _swap_int16_t(a, b) { int16_t t = a; a = b; b = t; }
void digitalWrite(int pin, int v);
inline void pinMode(int, int) {}
inline int digitalRead(int) { return 1; } // buttons idle (high)
void hostDelay(uint32_t ms);
inline void delay(unsigned long ms) { hostDelay(ms); }
inline void delayMicroseconds(unsigned int) {}
inline void yield() {}
uint32_t millis();
inline uint32_t micros() { return millis() * 1000; }
inline void *ps_malloc(size_t n) { return malloc(n); }
inline void *ps_calloc(size_t a, size_t b) { return calloc(a, b); }
inline bool psramFound() { return false; }
#include "WString.h"
#include "Print.h"
#include <vector>
#include <functional>
#include <ctime>
class Stream : public Print { public: virtual int available() = 0; virtual int read() = 0; virtual int peek() = 0; virtual void flush() {}
    void setTimeout(unsigned long) {} String readStringUntil(char t) { String s; int c; while ((c = read()) >= 0 && c != t) s += (char)c; return s; }
    size_t readBytes(char *b, size_t n) { return readBytes((uint8_t *)b, n); }
    size_t readBytes(uint8_t *b, size_t n) { size_t k = 0; int c; while (k < n && (c = read()) >= 0) b[k++] = (uint8_t)c; return k; } };
typedef int gpio_num_t;
class HardwareSerial : public Stream { public: void begin(unsigned long, int = 0, int = -1, int = -1) {} void end() {} size_t write(uint8_t c) override { return 1; } size_t write(const uint8_t *, size_t n) override { return n; }
    int available() override { return 0; } int read() override { return -1; } int peek() override { return -1; } operator bool() const { return false; } void setRxBufferSize(size_t) {} void setTxBufferSize(size_t) {} void setDebugOutput(bool) {} };
extern HardwareSerial Serial;
extern HardwareSerial Serial1;
#define SERIAL_8N1 0x800001c
struct EspClass { uint32_t getFreeHeap(); uint32_t getHeapSize(); uint32_t getMinFreeHeap(); uint32_t getMaxAllocHeap(); uint32_t getMaxAllocPsram() { return 0; } uint32_t getMinFreePsram() { return 0; } uint32_t getPsramSize() { return 0; } uint32_t getFreePsram() { return 0; }
    void restart(); uint32_t getFlashChipSize() { return 8u << 20; } const char *getSdkVersion() { return "v5.5.4"; } uint32_t getCpuFreqMHz() { return 240; } uint64_t getEfuseMac() { return 0x123456789ABCull; } const char *getChipModel() { return "ESP32-S3"; } uint8_t getChipRevision() { return 2; } uint32_t getSketchSize(); uint32_t getFreeSketchSpace(); };
extern EspClass ESP;
#define GPIO_NUM_NC (-1)
#define GPIO_NUM_MAX 49
#define GPIO_PIN_COUNT 49
typedef void *TaskHandle_t; typedef void *QueueHandle_t; typedef int BaseType_t; typedef unsigned UBaseType_t; typedef uint32_t TickType_t;
#define pdTRUE 1
#define pdFALSE 0
#define pdPASS 1
#define pdMS_TO_TICKS(x) (x)
#define portTICK_PERIOD_MS 1
#define IRAM_ATTR
#define RTC_NOINIT_ATTR
#define RTC_DATA_ATTR
#define F(s) (s)
#define log_i(...) do {} while (0)
#define log_e(...) do {} while (0)
#define log_w(...) do {} while (0)
#define log_d(...) do {} while (0)
#define log_v(...) do {} while (0)
#define ESP_OK 0
typedef int esp_err_t;
// FreeRTOS and port-register stand-ins used by Bruce's TFT_eSPI fork
typedef void *SemaphoreHandle_t;
#define portMAX_DELAY 0xFFFFFFFF
inline SemaphoreHandle_t xSemaphoreCreateRecursiveMutex() { return (void *)1; }
inline int xSemaphoreTakeRecursive(SemaphoreHandle_t, uint32_t) { return 1; }
inline int xSemaphoreGiveRecursive(SemaphoreHandle_t) { return 1; }
inline uint32_t digitalPinToBitMask(int p) { return 1u << (p & 31); }
inline volatile uint32_t *portOutputRegister(uint32_t) { static volatile uint32_t r; return &r; }
inline uint32_t digitalPinToPort(int) { return 0; }
inline long random(long a, long b) { return a + (b > a ? (long)(::rand() % (b - a)) : 0); }
inline long random(long b) { return b > 0 ? ::rand() % b : 0; }
inline char *ltoa(long v, char *s, int base) { if (base == 16) sprintf(s, "%lx", v); else sprintf(s, "%ld", v); return s; }
using std::min; using std::max;
#include "IPAddress.h"
#include "freertos/FreeRTOS.h"
inline bool psramInit() { return false; }
#include "esp_sleep.h"
inline long map(long x, long a, long b, long c, long d) { return (x - a) * (d - c) / (b - a) + c; }
#define SET_LOOP_TASK_STACK_SIZE(x) static_assert(true, "")
#include "esp_system.h"
