#pragma once
#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

constexpr uint32_t MALLOC_CAP_INTERNAL = 1, MALLOC_CAP_8BIT = 2, MALLOC_CAP_DMA = 4;
inline uint32_t testFree = 69260, testLow = 68808, testLargest = 31732, testDma = 31732;
inline uint32_t testMillis = 0;
inline size_t heap_caps_get_free_size(uint32_t) { return testFree; }
inline size_t heap_caps_get_minimum_free_size(uint32_t) { return testLow; }
inline uint32_t testTotal = 327680;
inline size_t heap_caps_get_total_size(uint32_t) { return testTotal; }
inline size_t heap_caps_get_largest_free_block(uint32_t caps) {
    return caps & MALLOC_CAP_DMA ? testDma : testLargest;
}
inline uint32_t millis() { return testMillis; }
using portMUX_TYPE = int;
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(x) ((void)(x))
#define portEXIT_CRITICAL(x) ((void)(x))
constexpr int portTICK_PERIOD_MS = 1;
inline std::function<void()> testOnDelay;
inline void vTaskDelay(int ticks) { testMillis += ticks; if (testOnDelay) testOnDelay(); }
inline void checkPowerSaveTime() {}
inline bool returnToMenu = false, EscPress = false, SelPress = false;
inline bool PrevPress = false, NextPress = false, UpPress = false, DownPress = false;
inline bool PrevPagePress = false, NextPagePress = false;
inline bool check(bool &flag) { const bool value = flag; flag = false; return value; }
struct { uint16_t priColor = 1, secColor = 2, bgColor = 0; bool slowphaseUi = true; } inline bruceConfig;
inline int tftWidth = 240, tftHeight = 135;
struct Write { int x, y; std::string text; uint16_t fg = 0; int size = 1; };
#ifndef PROGMEM
#define PROGMEM
#endif
#define font fake_glcd_font
#include "../../../slowphaseOS/lib/TFT_eSPI/Fonts/glcdfont.c"
#undef font
inline uint16_t fb[135][240];
inline void fbPixel(int x, int y, uint16_t c) { if (x >= 0 && y >= 0 && x < 240 && y < 135) fb[y][x] = c; }
inline void fbFill(int x, int y, int w, int h, uint16_t c) { for (int j = y; j < y + h; ++j) for (int i = x; i < x + w; ++i) fbPixel(i, j, c); }
inline bool fbRound(int i, int j, int x, int y, int w, int h, int r) {
    const int cx = i < x + r ? x + r : i > x + w - 1 - r ? x + w - 1 - r : i, cy = j < y + r ? y + r : j > y + h - 1 - r ? y + h - 1 - r : j;
    return (i - cx) * (i - cx) + (j - cy) * (j - cy) <= r * r;
}
struct FakeDisplay {
    int x = 0, y = 0, clears = 0, size = 1, shapes = 0;
    uint16_t fg = 0, tbg = 0;
    std::vector<Write> writes;
    void setCursor(int px, int py) { x = px; y = py; }
    void setTextSize(int s) { size = s; }
    void setTextColor(uint16_t f, uint16_t b = 0) { fg = f; tbg = b; }
    void print(const char *text) {
        writes.push_back({x, y, text, fg, size});
        for (const char *p = text; *p; ++p, x += 6 * size) {
            fbFill(x, y, 6 * size, 8 * size, tbg);
            for (int col = 0; col < 5; ++col) {
                const uint8_t line = fake_glcd_font[(uint8_t)*p * 5 + col];
                for (int row = 0; row < 8; ++row) if (line & (1 << row)) fbFill(x + col * size, y + row * size, size, size, fg);
            }
        }
    }
    // A full-screen fill is a clear; other shapes are only counted and bounds-checked.
    void shape(int px, int py, int w, int h) { assert(px >= 0 && py >= 0 && px + w <= 240 && py + h <= 135); ++shapes; }
    void fillRect(int px, int py, int w, int h, uint16_t c) { if (px == 0 && py == 0 && w == 240 && h == 135) ++clears; else shape(px, py, w, h); fbFill(px, py, w, h, c); }
    void drawRect(int px, int py, int w, int h, uint16_t c) { shape(px, py, w, h); fbFill(px, py, w, 1, c); fbFill(px, py + h - 1, w, 1, c); fbFill(px, py, 1, h, c); fbFill(px + w - 1, py, 1, h, c); }
    void fillRoundRect(int px, int py, int w, int h, int r, uint16_t c) { shape(px, py, w, h); for (int j = py; j < py + h; ++j) for (int i = px; i < px + w; ++i) if (fbRound(i, j, px, py, w, h, r)) fbPixel(i, j, c); }
    void drawRoundRect(int px, int py, int w, int h, int r, uint16_t c) { shape(px, py, w, h); for (int j = py; j < py + h; ++j) for (int i = px; i < px + w; ++i) if (fbRound(i, j, px, py, w, h, r) && !fbRound(i, j, px + 1, py + 1, w - 2, h - 2, r > 0 ? r - 1 : 0)) fbPixel(i, j, c); }
    void fillCircle(int px, int py, int r, uint16_t c) { shape(px - r, py - r, 2 * r + 1, 2 * r + 1); for (int j = -r; j <= r; ++j) for (int i = -r; i <= r; ++i) if (i * i + j * j <= r * r + r) fbPixel(px + i, py + j, c); }
    void drawCircle(int px, int py, int r, uint16_t c) { shape(px - r, py - r, 2 * r + 1, 2 * r + 1); for (int j = -r; j <= r; ++j) for (int i = -r; i <= r; ++i) { const int d = i * i + j * j; if (d <= r * r + r && d >= (r - 1) * (r - 1) + r - 1) fbPixel(px + i, py + j, c); } }
    void drawLine(int x0, int y0, int x1, int y1, uint16_t c) {
        shape(x0 < x1 ? x0 : x1, y0 < y1 ? y0 : y1, abs(x1 - x0) + 1, abs(y1 - y0) + 1);
        int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1, e = dx + dy;
        for (;;) { fbPixel(x0, y0, c); if (x0 == x1 && y0 == y1) break; const int e2 = 2 * e; if (e2 >= dy) { e += dy; x0 += sx; } if (e2 <= dx) { e += dx; y0 += sy; } }
    }
    void drawFastVLine(int px, int py, int h, uint16_t c) { shape(px, py, 1, h); fbFill(px, py, 1, h, c); }
    void drawXBitmap(int px, int py, const uint8_t *bm, int w, int h, uint16_t c) {
        shape(px, py, w, h);
        const int bw = (w + 7) / 8;
        for (int j = 0; j < h; ++j) for (int i = 0; i < w; ++i) if (bm[j * bw + i / 8] & (1 << (i & 7))) fbPixel(px + i, py + j, c);
    }
    void printf(const char *format, ...) {
        char buffer[256]; va_list args; va_start(args, format);
        vsnprintf(buffer, sizeof(buffer), format, args); va_end(args); print(buffer);
    }
    void drawFastHLine(int px, int py, int w, uint16_t c) { fbFill(px, py, w, 1, c); }
} inline tft;
inline void resetTftDisplay(int x = 0, int y = 0, uint16_t = 1, int = 2) {
    ++tft.clears; tft.setCursor(x, y);
}
struct { bool connected = false; bool isConnected() { return connected; } } inline WiFi;
struct {
    uint32_t getFreeHeap() { return testFree; }
    uint32_t getMinFreeHeap() { return testLow; }
    uint32_t getFreePsram() { return 0; }
} inline ESP;
inline bool testSerialConnected = false;
inline std::string testSerialOut;
struct FakeSerial {
    void printf(const char *, ...) {}
    void flush() {}
    explicit operator bool() const { return testSerialConnected; }
    size_t write(const uint8_t *b, size_t n) { testSerialOut.append(reinterpret_cast<const char *>(b), n); return n; }
};
inline FakeSerial Serial;
constexpr int ESP_OK = 0;
struct esp_partition_t { uint32_t address, size; char label[17]; };
struct esp_partition_pos_t { uint32_t offset, size; };
struct esp_image_metadata_t { uint32_t image_len; };
inline esp_partition_t testPartition{0x1e0000, 0x450000, "slowph"};
inline bool testHasPartition = true;
inline int testMetadataResult = ESP_OK;
inline uint32_t testImageBytes = 4502544;
inline const esp_partition_t *esp_ota_get_running_partition() {
    return testHasPartition ? &testPartition : nullptr;
}
inline int esp_image_get_metadata(const esp_partition_pos_t *position, esp_image_metadata_t *metadata) {
    assert(position->offset == testPartition.address && position->size == testPartition.size);
    metadata->image_len = testImageBytes;
    return testMetadataResult;
}
