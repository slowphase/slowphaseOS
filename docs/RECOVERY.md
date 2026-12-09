# Recovery

There are several ways back to a working Cardputer. They are listed from the gentlest to the most complete. None of them needs anything other than the device, an SD card or a USB cable and the standard `esptool`.

In the commands, replace `PORT` with your serial port (see [INSTALL.md](INSTALL.md#3-find-the-cardputers-port)).

## Opening slowboot

slowboot is the recovery app in the factory partition. Any of these opens it:

- **From slowphaseOS:** Config: Firmware: **Open slowboot**.
- **While slowphaseOS starts:** hold **S** during power-on or the boot logo.
- **Automatically:** when the boot selection is blank or invalid, or when a newly installed slowphaseOS fails its first-start check, the bootloader starts slowboot.
- **Over USB, whatever state the firmware is in:** erase only the boot selection (the 8 KB `otadata` partition), then restart:

  ```
  python3 -m esptool --chip esp32s3 --port PORT erase-region 0xE000 0x2000
  ```

  Nothing else is touched: your firmware, settings and SD card stay as they are. This only applies to the slowphaseOS partition layout ([PARTITIONS.md](PARTITIONS.md)).

In slowboot, `;` and `.` move, Enter selects and `` ` `` or Backspace goes back. slowboot shows what it found and only offers actions that make sense in that situation:

| Screen title | What it means | What it offers |
|---|---|---|
| slowphaseOS is installed | everything looks fine | Start slowphaseOS; install a staged update or restore known-good if present |
| Install requested | slowphaseOS asked for an install | Install staged update, Start slowphaseOS |
| Update failed its first boot | a new slowphaseOS did not pass its first-start check | Restore known-good (if a signed one is on the SD card); a different staged update |
| Install was interrupted | the slowphaseOS partition is incomplete, for example after a power cut | Install staged update, Restore known-good |
| Update written, not activated | the new image is complete and checked but was never started | Activate written update, install again, restore |
| No working slowphaseOS | nothing valid in the slowphaseOS partition | Install staged update, Restore known-good |

Every write asks for confirmation first, and slowboot never retries an install by itself. Verify SD copies, Partition table and Details are always available.

## A new version failed its first start

slowboot shows "Update failed its first boot".

- **With a signed known-good on the SD card:** choose **Restore known-good**. slowboot checks the copy, writes it, reads it back and starts it (it checks itself again on that start).
- **Without one:** slowboot cannot write anything (it refuses to install unless it has something to recover with). Use one of the USB options below. If you want to give the same image another try, erase the boot selection (above); slowboot then shows "slowphaseOS is installed" and you can choose Start slowphaseOS again. If it keeps failing, reflash.

After a failed fresh install (step 7 of [INSTALL.md](INSTALL.md)), the usual cause is switching the Cardputer off during the first minute. Erase the boot selection, start slowphaseOS from slowboot again and leave it on for a full minute.

## Reflashing slowphaseOS over USB

Writing the full image again returns the Cardputer to a freshly installed state (settings are lost, SD card untouched):

```
python3 -m esptool --chip esp32s3 --port PORT --baud 921600 write-flash --flash-mode keep --flash-freq keep --flash-size keep 0x0 slowphaseOS-v0.1.0-full-8MB.bin
```

To replace only slowphaseOS and keep your settings, write just the app partition and then clear the boot selection so slowboot checks it:

```
python3 -m esptool --chip esp32s3 --port PORT --baud 921600 write-flash --flash-mode keep --flash-freq keep --flash-size keep 0xB0000 slowphaseOS.bin
python3 -m esptool --chip esp32s3 --port PORT erase-region 0xE000 0x2000
```

Likewise, slowboot alone can be rewritten at `0x10000` (`slowboot.bin`). Only write images to the offsets listed in [PARTITIONS.md](PARTITIONS.md).

## Restoring your full backup

If you made the backup described in [INSTALL.md](INSTALL.md#4-back-up-the-whole-flash), writing it back restores the flash exactly as it was:

```
python3 -m esptool --chip esp32s3 --port PORT --baud 921600 write-flash --flash-mode keep --flash-freq keep --flash-size keep 0x0 cardputer-backup.bin
```

## If esptool cannot connect

Use the ESP32-S3's built-in **download mode**: switch the Cardputer off, hold **G0**, switch it on (or plug in USB), then release G0. The screen stays dark. This mode lives in the chip's ROM. slowphaseOS and slowboot never change it, never touch the bootloader and never write eFuses, so it remains available independently of them. That keeps the standard recovery route open; it is not a guarantee that every recovery attempt will succeed (a faulty cable or USB port, a damaged board or flash chip, or an interrupted write can still get in the way).

If the port still does not appear, try another USB cable (some only charge) and another USB port.
