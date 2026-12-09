#pragma once
#include "FS.h"
namespace fs { class LittleFSFS : public FS { public:
    bool begin(bool = false, const char * = "/littlefs", uint8_t = 10, const char * = "spiffs") { return mounted; }
    void end() {} bool format() { return true; } size_t totalBytes() { return 458752; } size_t usedBytes() { return 36864; } }; }
extern fs::LittleFSFS LittleFS;
