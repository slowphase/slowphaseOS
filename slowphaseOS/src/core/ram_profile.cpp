#include "ram_profile.h"

#if defined(ENABLE_RAM_LOGGING)

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

namespace {
constexpr size_t TRACE_CAPACITY = 16;
RamProfileSample trace[TRACE_CAPACITY] = {};
size_t traceNext = 0;
size_t traceCount = 0;
portMUX_TYPE traceMux = portMUX_INITIALIZER_UNLOCKED;
}

size_t ramProfileCount() {
    portENTER_CRITICAL(&traceMux);
    const size_t count = traceCount;
    portEXIT_CRITICAL(&traceMux);
    return count;
}

bool ramProfileRead(size_t age, RamProfileSample &sample) {
    portENTER_CRITICAL(&traceMux);
    const bool found = age < traceCount;
    if (found) sample = trace[(traceNext + TRACE_CAPACITY - 1 - age) % TRACE_CAPACITY];
    portEXIT_CRITICAL(&traceMux);
    return found;
}

void ramProfileLogStack(const char *stage) {
    // ESP-IDF returns bytes, unlike upstream FreeRTOS's word-based API.
    // NULL samples only the calling task; no external task handle can go stale.
    const uint32_t unused = static_cast<uint32_t>(uxTaskGetStackHighWaterMark(NULL));
    ramProfileLog(stage, unused);
}

void ramProfileLog(const char *stage, uint32_t stackUnusedBytes) {
    // Sample outside the trace lock: heap queries acquire allocator locks.
    constexpr uint32_t caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    const RamProfileSample sample = {
        stage, millis(), static_cast<uint32_t>(heap_caps_get_free_size(caps)),
        static_cast<uint32_t>(heap_caps_get_minimum_free_size(caps)),
        static_cast<uint32_t>(heap_caps_get_largest_free_block(caps)),
        static_cast<uint32_t>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA)),
        stackUnusedBytes
    };
    portENTER_CRITICAL(&traceMux);
    trace[traceNext] = sample;
    traceNext = (traceNext + 1) % TRACE_CAPACITY;
    if (traceCount < TRACE_CAPACITY) ++traceCount;
    portEXIT_CRITICAL(&traceMux);

    // Default (8-bit capable) heap as reported by the Arduino layer.
    uint32_t freeHeap = ESP.getFreeHeap();
    uint32_t minFreeEver = ESP.getMinFreeHeap();

    // INTERNAL DRAM is the metric that matters for Wi-Fi/BLE init on boards
    // without PSRAM: free total and, crucially, the LARGEST CONTIGUOUS block.
    uint32_t internalFree = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    uint32_t internalLargest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);

    // DMA-capable internal block (some Wi-Fi/BLE buffers require this).
    uint32_t dmaLargest = heap_caps_get_largest_free_block(MALLOC_CAP_DMA);

    uint32_t psramFree = ESP.getFreePsram();

    Serial.printf(
        "[RAMLOG] t=%6lums stage=%-20s | heap free=%7lu minEver=%7lu | internal free=%7lu "
        "largest=%7lu dma=%7lu | psram free=%8lu\n",
        static_cast<unsigned long>(millis()),
        stage,
        static_cast<unsigned long>(freeHeap),
        static_cast<unsigned long>(minFreeEver),
        static_cast<unsigned long>(internalFree),
        static_cast<unsigned long>(internalLargest),
        static_cast<unsigned long>(dmaLargest),
        static_cast<unsigned long>(psramFree)
    );
    if (stackUnusedBytes != UINT32_MAX) {
        Serial.printf("[STACKLOG] stage=%s unused_min_bytes=%lu\n", stage,
                      static_cast<unsigned long>(stackUnusedBytes));
    }
    Serial.flush();
}

#endif // ENABLE_RAM_LOGGING
