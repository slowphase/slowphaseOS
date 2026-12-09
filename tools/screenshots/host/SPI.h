#pragma once
#include <cstdint>
// Host SPI: every byte goes to the emulated ST7789 panel (st7789_emu.cpp).
void st7789Byte(uint8_t b);
struct SPISettings { SPISettings(uint32_t = 0, int = 0, int = 0) {} };
class SPIClass {
public:
    SPIClass(int = 0) {}
    void begin(int = -1, int = -1, int = -1, int = -1) {}
    void end() {}
    void beginTransaction(SPISettings) {}
    void endTransaction() {}
    void setFrequency(uint32_t) {}
    void setHwCs(bool) {}
    uint8_t transfer(uint8_t b) { st7789Byte(b); return 0; }
    uint16_t transfer16(uint16_t w) { st7789Byte(w >> 8); st7789Byte(w & 0xFF); return 0; }
    void transfer(void *buf, uint32_t n) { auto p = (uint8_t *)buf; while (n--) st7789Byte(*p++); }
    void writeBytes(const uint8_t *p, uint32_t n) { while (n--) st7789Byte(*p++); }
    void writePixels(const void *p, uint32_t n) { writeBytes((const uint8_t *)p, n); }
};
extern SPIClass SPI;
#define HSPI 1
#define VSPI 2
#define FSPI 0
