# slowboot: design

slowboot is the firmware-management and recovery app that ships with slowphaseOS. This document describes how it works. Section numbers are referred to from comments in the source.

## 1. What slowboot is

A small, separate app in its own partition that does only firmware management and recovery for slowphaseOS:

- install a staged, signed slowphaseOS update from the SD card
- restore the signed last known-good slowphaseOS from the SD card
- verify the SD copies and the installed image, and show the partition table (read-only)
- start slowphaseOS

It has no Wi-Fi, no WebUI, no apps, no partition manager and no LittleFS access. It never runs on a normal start. USB recovery with standard tools stays completely independent of it ([RECOVERY.md](RECOVERY.md)).

## 2. Flash layout

See [PARTITIONS.md](PARTITIONS.md). In short: stock bootloader at `0x0`, table at `0x8000`, `nvs` `0x9000`, `otadata` `0xE000`, slowboot (factory) `0x10000` (640 KB), slowphaseOS (ota_0) `0xB0000` (`0x6D0000` bytes), LittleFS `0x780000` (448 KB), core dump `0x7F0000`.

- slowboot's partition is sized so the build stays under 85% full (about 70% in v0.1.0).
- There is no second slowphaseOS slot; the SD card holds signed known-good and previous images.
- There is no partition manager on the device. Layout changes need a USB flash.

## 3. Bootloader

- The **stock ESP-IDF bootloader** from the Arduino-ESP32 3.3.9 build, not a custom one.
- That configuration has `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE` and `CONFIG_APP_ROLLBACK_ENABLE` set, factory-reset and test-app GPIOs off, and skips validation on deep-sleep wake (see section 7).
- Arduino's `initArduino()` calls the weak `verifyRollbackLater()`. slowphaseOS overrides it to return true, so the image is not marked valid automatically: slowphaseOS does that itself after its health check (section 7).
- Normal start: `otadata` selects slowphaseOS directly. There is no slowboot screen or delay.

## 4. Getting into slowboot

| Way in | How | When it works |
|---|---|---|
| Config: Firmware: **Open slowboot** | `esp_ota_set_boot_partition(factory)` (erases `otadata`), restart | whenever slowphaseOS runs |
| **S** held at power-on | checked early in slowphaseOS start-up; same action | whenever slowphaseOS gets that far |
| Automatic | bootloader: `otadata` blank or invalid, ota_0 invalid, or a trial image aborted | whenever the bootloader and slowboot are intact |
| **USB** | `esptool ... erase-region 0xE000 0x2000` (erases only `otadata`) | through the ROM download mode, independent of the firmware |
| Full reflash or backup restore | `esptool write-flash` | through the ROM download mode, independent of the firmware and slowboot |

## 5. Update transaction

### 5.1 Principles

- **Flash is the source of truth.** On every start slowboot reconstructs the situation from facts it measures itself: whether `otadata` selects anything, the ota_0 image state (`esp_ota_get_state_partition`), and whether the image in ota_0 validates and matches a signed manifest. An SD transaction record is kept in two copies with a sequence number and checksum, but it is **advisory**: if it is missing, damaged or contradicts the flash, slowboot trusts the flash and falls back to safe choices.
- **Never automatically install, reinstall or retry.** After any interruption or failed trial, slowboot shows what it found and waits for an explicit choice. Every flash write needs a confirmation on screen.
- **Recovery never depends on SD metadata alone.** Without an SD card slowboot still shows its status and can start slowphaseOS if ota_0 is valid.

### 5.2 Steps

1. **slowphaseOS** stages a signed update (Config: Firmware: Stage incoming).
2. **Install** in slowphaseOS: confirm, write an install request (two copies) naming the staged image's SHA-256, select factory, restart.
3. **slowboot preflight**, all before any destructive write:
   1. Re-verify the staged image: SHA-256, image structure, identity and the format 2 signature (section 6).
   2. Verify a **signed known-good recovery image** on the SD card (full SHA-256 and signature). If there is none, refuse and say why.
   3. Check that the image fits ota_0 and that the partition table is the expected layout.
   4. Make sure `otadata` selects nothing: if needed call `esp_ota_set_boot_partition(factory)`, then read **both** `otadata` sectors back and confirm they are entirely `0xFF`.
4. **Write** with `esp_ota_begin(ota_0, exact image length)`, `esp_ota_write` in chunks, `esp_ota_end`. Every return value is checked; any error stops and is shown. Nothing is written outside ota_0.
5. **Independent read-back:** `esp_partition_read` over exactly the authenticated image length, SHA-256 compared with the signed manifest (not with the bytes just written).
6. **Activate:** `esp_ota_set_boot_partition(ota_0)` (state becomes NEW), record the step, restart.
7. **Trial start** (section 7). The bootloader marks the image `PENDING_VERIFY`. slowphaseOS validates itself, or the bootloader rolls back to slowboot.
8. **After a rollback** slowboot shows "Update failed its first boot" and offers Restore known-good. It never retries the failed image by itself.

### 5.3 Interruptions

| Interrupted at | What slowboot finds on its next start | What it offers |
|---|---|---|
| before preflight ends | `otadata` blank, ota_0 still the old valid image | Install again, or start the old slowphaseOS |
| during erase or write | `otadata` blank, ota_0 invalid | Install the staged image again, or restore known-good |
| after the write, before read-back finished | as above, ota_0 may be complete | Activate after checking, or reinstall |
| during activation | `otadata` blank or selecting ota_0 (two-copy write) | trial proceeds if ota_0 is selected and NEW; otherwise as above |
| during the trial start | the bootloader aborts the image and starts slowboot | failed-trial screen, no automatic retry |
| SD records missing or corrupt | any of the above, worked out from the flash | the same choices |

The logic for all rows is covered by host tests (`tests/slowboot/sb_test.cpp`). Pulling power at each of these points has **not** been tested on hardware.

## 6. Signatures and authenticated fields

Releases are signed with Ed25519 (RFC 8032). Each device trusts exactly one public key, compiled in from `slowphaseOS/include/slowphase_release_key.h` (shared by slowphaseOS and slowboot).

- **Format 1** (`slowphaseOS.bin.sig`): key id, SHA-256, version and size. slowphaseOS requires it to stage an update.
- **Format 2** (`.sig2`) adds, all covered by the signature:
  - `type=slowphaseOS` or `slowboot` (an image of one type can never be installed as the other)
  - `target=cardputer-adv`, `chip=esp32s3`, `flash=8MB`
  - `slot-min`: the smallest app partition the image fits, checked against the real ota_0 size
  - `protocol=1`: the slowphaseOS to slowboot hand-over protocol version; slowboot refuses an unknown one

slowboot installs and restores only images whose format 2 signature verifies. File formats: [FIRMWARE-FORMATS.md](FIRMWARE-FORMATS.md). Keys: [SIGNING.md](SIGNING.md).

## 7. Trial start and health check

- slowphaseOS overrides `verifyRollbackLater()` to return true.
- If the running image is `PENDING_VERIFY`, slowphaseOS starts a **trial**:
  - a one-shot 60 s timer: if the image has not been validated by then, slowphaseOS restarts, and the bootloader aborts it and starts slowboot
  - the task watchdog stays enabled, so a hang or crash also aborts the trial
  - **Deep Sleep is blocked** while the trial runs, because the stock bootloader skips validation on deep-sleep wake
- **Health check**, all of which must pass before `esp_ota_mark_app_valid_cancel_rollback()`:
  1. setup has finished and the main menu has been drawn
  2. the device has been up for at least 20 s
  3. free internal heap at least 20,000 bytes and largest free block at least 8,000 bytes
- The Firmware screen shows "trial: checking" until it passes. A crash after validation is a normal crash, not a rollback; Restore known-good covers it.
- **Test rollback** (Config: Firmware) writes a one-off marker to the SD card that makes the next trial fail deliberately, to see the rollback work.

## 8. NVS, LittleFS and Arduino start-up

- Arduino-ESP32 3.3.9's `initArduino()` erases the whole NVS partition if `nvs_flash_init()` reports no free pages or a new NVS version. This cannot be switched off without leaving the Arduino core.
- slowboot is built from the same pinned framework as slowphaseOS (same NVS format), and it never writes NVS itself, so it adds no new erase trigger.
- slowboot never mounts LittleFS and never calls any format, NVS erase or partition-table write. A test fails the build if its source references `LittleFS`, `SPIFFS`, `nvs_flash_erase`, raw partition erase or write, or `format` (`tests/slowboot/check_guards.py`).

## 9. Who does what (shared code, not copies)

| Job | slowphaseOS | slowboot |
|---|---|---|
| Receive updates (WebUI upload, SD card) | yes | no |
| Check integrity, identity, signature | yes | yes, again before writing |
| Stage, save known-good, discard, verify SD copies | yes | no (read only) |
| Install hand-over, trial and health check | yes | no |
| Write the app partition and read it back | never | yes |
| Restore known-good after a failed trial | no | yes |

slowboot is a separate PlatformIO project (`slowboot/`) on the same pinned platform. It compiles the same `fw_image`, `fw_store`, `fw_sig`, `fw_ed25519`, `fw_sha256` and `fw_tx` sources as slowphaseOS, and the same TFT_eSPI fork and TCA8418 keyboard driver. Licence: AGPL-3.0-or-later. Identity marker in the binary: `SLOWPHASE_ID:1:slowboot:<version>:`.

## 10. What has been tested, and where

| Area | Evidence |
|---|---|
| Normal install through slowboot, then first-start validation | Passed on hardware with the private predecessors of v0.1.0 (slowphaseOS 0.0.36 with slowboot 0.3.0) |
| Deliberately failed first start, rollback to slowboot, Restore known-good | Passed on hardware with the same private builds |
| State reconstruction, preflight refusals, records, power-cut steps in the SD store | Host tests (`tests/slowboot/sb_test.cpp`, `tests/firmware/fw_test.cpp`) |
| v0.1.0 release files accepted by the firmware-store and slowboot code | Host test with the real release files (`tests/release/release_check.cpp`) |
| Power loss during erase, write, read-back or activation; SD card removed during a trial; damaged records on a device | **Not tested on hardware** |
| The exact v0.1.0 binaries | **Not tested on hardware** |
