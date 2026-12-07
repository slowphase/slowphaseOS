// Stand-ins for the device APIs sdr_session.cpp uses (host test only).
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>
#define RTC_NOINIT_ATTR
#define MALLOC_CAP_INTERNAL 1
enum esp_reset_reason_t { ESP_RST_POWERON = 1, ESP_RST_SW = 3, ESP_RST_PANIC = 4 };
inline esp_reset_reason_t testReset = ESP_RST_POWERON;
inline esp_reset_reason_t esp_reset_reason() { return testReset; }
inline size_t testHeapTotal = 177000;
inline bool testAddWorks = true;
inline bool testRegionInHeap = false;
inline int testReleases = 0;
inline size_t heap_caps_get_total_size(uint32_t) { return testHeapTotal; }
inline void sdrBankHeapInit() { if (testRegionInHeap) return; if (testAddWorks) { testHeapTotal += 63000; testRegionInHeap = true; } }
inline size_t testLargestDma = 31732; // largest contiguous DMA block (normal boot, fragmented)
inline size_t radioLargestDmaBlock() { return testLargestDma; }
constexpr size_t RADIO_BLE_MIN_DMA_BLOCK = 48 * 1024;
inline void sdrBankReleaseForRadio() { ++testReleases; sdrBankHeapInit(); }
inline bool testPoolWorks = true;
inline bool sdrBankRadioPool() { if (testRegionInHeap || !testPoolWorks) return false; testRegionInHeap = true; return true; }
inline std::vector<std::string> testLog;
#define RAM_LOG(stage) testLog.push_back(stage)
inline bool returnToMenu = false;
inline std::string testError;
inline void displayError(const char *m, bool) { testError = m; }
inline void displayInfo(const char *, bool) {}
inline void delay(int) {}
struct Option { std::string label; std::function<void()> operation; };
inline std::vector<Option> options;
#define MENU_TYPE_SUBMENU 1
inline int testPick = -1; // which option the fake menu chooses (-1: Esc)
inline std::string testMenuTitle;
inline int loopOptions(std::vector<Option> &o, int, const char *title) {
    testMenuTitle = title;
    if (testPick >= 0) o[testPick].operation();
    return testPick;
}
inline int testRestarts = 0;
struct { void restart() { ++testRestarts; } } inline ESP;
