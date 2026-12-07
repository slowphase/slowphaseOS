// VITALS (formerly Diagnostics): live RAM, the running app slot, the RAM trace and memory by app.
// slowphaseUI layout (UI-2). Values are rewritten in fixed-width opaque fields, so the timed
// refresh never clears the screen; only entry, page changes and exit do.
#include "diagnostics.h"

#include "core/display.h"
#include "core/powerSave.h"
#include "core/ram_profile.h"
#include "mem_recorder.h"
#include "sdr_session.h"
#include "slowphase_ui.h"
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <esp_image_format.h>
#include <esp_ota_ops.h>
#include <stdio.h>
#include <string.h>

namespace {
constexpr uint32_t INTERNAL_HEAP = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
constexpr int PAGES = 4;
constexpr int VALUE_X = 232, VALUE_CHARS = 12;
constexpr int KV_Y[5] = {63, 74, 85, 96, 107}; // v0.0.26: fifth row, Radio mode
constexpr int WARN_Y = 117;
constexpr int TRACE_KV_Y[4] = {48, 60, 72, 84};
constexpr int APP_ROWS = 7, APP_Y = 28, APP_PITCH = 13;
constexpr int BIG_X = 10, BIG_Y = 31, BIG_CHARS = 7;

struct AppSpace {
    uint32_t address = 0;
    uint32_t capacity = 0;
    uint32_t imageBytes = 0;
    bool imageKnown = false;
    char label[17] = {};
};

AppSpace runningAppSpace() {
    AppSpace space;
    const esp_partition_t *running = esp_ota_get_running_partition();
    if (!running) return space;

    space.address = running->address;
    space.capacity = running->size;
    snprintf(space.label, sizeof(space.label), "%s", running->label);
    const esp_partition_pos_t position = {.offset = running->address, .size = running->size};
    esp_image_metadata_t metadata = {};
    if (esp_image_get_metadata(&position, &metadata) == ESP_OK && metadata.image_len > 0 &&
        metadata.image_len <= space.capacity) {
        space.imageBytes = metadata.image_len;
        space.imageKnown = true;
    }
    return space;
}

struct ValueCache {
    uint32_t values[4] = {};
    bool valuesValid = false;
    bool wifiValid = false;
    bool wifiConnected = false;
    bool lowValid = false;
    bool low = false;
    uint32_t traceMs = 0;
    const char *traceStage = nullptr;
    size_t traceCount = 0;
    size_t traceAge = SIZE_MAX;
    bool traceStack = false;
};

void number(uint32_t v, char *out, size_t n) { spui::thousands(v, out, n); }

// A right-aligned value in its fixed field; returns true if it was rewritten.
bool updateValue(int y, uint32_t value, uint32_t &previous, bool valid, uint16_t colour = spui::TEXT,
                 uint16_t back = 0) {
    if (valid && value == previous) return false;
    char buf[16];
    number(value, buf, sizeof(buf));
    spui::field(VALUE_X, y, VALUE_CHARS, buf, colour, back ? back : spui::bg());
    previous = value;
    return true;
}

void mbText(uint32_t bytes, char *out, size_t n) {
    snprintf(out, n, "%lu.%02lu", (unsigned long)(bytes / 1048576), (unsigned long)(bytes % 1048576 * 100 / 1048576));
}

void drawFrame(uint8_t page, const AppSpace &space) {
    // Only entry/page changes clear the display (spui::frame), never the timed refresh.
    spui::frame("VITALS");
    if (page == 0) {
        spui::status("RAM", spui::MUTED, spui::DOT, spui::SUCCESS);
        spui::card(4, 17, 232, 42);
        spui::label(10, 21, "FREE NOW", spui::SURFACE);
        spui::text(BIG_X + BIG_CHARS * 18 + 4, 47, "bytes", spui::secondary(), spui::SURFACE);
        char total[24], buf[16];
        number((uint32_t)heap_caps_get_total_size(INTERNAL_HEAP), buf, sizeof(buf));
        snprintf(total, sizeof(total), "of %s", buf);
        spui::textRight(230, 21, total, spui::MUTED, spui::SURFACE);
        spui::label(8, KV_Y[0], "Low since boot", spui::bg());
        spui::label(8, KV_Y[1], "Largest block", spui::bg());
        spui::label(8, KV_Y[2], "Largest DMA", spui::bg());
        spui::label(8, KV_Y[3], "Wi-Fi", spui::bg());
        // Fixed for the whole boot, so drawn once: which way the SDR bank was handled
        spui::label(8, KV_Y[4], "Radio mode", spui::bg());
        const char *mode = slowphaseRadioMode();
        const uint16_t modeColour = !strcmp(mode, "normal") ? spui::TEXT
                                    : !strcmp(mode, "bank failed") ? spui::WARNING : spui::primary();
        spui::field(VALUE_X, KV_Y[4], VALUE_CHARS, mode, modeColour, spui::bg());
        spui::footer(",/ page  ` back");
    } else if (page == 1) {
        spui::status("APP SLOT");
        spui::card(4, 17, 232, 42);
        spui::label(10, 21, "SLOT USED", spui::SURFACE);
        char buf[24], a[12], b[12];
        if (space.imageKnown && space.capacity) {
            const uint32_t pct = (uint32_t)((uint64_t)space.imageBytes * 100 / space.capacity);
            snprintf(buf, sizeof(buf), "%lu%%", (unsigned long)pct);
            spui::text(10, 31, buf, spui::TEXT, spui::SURFACE, 3);
            mbText(space.imageBytes, a, sizeof(a));
            mbText(space.capacity, b, sizeof(b));
            snprintf(buf, sizeof(buf), "%s / %s MB", a, b);
            spui::textRight(230, 21, buf, spui::MUTED, spui::SURFACE);
            spui::bar(82, 44, 148, 6, space.imageBytes, space.capacity, spui::primary());
        } else {
            spui::text(10, 36, "App size unavailable", spui::WARNING, spui::SURFACE);
        }
        uint32_t ignore = 0;
        spui::label(8, KV_Y[0], "Slot capacity", spui::bg());
        updateValue(KV_Y[0], space.capacity, ignore, false);
        if (space.imageKnown) {
            spui::label(8, KV_Y[1], "App image", spui::bg());
            updateValue(KV_Y[1], space.imageBytes, ignore, false);
            spui::label(8, KV_Y[2], "Slot spare", spui::bg());
            updateValue(KV_Y[2], space.capacity - space.imageBytes, ignore, false, spui::SUCCESS);
        }
        spui::label(8, KV_Y[3], "Slot", spui::bg());
        snprintf(buf, sizeof(buf), "%s @ 0x%lX", space.label[0] ? space.label : "app", (unsigned long)space.address);
        spui::textRight(VALUE_X, KV_Y[3], buf, spui::TEXT, spui::bg());
        spui::footer(",/ page  ` back");
    } else if (page == 2) {
        spui::status("TRACE");
        spui::card(4, 17, 232, 24);
        spui::label(8, TRACE_KV_Y[0], "Free at stage", spui::bg());
        spui::label(8, TRACE_KV_Y[2], "Largest block", spui::bg());
        spui::label(8, TRACE_KV_Y[3], "Largest DMA", spui::bg());
        spui::footer(";. sample  ,/ page  ` back");
    } else {
        spui::label(8, 17, "APP", spui::bg());
        spui::textRight(170, 17, "LOWEST", spui::MUTED, spui::bg());
        spui::textRight(226, 17, "BLOCK", spui::MUTED, spui::bg());
        spui::footer(";. scroll  ,/ page  ` back");
    }
    spui::pageDots(PAGES, page);
}

void refreshApps(size_t first) {
    const size_t count = memRecorderCount();
    for (int row = 0; row < APP_ROWS; ++row) {
        const int y = APP_Y + APP_PITCH * row;
        MemFeatureStat s = {};
        char name[16], lo[12], bl[12];
        if (memRecorderRead(first + row, s) && s.samples > 0) {
            snprintf(name, sizeof(name), "%-13.13s", s.name);
            number(s.lowestFree, lo, sizeof(lo));
            number(s.smallestBlock, bl, sizeof(bl));
            spui::text(8, y, name, spui::secondary(), spui::bg());
            spui::field(170, y, 9, lo, spui::TEXT, spui::bg());
            spui::field(226, y, 8, bl, s.smallestBlock < spui::LOW_BLOCK ? spui::WARNING : spui::TEXT, spui::bg());
        } else {
            // Fixed widths with opaque text overwrite old values without clearing.
            snprintf(name, sizeof(name), "%-13.13s", first + row < count ? "(no sample)" : "");
            spui::text(8, y, name, spui::MUTED, spui::bg());
            spui::field(170, y, 9, "", spui::TEXT, spui::bg());
            spui::field(226, y, 8, "", spui::TEXT, spui::bg());
        }
    }
    spui::scrollbar(234, APP_Y - 2, APP_ROWS * APP_PITCH, (int)first, APP_ROWS, (int)count);
}

void drawTraceGraph(size_t age, size_t count) {
    const int gx = 8, gy = 96, gw = 224, gh = 26;
    tft.fillRect(gx, gy, gw, gh, spui::bg());
    tft.drawRect(gx, gy, gw, gh, spui::DIVIDER);
    if (count < 2) return;
    uint32_t lo = UINT32_MAX, hi = 0;
    RamProfileSample s = {};
    for (size_t i = 0; i < count; ++i)
        if (ramProfileRead(i, s)) { if (s.freeBytes < lo) lo = s.freeBytes; if (s.freeBytes > hi) hi = s.freeBytes; }
    if (hi == lo) hi = lo + 1;
    int px = 0, py = 0;
    for (size_t k = 0; k < count; ++k) { // oldest on the left
        const size_t i = count - 1 - k;
        if (!ramProfileRead(i, s)) continue;
        const int x = gx + 2 + (int)(k * (gw - 5) / (count - 1));
        const int y = gy + gh - 3 - (int)((uint64_t)(s.freeBytes - lo) * (gh - 6) / (hi - lo));
        if (k) tft.drawLine(px, py, x, y, i >= age ? spui::primary() : spui::primaryDim());
        if (i == age) tft.drawFastVLine(x, gy + 1, gh - 2, spui::secondary());
        px = x;
        py = y;
    }
}

void refreshValues(uint8_t page, size_t age, ValueCache &cache) {
    if (page == 3) {
        refreshApps(age);
        return;
    }
    if (page == 1) return; // static
    if (page == 0) {
        // Sample before printing. Rendering adds no history buffer or task.
        const uint32_t values[] = {
            static_cast<uint32_t>(heap_caps_get_free_size(INTERNAL_HEAP)),
            static_cast<uint32_t>(heap_caps_get_minimum_free_size(INTERNAL_HEAP)),
            static_cast<uint32_t>(heap_caps_get_largest_free_block(INTERNAL_HEAP)),
            static_cast<uint32_t>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA))
        };
        if (!cache.valuesValid || values[0] != cache.values[0]) {
            char buf[16], big[12];
            number(values[0], buf, sizeof(buf));
            snprintf(big, sizeof(big), "%-7.7s", buf);
            spui::text(BIG_X, BIG_Y, big, spui::TEXT, spui::SURFACE, 3);
            spui::bar(176, 49, 54, 4, values[0], (uint32_t)heap_caps_get_total_size(INTERNAL_HEAP), spui::primary());
            cache.values[0] = values[0];
        }
        const bool low = values[2] < spui::LOW_BLOCK;
        updateValue(KV_Y[0], values[1], cache.values[1], cache.valuesValid);
        updateValue(KV_Y[1], values[2], cache.values[2], cache.valuesValid && cache.lowValid && low == cache.low,
                    low ? spui::WARNING : spui::TEXT);
        updateValue(KV_Y[2], values[3], cache.values[3], cache.valuesValid);
        if (!cache.lowValid || low != cache.low) {
            spui::text(8, WARN_Y, low ? "Block under 20K: large apps may fail" : "                                    ",
                       spui::WARNING, spui::bg());
            cache.low = low;
            cache.lowValid = true;
        }
        cache.valuesValid = true;
        const bool connected = WiFi.isConnected();
        if (!cache.wifiValid || connected != cache.wifiConnected) {
            spui::field(VALUE_X, KV_Y[3], VALUE_CHARS, connected ? "connected" : "offline",
                        connected ? spui::SUCCESS : spui::MUTED, spui::bg());
            cache.wifiConnected = connected;
            cache.wifiValid = true;
        }
        return;
    }
    // page 2: one trace sample at a time
    const size_t count = ramProfileCount();
    RamProfileSample sample = {};
    if (!ramProfileRead(age, sample)) {
        if (!cache.valuesValid) spui::text(10, 21, "No trace samples yet", spui::MUTED, spui::SURFACE);
        cache.valuesValid = true;
        return;
    }
    const bool newSample = !cache.valuesValid || cache.traceMs != sample.elapsedMs ||
                           cache.traceStage != sample.stage || cache.traceCount != count;
    if (newSample) {
        char title[24], line[40];
        snprintf(title, sizeof(title), "TRACE %u/%u", static_cast<unsigned>(age + 1), static_cast<unsigned>(count));
        spui::status(title);
        snprintf(line, sizeof(line), "%-36.36s", sample.stage);
        spui::text(10, 21, line, spui::TEXT, spui::SURFACE);
        char ms[16];
        number(sample.elapsedMs, ms, sizeof(ms));
        snprintf(line, sizeof(line), "at %s ms after start", ms);
        char padded[40];
        snprintf(padded, sizeof(padded), "%-36.36s", line);
        spui::text(10, 31, padded, spui::MUTED, spui::SURFACE);
        cache.traceMs = sample.elapsedMs;
        cache.traceStage = sample.stage;
        cache.traceCount = count;
    }
    updateValue(TRACE_KV_Y[0], sample.freeBytes, cache.values[0], cache.valuesValid);
    const bool stackSample = sample.stackUnusedBytes != UINT32_MAX;
    if (!cache.valuesValid || stackSample != cache.traceStack) {
        char lab[20];
        snprintf(lab, sizeof(lab), "%-18s", stackSample ? "Stack unused min" : "Low at stage");
        spui::label(8, TRACE_KV_Y[1], lab, spui::bg());
    }
    const bool sameKind = cache.valuesValid && stackSample == cache.traceStack;
    updateValue(TRACE_KV_Y[1], stackSample ? sample.stackUnusedBytes : sample.minimumBytes, cache.values[1], sameKind);
    cache.traceStack = stackSample;
    const bool low = sample.largestBlock < spui::LOW_BLOCK;
    updateValue(TRACE_KV_Y[2], sample.largestBlock, cache.values[2], cache.valuesValid && !newSample,
                low ? spui::WARNING : spui::TEXT);
    updateValue(TRACE_KV_Y[3], sample.largestDma, cache.values[3], cache.valuesValid);
    if (newSample || cache.traceAge != age) drawTraceGraph(age, count);
    cache.traceAge = age;
    cache.valuesValid = true;
}
} // namespace

void showSlowphaseDiagnostics() {
    RAM_LOG("diagnostics enter");
    const AppSpace space = runningAppSpace();
    RAM_LOG("diagnostics metadata");
    uint8_t page = 0;
    size_t traceAge = 0;
    ValueCache cache;
    bool redraw = true;
    bool refresh = true;
    uint32_t lastDraw = 0;
    while (!returnToMenu) {
        const spui::Act act = spui::pagedAction(spui::readKeys());
        if (act == spui::Act::Back) break;
        if (act == spui::Act::Select || act == spui::Act::PageNext || act == spui::Act::PagePrev) {
            page = act == spui::Act::PagePrev ? (page + PAGES - 1) % PAGES : (page + 1) % PAGES;
            traceAge = 0;
            redraw = true;
        }
        if (page == 3 && !redraw) {
            const size_t count = memRecorderCount();
            if (act == spui::Act::Up && traceAge > 0) { --traceAge; refresh = true; }
            else if (act == spui::Act::Down && traceAge + APP_ROWS < count) { ++traceAge; refresh = true; }
        }
        if (page == 2 && !redraw) {
            if (act == spui::Act::Up && traceAge + 1 < ramProfileCount()) { ++traceAge; refresh = true; }
            else if (act == spui::Act::Down && traceAge > 0) { --traceAge; refresh = true; }
            if (refresh) cache.valuesValid = false;
        }
        const uint32_t now = millis();
        if (redraw || refresh || now - lastDraw >= 1000) {
            if (redraw) {
                drawFrame(page, space);
                cache = {};
                if (page == 3) {
                    // Saved once on entry, from the UI task; the recorder itself never touches SD.
                    const bool saved = memRecorderWriteCsv();
                    spui::status(saved ? "BY APP  CSV saved" : "BY APP  SD not saved", saved ? spui::SUCCESS : spui::WARNING);
                }
            }
            refreshValues(page, traceAge, cache);
            lastDraw = now;
            redraw = false;
            refresh = false;
        }
        checkPowerSaveTime();
        vTaskDelay(20 / portTICK_PERIOD_MS);
    }
    resetTftDisplay();
}
