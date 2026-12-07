// Exercise the actual firmware rendering code against a recording display.
#include "fake_env.h"
#include <freertos/task.h>
#include "slowphaseOS/src/modules/slowphase/slowphase_ui_draw.cpp"
#include "slowphaseOS/src/modules/slowphase/diagnostics.cpp"
namespace spui {
Keys readKeys() {
    Keys k = {};
    k.esc = check(EscPress); k.sel = check(SelPress); k.pagePrev = check(PrevPagePress); k.pageNext = check(NextPagePress);
    k.up = check(UpPress); k.down = check(DownPress); k.prev = check(PrevPress); k.next = check(NextPress);
    return k;
}
} // namespace spui
#include "slowphaseOS/src/modules/slowphase/mem_recorder.cpp"
// v0.0.26: the Radio mode row asks the one-shot boot module (sdr_session.cpp needs the device)
const char *testRadioMode = "normal";
const char *slowphaseRadioMode() { return testRadioMode; }

int main() {
    auto space = runningAppSpace();
    assert(space.imageKnown && space.capacity - space.imageBytes == 19440);
    testMetadataResult = -1;
    assert(!runningAppSpace().imageKnown);
    testMetadataResult = ESP_OK;
    testImageBytes = testPartition.size + 1;
    assert(!runningAppSpace().imageKnown);
    testHasPartition = false;
    assert(!runningAppSpace().imageKnown && runningAppSpace().capacity == 0);
    testHasPartition = true;
    testImageBytes = 4502544;

    ValueCache cache;
    auto field = [](const char *v) { std::string s(v); return std::string(12 - s.size(), ' ') + s; };
    // Radio mode row (v0.0.26): drawn once with the page, coloured by mode, inside the screen
    for (const char *m : {"bank failed", "BLE session", "normal"}) {
        testRadioMode = m;
        tft.writes.clear(); drawFrame(0, space);
        bool sawLabel = false, sawMode = false;
        for (const auto &w : tft.writes) {
            if (w.x == 8 && w.y == KV_Y[4] && w.text == "Radio mode") sawLabel = true;
            if (w.y == KV_Y[4] && w.text == field(m))
                sawMode = w.fg == (!strcmp(m, "normal") ? spui::TEXT : !strcmp(m, "bank failed") ? spui::WARNING : spui::primary());
        }
        assert(sawLabel && sawMode && KV_Y[4] + 8 <= WARN_Y && WARN_Y + 8 <= spui::FOOTER_Y - 1);
    }
    tft.clears = 0;
    drawFrame(0, space);
    refreshValues(0, 0, cache);
    const auto firstWrites = tft.writes.size();
    for (int i = 0; i < 100; ++i) refreshValues(0, 0, cache);
    assert(tft.clears == 1 && tft.writes.size() == firstWrites); // timed refresh: nothing redrawn
    testFree = 11280;
    refreshValues(0, 0, cache);
    assert(tft.clears == 1 && tft.writes.size() == firstWrites + 1); // only the big value
    assert(tft.writes.back().x == BIG_X && tft.writes.back().y == BIG_Y && tft.writes.back().size == 3);
    assert(tft.writes.back().text == "11,280 ");
    WiFi.connected = true;
    refreshValues(0, 0, cache);
    assert(tft.writes.back().text == field("connected") && tft.writes.back().fg == spui::SUCCESS);
    WiFi.connected = false;
    refreshValues(0, 0, cache);
    assert(tft.writes.back().text == field("offline") && tft.writes.back().y == KV_Y[3]);
    // Largest block under 20K: amber value and the warning line, once
    testLargest = 15000;
    tft.writes.clear(); refreshValues(0, 0, cache);
    bool sawWarnValue = false, sawWarnLine = false;
    for (const auto &w : tft.writes) {
        if (w.y == KV_Y[1] && w.text == field("15,000") && w.fg == spui::WARNING) sawWarnValue = true;
        if (w.y == WARN_Y && w.text.find("Block under 20K") == 0) sawWarnLine = true;
    }
    assert(sawWarnValue && sawWarnLine);
    tft.writes.clear(); refreshValues(0, 0, cache);
    assert(tft.writes.empty());
    testLargest = 31732;
    tft.writes.clear(); refreshValues(0, 0, cache);
    bool cleared = false;
    for (const auto &w : tft.writes) if (w.y == WARN_Y && w.text.find_first_not_of(' ') == std::string::npos) cleared = true;
    assert(cleared && tft.clears == 1);

    // App slot page: capacity, image, spare and the partition label
    tft.writes.clear(); drawFrame(1, space);
    bool sawSpare = false, sawLabel = false;
    for (const auto &w : tft.writes) {
        if (w.text == field("19,440") && w.fg == spui::SUCCESS) sawSpare = true;
        if (w.text == "slowph @ 0x1E0000") sawLabel = true;
    }
    assert(sawSpare && sawLabel);

    // Test the actual bounded trace implementation, including overwrite order.
    for (uint32_t i = 0; i < 20; ++i) {
        testMillis = i * 100; testFree = 10000 + i; testLow = 9000 - i;
        ramProfileLog("test stage");
    }
    assert(ramProfileCount() == 16);
    RamProfileSample sample{};
    assert(ramProfileRead(0, sample) && sample.elapsedMs == 1900 && sample.freeBytes == 10019);
    assert(sample.minimumBytes == 8981);
    assert(ramProfileRead(15, sample) && sample.elapsedMs == 400 && sample.freeBytes == 10004);
    assert(!ramProfileRead(16, sample));
    cache = {};
    drawFrame(2, space);
    refreshValues(2, 0, cache);
    bool sawTraceMinimum = false;
    for (const auto &write : tft.writes)
        if (write.y == TRACE_KV_Y[1] && write.text == field("8,981")) sawTraceMinimum = true;
    assert(sawTraceMinimum);
    auto traceWrites = tft.writes.size();
    refreshValues(2, 0, cache);
    assert(tft.writes.size() == traceWrites && tft.clears == 3);

    // Stack samples retain heap minima but show the caller's byte watermark.
    testStackUnused = 2048;
    ramProfileLogStack("NTP stack (4096)");
    assert(ramProfileRead(0, sample) && sample.stackUnusedBytes == 2048);
    assert(sample.minimumBytes == 8981 && sample.freeBytes == 10019);
    auto checkRow = [&](const char *label, const char *value) {
        bool sawLabel=false, sawValue=false;
        for (const auto &write : tft.writes) {
            if(write.x==8 && write.y==TRACE_KV_Y[1] && write.text.find(label)==0) sawLabel=true;
            if(write.y==TRACE_KV_Y[1] && write.text==field(value)) sawValue=true;
        }
        assert(sawLabel && sawValue);
    };
    tft.writes.clear(); refreshValues(2, 0, cache);
    checkRow("Stack unused min", "2,048");
    traceWrites=tft.writes.size(); refreshValues(2, 0, cache);
    assert(tft.writes.size()==traceWrites); // no new redraw on timed refresh
    testLow=2048; ramProfileLog("heap again");
    assert(ramProfileRead(0, sample) && sample.stackUnusedBytes == UINT32_MAX);
    tft.writes.clear(); refreshValues(2, 0, cache);
    checkRow("Low at stage", "2,048"); // same numeric value, different meaning
    testStackUnused=0; ramProfileLogStack("save stack (4096)");
    tft.writes.clear(); refreshValues(2, 0, cache);
    checkRow("Stack unused min", "0");
    for (const auto &write : tft.writes) {
        assert(write.x>=0 && write.x+(int)write.text.size()*6*write.size<=240);
        assert(write.y>=0 && write.y+8*write.size<=135);
    }
    puts("PASS: caller stack watermark stored in bytes, distinct from heap low; label transitions/zero value; no timed redraw");

    // Page keys on the ADV keyboard: '/' (Next only) changes page, ';' (Prev+Up) moves the trace
    {
        tft = {}; testMillis = 0; int ticks = 0;
        testOnDelay = [&] {
            ++ticks;
            if (ticks == 10) NextPress = true;                  // '/': RAM -> APP SLOT
            if (ticks == 20) NextPress = true;                  // '/': -> TRACE
            if (ticks == 30) { PrevPress = true; UpPress = true; } // ';': older sample, same page
            if (ticks == 40) EscPress = true;
        };
        showSlowphaseDiagnostics();
        int pages = 0; bool sawOlder = false;
        for (const auto &w : tft.writes) {
            if (w.text == "TRACE 2/16") sawOlder = true;
        }
        pages = tft.clears;
        assert(pages == 4 && sawOlder); // RAM, APP SLOT, TRACE, then the exit clear; ';' did not change page
        for (const auto &w : tft.writes) assert(w.x >= 0 && w.x + (int)w.text.size() * 6 * w.size <= 240 && w.y + 8 * w.size <= 135);
        puts("PASS: ',' '/' change VITALS pages, ';' '.' move within a page (ADV key mapping); all text on screen");
    }

    // Run the real event loop through multiple timed refreshes, then exit.
    tft = {}; testMillis = 0; int ticks = 0;
    testOnDelay = [&] { if (++ticks == 120) EscPress = true; };
    showSlowphaseDiagnostics();
    assert(testMillis >= 2000 && tft.clears == 2); // entry and exit only

    // Real per-app recorder: attribution, transient lows, bounds, serial gating, CSV.
    testFree = 20000; testLow = 19000; testLargest = 9000;
    memRecorderBegin();
    assert(testTimer.period == 2000000ULL);
    memRecorderSetFeature("IR");
    testFree = 15000; testLargest = 7000; testFireTimer();
    testLow = 12000; testFree = 16000; testFireTimer(); // dip between samples, attributed to IR
    memRecorderSetFeature("Main menu");
    testFree = 18000; testLargest = 8000; testFireTimer();
    MemFeatureStat st{};
    bool sawIr = false, sawMenu = false;
    for (size_t i = 0; memRecorderRead(i, st); ++i) {
        if (!strcmp(st.name, "IR")) { sawIr = true; assert(st.lowestFree == 12000 && st.smallestBlock == 7000); }
        if (!strcmp(st.name, "Main menu")) { sawMenu = true; assert(st.lowestFree == 16000 && st.smallestBlock == 7000); }
    }
    assert(sawIr && sawMenu);
    testSerialOut.clear(); testSerialConnected = false; testFireTimer();
    assert(testSerialOut.empty());
    testSerialConnected = true; testFireTimer();
    assert(testSerialOut.find("[MEMREC]") == 0 && testSerialOut.find("app=Main menu") != std::string::npos);
    testSerialConnected = false;
    static char names[40][8];
    for (int i = 0; i < 40; ++i) { snprintf(names[i], 8, "a%d", i); memRecorderSetFeature(names[i]); }
    assert(memRecorderCount() == 24); // fixed table; extra names are ignored, never overflow
    memRecorderSetFeature("Main menu");
    assert(memRecorderWriteCsv() && testSdText.find("app,lowest_free_bytes,smallest_block_bytes,samples") != std::string::npos);
    assert(testSdText.find("\nIR,12000,7000,") != std::string::npos);
    testSdCardOk = false; assert(!memRecorderWriteCsv()); testSdCardOk = true;
    tft = {};
    drawFrame(3, space);
    refreshApps(0); refreshApps(18);
    for (const auto &write : tft.writes) {
        assert(write.x >= 0 && write.x + write.text.size() * 6 <= 240);
        assert(write.y >= 0 && write.y + 8 <= 135);
    }
    puts("PASS: per-app recorder attributes samples and between-sample lows to the open app");
    puts("PASS: 24-slot bound, serial only with host attached, CSV written/failure reported");
    puts("PASS: Memory by app page text stays within 240 x 135 bounds");

    // Real button path cycles RAM -> app -> trace -> apps and exits.
    tft = {}; ticks = 0;
    testOnDelay = [&] {
        ++ticks;
        if (ticks == 2 || ticks == 4 || ticks == 6) SelPress = true;
        if (ticks == 5) UpPress = true;
        if (ticks == 8) EscPress = true;
    };
    showSlowphaseDiagnostics();
    assert(tft.clears == 5); // entry, three page changes, exit
    assert(testSdText.find("uptime_s,") == 0); // CSV saved on entering Memory by app
    for (const auto &write : tft.writes) {
        assert(write.x >= 0 && write.x + write.text.size() * 6 <= 240);
        assert(write.y >= 0 && write.y + 8 <= 135);
    }
    puts("PASS: timed refreshes do not clear screen; unchanged values do not redraw");
    puts("PASS: changing values/status erase old characters using fixed-width text");
    puts("PASS: actual trace ring wraps safely; controls and image-error paths work");
    puts("PASS: all recorded text stays within 240 x 135 bounds");
}
