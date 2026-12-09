#pragma once
#include "FS.h"
#include "SPI.h"
enum sdcard_type_t { CARD_NONE, CARD_MMC, CARD_SD, CARD_SDHC, CARD_UNKNOWN };
namespace fs { class SDFS : public FS { public:
    bool begin(uint8_t = 0, SPIClass & = SPI, uint32_t = 0, const char * = "/sd", uint8_t = 5, bool = false) { return mounted; }
    void end() {} sdcard_type_t cardType() { return mounted ? CARD_SDHC : CARD_NONE; }
    uint64_t cardSize() { return 32ull << 30; } uint64_t totalBytes() { return 31ull << 30; } uint64_t usedBytes() { return 4ull << 30; } }; }
extern fs::SDFS SD;
