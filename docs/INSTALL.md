# Installing slowphaseOS v0.1.0

This guide installs slowphaseOS and slowboot on an **M5Stack Cardputer ADV** over USB with `esptool`, the standard Espressif flashing tool. It works the same on macOS, Windows and Linux.

> **Pre-release.** These exact binaries have not been tested on a physical device. The steps below start with a full backup, so you have a copy of your current flash to restore.

Installing replaces everything on the Cardputer's internal flash: the firmware you have now, its settings and its saved Wi-Fi networks. Files on the SD card are not touched.

## Contents

1. [What you need](#1-what-you-need)
2. [Install esptool](#2-install-esptool)
3. [Find the Cardputer's port](#3-find-the-cardputers-port)
4. [Back up the whole flash](#4-back-up-the-whole-flash)
5. [Check the downloads](#5-check-the-downloads)
6. [Write slowphaseOS](#6-write-slowphaseos)
7. [First start: slowboot, then slowphaseOS](#7-first-start-slowboot-then-slowphaseos)
8. [Prepare the SD card and save a known-good copy](#8-prepare-the-sd-card-and-save-a-known-good-copy)
9. [Updating later](#9-updating-later)
10. [Going back to your previous firmware](#10-going-back-to-your-previous-firmware)

## 1. What you need

- An M5Stack Cardputer ADV and a USB-C **data** cable (some cables only charge).
- A computer with Python 3.8 or newer.
- A microSD card (FAT32 is the safe choice). It is needed for updates and recovery, not for the first install.
- From the release page:
  - `slowphaseOS-v0.1.0-full-8MB.bin` (the complete flash image)
  - `slowphaseOS-v0.1.0-sd-update.zip` (the signed update package for the SD card)
  - `SHA256SUMS`

The separate images (`bootloader.bin`, `partition-table.bin`, `slowboot.bin`, `slowphaseOS.bin`) are also published if you prefer to write them individually (step 6, option B).

## 2. Install esptool

Open a terminal (macOS: Terminal; Windows: PowerShell; Linux: any terminal) and run:

```
python3 -m pip install --upgrade esptool
```

On Windows, use `python` instead of `python3` if `python3` is not found. Check it works:

```
python3 -m esptool version
```

The commands below use esptool 5 names such as `read-flash`. esptool 4 uses underscores (`read_flash`, `write_flash`, `erase_region`) and otherwise works the same.

## 3. Find the Cardputer's port

Connect the Cardputer and switch it on.

- **macOS:** `ls /dev/cu.usbmodem*` gives something like `/dev/cu.usbmodem1101`.
- **Linux:** `ls /dev/ttyACM*` gives something like `/dev/ttyACM0`. If you get "permission denied" later, add yourself to the `dialout` group (`sudo usermod -aG dialout $USER`) and log in again.
- **Windows:** open Device Manager, Ports (COM & LPT); look for a USB serial device such as `COM5`. Windows 10 and 11 include the driver.

In the commands below, replace `PORT` with your port.

If esptool cannot connect, put the Cardputer into **download mode**: switch it off, hold the **G0** button, switch it on (or plug in USB) while holding G0, then release. The screen stays dark in download mode. This mode is built into the chip's ROM and works independently of slowphaseOS and slowboot, which do not change it. After flashing, switch the Cardputer off and on again to leave download mode.

## 4. Back up the whole flash

This copies all 8 MB of the current flash, including your current firmware and settings, to a file. **It contains your saved Wi-Fi passwords and other settings in readable form: keep it private and never share or upload it.**

```
python3 -m esptool --chip esp32s3 --port PORT --baud 921600 read-flash 0 0x800000 cardputer-backup.bin
```

It takes a few minutes. Then read it a second time and compare, which confirms the copy is good:

```
python3 -m esptool --chip esp32s3 --port PORT --baud 921600 read-flash 0 0x800000 cardputer-backup-2.bin
```

- macOS / Linux: `shasum -a 256 cardputer-backup.bin cardputer-backup-2.bin`
- Windows: `Get-FileHash cardputer-backup.bin, cardputer-backup-2.bin`

The two hashes must be identical. If they are not, read it again. Keep `cardputer-backup.bin` somewhere safe; delete the second copy.

## 5. Check the downloads

In the folder with the downloaded files:

- macOS / Linux: `shasum -a 256 -c SHA256SUMS --ignore-missing`
- Windows: `Get-FileHash slowphaseOS-v0.1.0-full-8MB.bin` and compare the result with the matching line in `SHA256SUMS`.

Every file you downloaded must show `OK` (or a matching hash).

Optionally, check the release signatures with the tool in this repository (needs only Python): `python3 tools/slowsign.py verify slowphaseOS.bin`. It uses the public key in `slowphaseOS/include/slowphase_release_key.h`.

## 6. Write slowphaseOS

### Option A: the full image (recommended)

This writes the whole 8 MB flash in one go, so nothing from the previous firmware is left behind:

```
python3 -m esptool --chip esp32s3 --port PORT --baud 921600 write-flash --flash-mode keep --flash-freq keep --flash-size keep 0x0 slowphaseOS-v0.1.0-full-8MB.bin
```

esptool checks the written data and prints "Hash of data verified". Keep the `--flash-... keep` options: they stop esptool from changing the images, which must stay byte-identical to the signed files.

### Option B: the separate images

First erase the whole flash, then write the four images at their offsets:

```
python3 -m esptool --chip esp32s3 --port PORT erase-flash
python3 -m esptool --chip esp32s3 --port PORT --baud 921600 write-flash --flash-mode keep --flash-freq keep --flash-size keep 0x0 bootloader.bin 0x8000 partition-table.bin 0x10000 slowboot.bin 0xB0000 slowphaseOS.bin
```

Both options give the same result. The layout is described in [PARTITIONS.md](PARTITIONS.md).

## 7. First start: slowboot, then slowphaseOS

Switch the Cardputer off and on (or press its reset button).

1. The first start opens **slowboot**, the recovery environment: an amber "slowboot RECOVERY" logo while it checks the installed firmware, then a menu headed "slowphaseOS is installed". This is expected: the boot selection is blank after a fresh install, and slowboot is the factory app.
2. In slowboot, `;` moves up, `.` moves down, **Enter** (OK) selects, and `` ` `` or Backspace goes back.
3. Choose **Start slowphaseOS**, then press **Enter** to confirm.
4. The Cardputer restarts into slowphaseOS. **Leave it switched on for at least one minute.** On this first start slowphaseOS checks itself: once the menu has been shown, it has been up for 20 seconds and memory looks healthy, it marks itself as good. If you switch it off before that, or it does not pass, the bootloader rolls back to slowboot, which then shows "Update failed its first boot". See [RECOVERY.md](RECOVERY.md) if that happens.

From now on the Cardputer starts straight into slowphaseOS.

Settings start fresh. The WebUI (Files: WebUI) is at `http://slowphase.local` with login `admin` / `slowphase`; change it with the WebUI's "Change WebUI Credentials" button.

## 8. Prepare the SD card and save a known-good copy

slowboot only installs updates, and only restores, when the SD card holds a signed **known-good** copy of slowphaseOS. Saving one now is what makes later updates and recoveries possible without a computer.

1. Format the microSD card as FAT32 on your computer (skip this if it already holds files you want to keep and is already FAT32).
2. Unzip `slowphaseOS-v0.1.0-sd-update.zip` to the **root** of the SD card. You should end up with these four files:

   ```
   slowphase/firmware/incoming/slowphaseOS.bin
   slowphase/firmware/incoming/slowphaseOS.bin.sha256
   slowphase/firmware/incoming/slowphaseOS.bin.sig
   slowphase/firmware/incoming/slowphaseOS.bin.sig2
   ```

3. Put the card in the Cardputer and open **Config: Firmware**.
4. Choose **Save known-good** and confirm. It copies the running firmware from flash to the card and, because the signed files for exactly this image are in `incoming/`, records it as authenticated and keeps its slowboot signature beside it.
5. Choose **Verify SD copies**. The `current` line (the known-good copy) should read `0.1.0 intact, signature OK`, with `slowboot  ready` under it. Back on the Firmware screen, the Status line now reads "running is known-good".

The firmware store lives in `/slowphase/firmware/` on the card. Leave that folder alone; slowphaseOS manages it.

## 9. Updating later

When a newer signed release is available (or you have built and signed your own, see [SIGNING.md](SIGNING.md)):

1. Get the update files onto the card, either by unzipping the new `...-sd-update.zip` to the SD card root as above, or from a browser: start the WebUI (Files: WebUI), open `http://slowphase.local/firmware` and upload `slowphaseOS.bin`, `.sha256`, `.sig` and `.sig2`.
2. **Config: Firmware: Stage incoming.** slowphaseOS checks the SHA-256, the image and both signatures, and refuses anything unsigned or signed with another key.
3. When offered, choose **Install**. The Cardputer restarts into slowboot, which checks everything again, shows what it will do and asks you to confirm with Enter.
4. slowboot writes the new image, reads it back, activates it and restarts. Leave the Cardputer on for a minute while the new version checks itself. If it fails, slowboot comes back and offers **Restore known-good**.
5. When you are happy with the new version, save it as known-good (step 8, with the new version's files in `incoming/`).

slowboot never retries an install by itself, and nothing is written until you confirm.

## 10. Going back to your previous firmware

Write your backup back with:

```
python3 -m esptool --chip esp32s3 --port PORT --baud 921600 write-flash --flash-mode keep --flash-freq keep --flash-size keep 0x0 cardputer-backup.bin
```

That restores the flash exactly as it was when you made the backup, including your previous firmware and settings.
