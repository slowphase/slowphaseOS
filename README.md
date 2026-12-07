# slowphaseOS

slowphaseOS is a personal firmware for the **M5Stack Cardputer ADV**, built on [Bruce](https://github.com/BruceDevices/firmware) 1.17. It keeps most of Bruce's tools, adds a new interface and a handful of apps of its own, tunes memory use for a board with no PSRAM, and comes with **slowboot**, a small recovery environment that installs signed updates from the SD card and can roll back a bad one.

This repository is a snapshot of that personal project, shared in case it is useful to someone else. It is not an actively maintained alternative to Bruce. Public releases will be infrequent, there is no public roadmap, and support is not guaranteed. Forks and modifications are welcome under the licence.

> **Pre-release.** The source behind v0.1.0 was used on real hardware, but the exact v0.1.0 binaries have **not** been tested on a physical device. Make a full flash backup before installing (see [docs/INSTALL.md](docs/INSTALL.md)).

---

## What makes it different

### The Lab app

A set of science classroom tools, written for the Australian Curriculum up to Year 10:

- **Timing**: stopwatch, countdown, interval timer, pendulum calculator
- **Calculator**: calculator, statistics (mean, sample standard deviation, range, half-range uncertainty), percentage error, uncertainty
- **Conversions**: length, temperature, pressure, energy, speed, mass, volume, density and time, SI prefixes, wavelength and frequency (with photon energy and spectrum region)
- **Reference**: searchable periodic table, constants, equations, EM spectrum, common ions, solubility rules
- **Random**: random numbers, pick without repeats (for choosing students), coin toss, dice
- **Practical**: molar mass from a formula (for example `CuSO4.5H2O`), and solvers for moles, concentration, dilution, density, Ohm's law, electrical power, resistors in series and parallel, momentum, kinetic and potential energy, speed, force and wave speed

Numbers are shown as plain decimals wherever they fit, with `x10^` only when they would not.

### Interface

- A launcher with a 4 x 2 icon grid (or a list), compact header with clock and battery, and page dots
- **Customisable menu order** (Config: Display & UI: Menu Order), so the apps you use most come first
- A consistent violet and lilac look across slowphaseOS's own screens and Bruce's shared menus, keyboard, file browser and messages, using the built-in GLCD font at sizes chosen for the 240 x 135 screen
- Long menu labels scroll sideways instead of dropping to a tiny font
- Colour presets (slowphase Violet, Cyan, Bruce default) plus RGB565 entry; a "Classic (Bruce)" UI style is still available
- Menus stay open after an app quits, so you can run several tools from the same menu
- An animated boot logo (any key skips it)

### Vitals and Power

- **Vitals**: free and lowest-ever RAM, largest free block, largest DMA-capable block, Wi-Fi state and radio mode, app slot usage, a per-stage memory trace and a per-app low-water table (optionally saved to the SD card as CSV)
- **Power**: Sleep, Restart and Deep Sleep (wakes on G0)

### Memory management for a board without PSRAM

The Cardputer ADV has 8 MB of flash but no PSRAM, so Wi-Fi, Bluetooth and SSH compete for internal RAM.

- **Bluetooth sessions**: Bruce keeps a 64 KiB RAM bank reserved for its Wi-Fi SDR feature. slowphaseOS gives that bank to the general heap on a normal start (more room for Wi-Fi, the WebUI and SSH) and, when memory is too fragmented for Bluetooth, offers a one-off **Restart for BLE** as you open it. In a Bluetooth session the bank becomes a radio-only memory pool that ordinary allocations cannot fragment, so several Bluetooth apps can run one after another without another restart.
- **SDR on request**: WiFi: Enable SDR once restarts with the SDR bank kept for that one session; the next start is normal again.
- Smaller fixes for leaks and fragmentation in the clock, settings save and file copy paths.

### SSH

SSH has its own app: saved hosts (passwords are never stored), host key verification with a first-use fingerprint and a warning when a key changes, an on-device Ed25519 key for key login, three quick commands per host, and terminal keys (Ctrl combinations, arrows and Esc are sent to the remote shell, so its own history and shortcuts work). It is a line-oriented terminal; full-screen programs such as `nano` or `htop` are not expected to work.

### WebUI and firmware management

- Bruce's WebUI file manager, renamed to `slowphase.local` with default login `admin` / `slowphase` (change it with the WebUI's "Change WebUI Credentials" button)
- A `/firmware` page in the WebUI uploads an update package to the SD card
- **Config: Firmware**: check and stage an update, save the running firmware as known-good, install the staged update through slowboot, verify the SD copies and arm a one-off rollback test

### slowboot: signed installation and recovery

slowboot is a separate, small app in the factory partition. It never runs on a normal start, and it has no Wi-Fi, no WebUI and no apps. It:

- installs a staged slowphaseOS update from the SD card, but only when the update and a known-good copy both carry valid Ed25519 signatures from the release key compiled into the firmware
- writes only the slowphaseOS partition, reads it back and compares it with the signed SHA-256 before activating it
- lets slowphaseOS prove itself on its first start: if the new firmware does not reach the menu and pass a short health check within 60 seconds, the stock ESP-IDF bootloader rolls back and slowboot offers to restore the known-good copy
- reconstructs what happened from the flash itself after a power cut, and never retries an install on its own

You can enter it from Config: Firmware: Open slowboot, by holding **S** while slowphaseOS starts, or over USB by erasing the boot selection. The stock bootloader, USB download mode and full-flash recovery with standard tools are untouched; nothing in slowphaseOS or slowboot writes eFuses.

See [docs/SLOWBOOT.md](docs/SLOWBOOT.md) for how it works.

---

## What is included from Bruce, and what is not

slowphaseOS keeps Bruce 1.17's Wi-Fi, Bluetooth, sub-GHz (RF, including the M5Stack Cap CC1101), RFID/NFC, IR, NRF24, Files, Clock, Others, Wire Tools and JS interpreter features as built for the Cardputer.

Removed: **LoRa, FM radio, GPS and Ethernet** (not used with this board). The Launcher-based install flow is replaced by slowboot and its own partition layout.

Like Bruce, many of these tools are for security testing. Only use them on equipment and networks you own or are authorised to test, and follow the laws where you live.

## Hardware

Officially supported: **M5Stack Cardputer ADV** (ESP32-S3, 8 MB flash, no PSRAM). Other boards are not supported, even though the Bruce sources for them are still in the tree.

## Installing

Download the release files and follow **[docs/INSTALL.md](docs/INSTALL.md)**. It covers macOS, Windows and Linux with the standard `esptool`, making a full backup first, the custom partition layout, SD card preparation, saving a known-good copy, updates and USB recovery.

## Building and modifying

- [docs/BUILDING.md](docs/BUILDING.md): build both components and the release files
- [docs/SIGNING.md](docs/SIGNING.md): create your own signing key and sign your own builds (you do not need anyone else's key)
- [docs/PARTITIONS.md](docs/PARTITIONS.md): flash layout
- [docs/RECOVERY.md](docs/RECOVERY.md): getting back to a working device
- [CHANGELOG.md](CHANGELOG.md), [SECURITY.md](SECURITY.md), [CREDITS.md](CREDITS.md)

## Licence

slowphaseOS and slowboot are licensed under the **GNU Affero General Public License v3.0 or later** ([LICENSE](LICENSE)), the same licence as Bruce, which they are derived from. Third-party code keeps its own notices; see [CREDITS.md](CREDITS.md) and [slowphaseOS/THIRD_PARTY.md](slowphaseOS/THIRD_PARTY.md).

The software is provided as is, without warranty of any kind. You use it, and anything you do with it, at your own risk.
