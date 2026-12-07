#pragma once
#include "fake_env.h"
inline uint32_t testStackUnused = 2048;
inline uint32_t uxTaskGetStackHighWaterMark(void* task) {
    assert(task == nullptr);
    return testStackUnused;
}
