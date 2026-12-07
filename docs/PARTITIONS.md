# Flash layout

slowphaseOS uses its own partition layout on the Cardputer ADV's 8 MB flash. It is **not** the layout used by Bruce's own releases or by M5Launcher, which is why installing writes the whole flash (see [INSTALL.md](INSTALL.md)).

Source: [`slowboot/slowboot_layout.csv`](../slowboot/slowboot_layout.csv). The binary table in each release (`partition-table.bin`) is built from it, and `tools/package.py` checks that the two match entry for entry.

| Offset | Size | Name | Type | Contents |
|---|---|---|---|---|
| `0x000000` | 32 KB | (bootloader) | | Stock ESP-IDF second-stage bootloader from the Arduino-ESP32 3.3.9 build, unmodified |
| `0x008000` | 4 KB | (partition table) | | The table below |
| `0x009000` | 20 KB | `nvs` | data, nvs | Non-volatile storage used by the Arduino core and Bruce |
| `0x00E000` | 8 KB | `otadata` | data, ota | Boot selection. Blank means "start the factory app" (slowboot) |
| `0x010000` | 640 KB | `slowboot` | app, factory | slowboot, the recovery and installer app |
| `0x0B0000` | 6,976 KB | `slowph` | app, ota_0 | slowphaseOS |
| `0x780000` | 448 KB | `spiffs` | data, spiffs | LittleFS: slowphaseOS settings, SSH known hosts and keys, saved SSH hosts |
| `0x7F0000` | 64 KB | `coredump` | data, coredump | Crash dump area |

The layout is contiguous and ends exactly at 8 MB (`0x800000`).

## Why this layout

- **slowboot** is the factory app, so the stock bootloader falls back to it whenever the boot selection is blank or a new slowphaseOS image fails its first start. Its 640 KB partition keeps the current build (about 70% full) under an 85% ceiling.
- **slowphaseOS** gets one large app slot (just under 7 MB; v0.1.0 uses about 66%). There is no second slot: two full images do not fit in 8 MB, so the previous and known-good images live on the SD card instead, and slowboot restores them from there.
- **NVS** and **otadata** stay at the usual Arduino offsets.

## Boot flow

1. The ROM loads the bootloader at `0x0`.
2. The bootloader reads `otadata`:
   - if it selects `slowph` and that image is valid (and has passed, or is going through, its first-start check), slowphaseOS starts
   - if it is blank or invalid, or the selected image failed its first-start check, the factory app (slowboot) starts
3. A fresh install leaves `otadata` blank, so the first start opens slowboot; **Start slowphaseOS** there selects the slowphaseOS partition.

The bootloader is built with app rollback enabled (Arduino-ESP32 3.3.9 configuration). slowphaseOS defers its "image is good" mark until its own health check passes. See [SLOWBOOT.md](SLOWBOOT.md).

## What writes where

| Component | Writes |
|---|---|
| slowphaseOS | `otadata` only, in two cases: selecting slowboot (Open slowboot, S at start-up) and marking a new image as good after its first-start check. It never writes an app partition. It also writes its own settings (NVS, LittleFS) as Bruce does. |
| slowboot | `otadata` (boot selection) and the `slowph` partition (install or restore, after checks and your confirmation), plus a small advisory install record on the SD card. Never NVS, LittleFS, the bootloader, the partition table or its own partition. |
| Neither | eFuses, the bootloader, the partition table. Changing the layout is only possible over USB. |

These rules are enforced by source checks in `tools/run-host-tests.sh` and `tests/slowboot/check_guards.py`.

## Coming from Bruce or M5Launcher

The full image overwrites everything, so the old firmware, its settings and Launcher are replaced. Keep the backup from [INSTALL.md](INSTALL.md#4-back-up-the-whole-flash) if you want to go back. Settings are not carried over.
