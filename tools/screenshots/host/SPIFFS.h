#pragma once
#include "FS.h"
namespace fs { class SPIFFSFS : public FS { public: bool begin(bool = false) { return false; } void end() {} }; }
extern fs::SPIFFSFS SPIFFS;
