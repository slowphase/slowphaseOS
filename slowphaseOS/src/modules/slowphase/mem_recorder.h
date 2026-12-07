#pragma once

#include <stddef.h>
#include <stdint.h>

// Lightweight per-app memory recorder (slowphaseOS v0.0.11).
// A 2-second esp_timer samples internal heap; no extra task or history buffer.
// Feature names must be string literals or other storage that lasts the whole boot.

struct MemFeatureStat {
    const char *name;
    uint32_t lowestFree;    // lowest of sampled free heap and heap minimum reached while open
    uint32_t smallestBlock; // smallest "largest free block" sampled while open
    uint32_t samples;
};

void memRecorderBegin();
void memRecorderSetFeature(const char *name);
size_t memRecorderCount();
bool memRecorderRead(size_t index, MemFeatureStat &out);
// Writes /slowphase/memory.csv to the SD card. Call from the UI task only.
bool memRecorderWriteCsv();
