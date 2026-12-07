#ifndef __RAM_PROFILE_H__
#define __RAM_PROFILE_H__

#include <stddef.h>
#include <stdint.h>

// Stage names must be string literals or other storage that lasts for the boot.
struct RamProfileSample {
    const char *stage;
    uint32_t elapsedMs;
    uint32_t freeBytes;
    uint32_t minimumBytes;
    uint32_t largestBlock;
    uint32_t largestDma;
    // UINT32_MAX means this is an ordinary heap-only sample.
    uint32_t stackUnusedBytes = UINT32_MAX;
};

#if defined(ENABLE_RAM_LOGGING)

// Logs, over Serial, the current heap/PSRAM state and elapsed time for a named
// boot stage. Focus is on INTERNAL DRAM (free + largest contiguous block),
// which is what Wi-Fi/BLE need and what gets exhausted on non-PSRAM boards.
void ramProfileLog(const char *stage, uint32_t stackUnusedBytes = UINT32_MAX);
void ramProfileLogStack(const char *stage);
size_t ramProfileCount();
// age 0 is newest. Copies a snapshot while holding the trace lock briefly.
bool ramProfileRead(size_t age, RamProfileSample &sample);

#define RAM_LOG(stage) ramProfileLog(stage)
#define RAM_STACK_LOG(stage) ramProfileLogStack(stage)

#else

#define RAM_LOG(stage) ((void)0)
#define RAM_STACK_LOG(stage) ((void)0)
inline size_t ramProfileCount() { return 0; }
inline bool ramProfileRead(size_t, RamProfileSample &) { return false; }

#endif // ENABLE_RAM_LOGGING

#endif // __RAM_PROFILE_H__
