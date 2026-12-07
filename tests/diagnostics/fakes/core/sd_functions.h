#pragma once
#include "fake_env.h"
inline bool testSdCardOk = true;
inline bool setupSdCard(uint8_t = 3) { return testSdCardOk; }
