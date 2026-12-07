#include "sdr_session.h"

#include "core/display.h"
#include "core/radio_mem.h"
#include "core/ram_profile.h"
#include <Arduino.h>
#include <esp_attr.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <globals.h>

namespace {
constexpr uint32_t SDR_ONCE_MAGIC = 0x5D12A0E5;
constexpr uint32_t BLE_ONCE_MAGIC = 0xB1E5E551;
RTC_NOINIT_ATTR uint32_t sdrOnceMarker; // holds SDR_ONCE_MAGIC or BLE_ONCE_MAGIC
bool sdrAvailable = false;
bool bleSession = false;
bool bankInHeap = false; // normal boot: the bank's hand-off to the heap worked
}

void slowphaseSdrBoot() {
    // Honour a marker only after a deliberate software restart; power-on RTC
    // contents are random and must never change the boot by accident.
    const bool swReset = esp_reset_reason() == ESP_RST_SW;
    const uint32_t marker = sdrOnceMarker;
    sdrOnceMarker = 0; // one-shot: consumed whatever happens next
    sdrAvailable = swReset && marker == SDR_ONCE_MAGIC;
    bleSession = swReset && marker == BLE_ONCE_MAGIC;
    if (sdrAvailable) {
        RAM_LOG("boot: SDR session");
    } else if (bleSession) {
        // Bank stays out of the heap at boot. The first radio guard registers it as a
        // radio-only pool (radioPoolForSession in radio_mem.h); if that fails, the guards fall
        // back to the old add-on-first-use path.
        RAM_LOG("boot: BLE session");
    } else {
        // 64 KiB bank joins the heap for this boot. sdr.cpp stays as upstream (the
        // package check holds it), so success is judged by the heap's total size.
        const size_t before = heap_caps_get_total_size(MALLOC_CAP_INTERNAL);
        sdrBankReleaseForRadio();
        bankInHeap = heap_caps_get_total_size(MALLOC_CAP_INTERNAL) >= before + 32 * 1024;
        RAM_LOG(bankInHeap ? "boot: bank in heap" : "boot: bank add failed");
    }
}

bool slowphaseBleSession() { return bleSession; }

const char *slowphaseRadioMode() {
    if (sdrAvailable) return "SDR session";
    if (bleSession) return "BLE session";
    return bankInHeap ? "normal" : "bank failed";
}

// Offer the one-shot BLE restart. Reboots (does not return) if the user accepts; a local
// options list is used so a caller still holding the global `options` (a BLE menu) is safe.
static void offerBleRestart(const char *title) {
    bool yes = false;
    std::vector<Option> choice = {
        {"Restart for BLE", [&]() { yes = true; }},
        {"Not now",         []() {}            },
    };
    loopOptions(choice, MENU_TYPE_SUBMENU, title);
    if (!yes || returnToMenu) return;
    displayInfo("Restarting for BLE...", false);
    delay(400);
    sdrOnceMarker = BLE_ONCE_MAGIC;
    ESP.restart();
}

// Opening the Bluetooth menu. On a normal boot the SDR bank is split across the heap, so BLE
// will fail as soon as memory fragments (often after one use). Offer the restart up front,
// before the user drills into an app and picks a target, instead of failing deep inside.
// Silent in a BLE session (already rebooted for this) and when the heap still has a big
// enough contiguous block (e.g. right after boot, where one attack may still succeed).
void slowphaseBleCheckOnEntry() {
    if (bleSession) return;
    if (radioLargestDmaBlock() >= RADIO_BLE_MIN_DMA_BLOCK) return;
    offerBleRestart("BLE needs a restart");
}

void slowphaseBleLowRam() {
    if (bleSession) {
        // Already a BLE session: another restart would not give more memory
        displayError("Low RAM: restart, open BLE first", true);
        return;
    }
    offerBleRestart("BLE needs a restart");
}

bool slowphaseSdrAvailable() { return sdrAvailable; }

void slowphaseSdrConfirmRestart() {
    bool yes = false;
    options = {
        {"Restart with SDR", [&]() { yes = true; }},
        {"Cancel",           []() {}            },
    };
    loopOptions(options, MENU_TYPE_SUBMENU, "SDR for one session");
    if (!yes) return;
    displayInfo("Restarting with SDR...", false);
    delay(400);
    sdrOnceMarker = SDR_ONCE_MAGIC;
    ESP.restart();
}
