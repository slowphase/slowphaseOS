#pragma once

// slowphaseOS one-shot SDR. SDR is off on every normal boot: its 64 KiB SRAM bank is
// handed to the heap right after settings load. "Enable SDR for one session" leaves a
// marker in RTC memory (survives a software restart, cleared by power loss) and
// restarts; the next boot consumes the marker and keeps the bank reserved for SDR.

void slowphaseSdrBoot();          // call once, early in setup(), before Wi-Fi/BLE
bool slowphaseSdrAvailable();     // true only on a boot that consumed the marker
void slowphaseSdrConfirmRestart(); // asks, then restarts with SDR for one session

// One-shot BLE session (v0.0.26). On a normal boot the bank joins the heap at boot and
// ordinary allocations split it, so the largest free block (~31.7 KB) stays under the
// BLE guard's 48 KB. A BLE session boot keeps the bank out of the heap, exactly as
// upstream Bruce does, so the first BLE start gets the whole bank as one block. SDR
// stays hidden in a BLE session; the next normal restart returns to the usual setup.
bool slowphaseBleSession();       // true only on a boot that consumed the BLE marker
void slowphaseBleLowRam();        // the BLE guard failed: offer the BLE session restart
void slowphaseBleCheckOnEntry();  // opening the BLE menu: offer the restart up front if BLE can't start
const char *slowphaseRadioMode(); // "normal", "BLE session", "SDR session" (Vitals)
