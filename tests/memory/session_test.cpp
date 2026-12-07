// v0.0.26: the one-shot boot markers (SDR session, BLE session) and the BLE low-RAM offer,
// compiled from the real sdr_session.cpp against stand-ins for the device calls.
#include "slowphaseOS/src/modules/slowphase/sdr_session.cpp"
#include <cassert>
#include <cstring>

static void boot(esp_reset_reason_t why) {
    testReset = why; testHeapTotal = 177000; testReleases = 0; testRegionInHeap = false; testLog.clear();
    slowphaseSdrBoot();
}

int main() {
    int checks = 0;
    // Normal power-on: bank handed to the heap, reported as normal
    sdrOnceMarker = 0x12345678; testAddWorks = true; boot(ESP_RST_POWERON);
    assert(testReleases == 1 && !slowphaseBleSession() && !slowphaseSdrAvailable()); ++checks;
    assert(!strcmp(slowphaseRadioMode(), "normal") && testLog.back() == "boot: bank in heap"); ++checks;
    // The hand-off failing is visible, not silent
    testAddWorks = false; boot(ESP_RST_POWERON);
    assert(!strcmp(slowphaseRadioMode(), "bank failed") && testLog.back() == "boot: bank add failed"); ++checks;
    testAddWorks = true;
    // Low RAM on a normal boot: the offer; Cancel changes nothing
    testPick = 1; testRestarts = 0; slowphaseBleLowRam();
    assert(testMenuTitle == "BLE needs a restart" && testRestarts == 0 && sdrOnceMarker == 0); ++checks;
    // Opening the BLE menu (slowphaseBleCheckOnEntry): offer up front only when it would fail.
    // Right after boot the block can still be big enough: no prompt, first use may work.
    testLargestDma = 50000; testMenuTitle.clear(); testRestarts = 0; boot(ESP_RST_POWERON);
    slowphaseBleCheckOnEntry(); assert(testMenuTitle.empty() && testRestarts == 0); ++checks;
    // Fragmented (the common case): prompt; Not now proceeds without a restart
    testLargestDma = 31732; testPick = 1; testMenuTitle.clear(); testRestarts = 0;
    slowphaseBleCheckOnEntry(); assert(testMenuTitle == "BLE needs a restart" && testRestarts == 0 && sdrOnceMarker == 0); ++checks;
    // Restart for BLE sets the one-shot marker and reboots
    testPick = 0; testRestarts = 0; slowphaseBleCheckOnEntry();
    assert(testRestarts == 1 && sdrOnceMarker == 0xB1E5E551); ++checks;
    // In a BLE session, opening BLE never prompts (already rebooted for this)
    boot(ESP_RST_SW); testMenuTitle.clear(); testRestarts = 0; testLargestDma = 31732;
    slowphaseBleCheckOnEntry(); assert(slowphaseBleSession() && testMenuTitle.empty() && testRestarts == 0); ++checks;
    boot(ESP_RST_POWERON); testLargestDma = 31732; // back to a normal boot for the rows below
    testPick = 1; testRestarts = 0; // restore the state the shared assertions below expect

    // ...and leaves the global options alone (callers may still be using them)
    options = {{"caller item", [] {}}}; slowphaseBleLowRam(); assert(options.size() == 1 && options[0].label == "caller item"); ++checks;
    // Restart for BLE: marker set, restart requested
    testPick = 0; slowphaseBleLowRam();
    assert(testRestarts == 1 && sdrOnceMarker == 0xB1E5E551); ++checks;
    // The next boot (software restart) is a BLE session: bank NOT released, SDR hidden
    boot(ESP_RST_SW);
    assert(slowphaseBleSession() && !slowphaseSdrAvailable() && testReleases == 0); ++checks;
    assert(!strcmp(slowphaseRadioMode(), "BLE session") && testLog.back() == "boot: BLE session" && sdrOnceMarker == 0); ++checks;
    // v0.0.31: nothing is added at boot in a BLE session; the first radio guard registers the
    // pool (radio_mem.h), so start-up allocations cannot take a permanent slice of it
    assert(testReleases == 0 && !testRegionInHeap); ++checks;
    // In a BLE session a second low-RAM is an error, not another restart offer
    testRestarts = 0; testMenuTitle.clear(); testError.clear(); slowphaseBleLowRam();
    assert(testRestarts == 0 && testMenuTitle.empty() && testError == "Low RAM: restart, open BLE first"); ++checks;
    // One-shot: the boot after that is normal again
    boot(ESP_RST_SW);
    assert(!slowphaseBleSession() && testReleases == 1 && !strcmp(slowphaseRadioMode(), "normal")); ++checks;
    // A marker surviving a crash or power-on is ignored (and consumed)
    sdrOnceMarker = 0xB1E5E551; boot(ESP_RST_PANIC);
    assert(!slowphaseBleSession() && testReleases == 1 && sdrOnceMarker == 0); ++checks;
    sdrOnceMarker = 0xB1E5E551; boot(ESP_RST_POWERON); assert(!slowphaseBleSession()); ++checks;
    // The SDR session still works as before
    testPick = 0; slowphaseSdrConfirmRestart(); assert(sdrOnceMarker == 0x5D12A0E5); boot(ESP_RST_SW);
    assert(slowphaseSdrAvailable() && !slowphaseBleSession() && testReleases == 0 && !strcmp(slowphaseRadioMode(), "SDR session")); ++checks;
    printf("PASS: %d session checks (normal boot hands the bank to the heap and reports a failed hand-off; Restart for BLE sets a one-shot marker; a BLE session leaves the bank for the first radio guard to make a pool; opening BLE offers the restart up front only when it would fail; markers ignored after power-on or crash; SDR session unchanged)\n", checks);
}
