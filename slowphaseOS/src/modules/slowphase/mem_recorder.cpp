#include "mem_recorder.h"

#include "core/sd_functions.h"
#include <Arduino.h>
#include <SD.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <string.h>

namespace {
constexpr uint32_t CAPS = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
constexpr uint64_t PERIOD_US = 2000000ULL;
constexpr size_t MAX_FEATURES = 24;

MemFeatureStat stats[MAX_FEATURES] = {};
size_t statCount = 0;
int current = -1;
uint32_t lastGlobalMinimum = UINT32_MAX;
esp_timer_handle_t timer = nullptr;
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

// Caller holds mux. Returns slot index, or -1 when the table is full.
int slotFor(const char *name) {
    for (size_t i = 0; i < statCount; ++i)
        if (stats[i].name == name || strcmp(stats[i].name, name) == 0) return static_cast<int>(i);
    if (statCount >= MAX_FEATURES) return -1;
    stats[statCount] = {name, UINT32_MAX, UINT32_MAX, 0};
    return static_cast<int>(statCount++);
}

// Samples outside the lock (heap queries take allocator locks), then records.
void sampleNow(bool printLine) {
    const uint32_t freeBytes = static_cast<uint32_t>(heap_caps_get_free_size(CAPS));
    const uint32_t minimum = static_cast<uint32_t>(heap_caps_get_minimum_free_size(CAPS));
    const uint32_t largest = static_cast<uint32_t>(heap_caps_get_largest_free_block(CAPS));
    const char *name = "?";
    portENTER_CRITICAL(&mux);
    if (current >= 0) {
        MemFeatureStat &s = stats[current];
        name = s.name;
        uint32_t low = freeBytes;
        // A new all-time minimum since the last sample happened while this app was open.
        if (minimum < lastGlobalMinimum && minimum < low) low = minimum;
        if (low < s.lowestFree) s.lowestFree = low;
        if (largest < s.smallestBlock) s.smallestBlock = largest;
        ++s.samples;
    }
    lastGlobalMinimum = minimum;
    portEXIT_CRITICAL(&mux);

    // Only when a USB serial host is attached, so an unplugged device never waits.
    if (printLine && Serial) {
        char line[112];
        const int n = snprintf(line, sizeof(line), "[MEMREC] t=%lus app=%s free=%lu low=%lu block=%lu\n",
                               static_cast<unsigned long>(millis() / 1000), name,
                               static_cast<unsigned long>(freeBytes), static_cast<unsigned long>(minimum),
                               static_cast<unsigned long>(largest));
        if (n > 0) Serial.write(reinterpret_cast<const uint8_t *>(line), static_cast<size_t>(n) < sizeof(line) ? n : sizeof(line) - 1);
    }
}

void onTimer(void *) { sampleNow(true); }
} // namespace

void memRecorderBegin() {
    if (timer) return;
    memRecorderSetFeature("Boot");
    const esp_timer_create_args_t args = {
        .callback = &onTimer,
        .arg = nullptr,
        .dispatch_method = ESP_TIMER_TASK,
        .name = "memrec",
        .skip_unhandled_events = true,
    };
    if (esp_timer_create(&args, &timer) == ESP_OK) esp_timer_start_periodic(timer, PERIOD_US);
    else timer = nullptr;
}

void memRecorderSetFeature(const char *name) {
    if (!name) return;
    // Close out the previous app with a final sample so short visits still count.
    sampleNow(false);
    portENTER_CRITICAL(&mux);
    current = slotFor(name);
    portEXIT_CRITICAL(&mux);
    sampleNow(false);
}

size_t memRecorderCount() {
    portENTER_CRITICAL(&mux);
    const size_t n = statCount;
    portEXIT_CRITICAL(&mux);
    return n;
}

bool memRecorderRead(size_t index, MemFeatureStat &out) {
    portENTER_CRITICAL(&mux);
    const bool ok = index < statCount;
    if (ok) out = stats[index];
    portEXIT_CRITICAL(&mux);
    return ok;
}

bool memRecorderWriteCsv() {
    if (!setupSdCard()) return false;
    if (!SD.exists("/slowphase")) SD.mkdir("/slowphase");
    File f = SD.open("/slowphase/memory.csv", FILE_WRITE);
    if (!f) return false;
    f.printf("uptime_s,%lu\n", static_cast<unsigned long>(millis() / 1000));
    f.print("app,lowest_free_bytes,smallest_block_bytes,samples\n");
    const size_t n = memRecorderCount();
    for (size_t i = 0; i < n; ++i) {
        MemFeatureStat s = {};
        if (!memRecorderRead(i, s) || s.samples == 0) continue;
        f.printf("%s,%lu,%lu,%lu\n", s.name, static_cast<unsigned long>(s.lowestFree),
                 static_cast<unsigned long>(s.smallestBlock), static_cast<unsigned long>(s.samples));
    }
    f.close();
    return true;
}
