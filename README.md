<p align="center">
  <img src="docs/assets/hero.png" alt="Illustration: slowphaseOS, Cardputer ADV firmware. A pocket computer, reimagined. Built on Bruce. Tailored for the ADV. Beside the text, a Cardputer ADV showing the launcher.">
</p>

# slowphaseOS

**A pocket computer, reimagined.**

*Built on Bruce. Tailored for the ADV.*

slowphaseOS is a personal firmware project for the **M5Stack Cardputer ADV**, built on [Bruce 1.17](https://github.com/BruceDevices/firmware) and adapted for everyday use, scientific work and experimentation.

It combines a redesigned interface, a comprehensive science toolkit, an SSH terminal, system diagnostics and memory management tailored to the Cardputer ADV. Firmware updates and recovery are handled by **slowboot**, a dedicated, signature-verifying recovery environment.

Originally developed for personal use, slowphaseOS is shared with the community in the hope that others might find it useful. It is an independent hobby project, with occasional releases, no fixed development roadmap and no guarantee of ongoing support.

> **Pre-release:** The predecessors of v0.1.0 have been tested on physical hardware, but the exact v0.1.0 release binaries have not. Make a full flash backup before installing. See the [installation guide](docs/INSTALL.md) for details.

## At a glance

| Feature | Description |
| --- | --- |
| Interface | Customisable launcher and a consistent violet and lilac interface |
| Lab | Scientific calculators, equation solvers, reference tables and classroom tools |
| SSH | Pocket terminal with saved hosts and key-based authentication |
| Vitals | System diagnostics and detailed memory monitoring |
| Memory | RAM management tailored to hardware without PSRAM |
| WebUI | Browser-based file management and firmware upload |
| slowboot | Signed firmware updates and dedicated recovery |
| Bruce | Retained functionality from Bruce 1.17, adapted for the ADV |

## Interface

slowphaseOS introduces a unified visual identity designed around the Cardputer ADV's 240 × 135 pixel display.

The interface prioritises readability, consistency and efficient keyboard navigation rather than decorative complexity.

<p align="center">
  <img src="docs/assets/screenshots/launcher-01.png" width="49%" alt="Launcher, page 1: a 4 by 2 grid of violet app tiles (SSH, Vitals, Lab, WiFi, BLE, RF, NRF24, IR) under a header with the clock and battery level.">
  <img src="docs/assets/screenshots/launcher-02.png" width="49%" alt="Launcher, page 2: RFID, Files, JS, Clock, Others, Wire Tool, Config and Power tiles.">
</p>

- Two-page launcher with a 4 × 2 icon grid or traditional list view (a fresh installation starts in the list view; choose the grid in Config > Display & UI > Menu Layout)
- Customisable application order
- Compact status header with clock and battery information
- Consistent styling across native applications and shared Bruce menus
- Horizontally scrolling labels rather than excessively small text
- Menus that remain open after exiting an application
- slowphase Violet, Cyan, Bruce and further colour presets
- Custom RGB565 colours
- Optional Classic Bruce interface
- Animated startup logo, skippable with any key

## Lab

Lab is an offline science toolkit originally developed by a secondary science teacher for classroom and practical use.

Designed around the Australian Curriculum up to Year 10, it brings together scientific calculations, reference material and experimental tools in one pocket-sized application.

<p align="center">
  <img src="docs/assets/screenshots/lab-menu.png" width="32%" alt="Lab menu listing Timing, Calculator, Conversions, Reference and Random.">
  <img src="docs/assets/screenshots/lab-periodic-table.png" width="32%" alt="Periodic table search for 'ca', listing carbon, calcium, cadmium and caesium with their atomic numbers.">
  <img src="docs/assets/screenshots/lab-solver.png" width="32%" alt="Ohm's law solver: with V = 12 V and I = 0.5 A entered, R is worked out as 24 ohm.">
</p>

| Category | Tools |
| --- | --- |
| Timing | Stopwatch, countdown, interval timer, pendulum calculator |
| Calculator | Calculator, statistics, percentage error and uncertainty |
| Conversions | SI prefixes, scientific units, wavelength, frequency and photon energy |
| Reference | Searchable periodic table, constants, equations, electromagnetic spectrum, common ions and solubility rules |
| Random | Random numbers, selection without repeats, coin toss and dice |
| Practical | Molar mass calculator and scientific equation solvers |

The practical toolkit includes solvers for:

- Moles, concentration and dilution
- Density
- Ohm's law and electrical power
- Resistors in series and parallel
- Momentum and force
- Kinetic and gravitational potential energy
- Speed and wave speed

The molar mass calculator accepts chemical formulae, including hydrated compounds such as `CuSO4.5H2O`.

Statistical tools include the mean, sample standard deviation, range and half-range uncertainty.

Numerical results are displayed as ordinary decimals wherever possible, with scientific notation used when necessary.

## SSH

A lightweight SSH terminal makes the Cardputer ADV useful as a portable interface for servers and other remote systems.

<p align="center">
  <img src="docs/assets/screenshots/ssh.png" width="49%" alt="SSH terminal session with a fictional host, lab-pi, showing uptime, ls and a sensor script's temperature, humidity and pressure readings.">
</p>

- Saved host profiles
- Password and Ed25519 key authentication
- On-device key generation
- Host key verification and fingerprint checking
- Warnings when a saved host key changes, and the connection is refused
- Three configurable quick commands per host
- Support for terminal control keys, arrows and Escape
- Remote shell history and shortcuts

Passwords are never stored.

The SSH client is designed for command-line interaction. Full-screen terminal applications such as `nano` and `htop` are not expected to work.

## Vitals and power management

Vitals provides a closer look at what is happening inside the Cardputer ADV.

<p align="center">
  <img src="docs/assets/screenshots/vitals.png" width="49%" alt="Vitals, first page: free internal RAM in large figures, with the low since boot, largest block, largest DMA block, Wi-Fi state and radio mode below.">
</p>

Available diagnostics include:

- Free internal RAM and historical minimum
- Largest contiguous free memory block
- Largest DMA-capable memory block
- Wi-Fi state and radio mode
- Firmware partition utilisation
- Per-stage memory traces
- Per-application memory low-water measurements
- Optional CSV export to the microSD card

Power management includes Sleep, Deep Sleep and Restart.

Deep Sleep can be exited using the G0 button.

## Memory management

The Cardputer ADV has 8 MB of flash but no PSRAM. Applications such as SSH, Wi-Fi, the WebUI and Bluetooth must therefore share a limited pool of internal memory.

slowphaseOS adapts Bruce's memory management to make more effective use of the available hardware.

Under normal operation, the 64 KiB memory bank reserved for Wi-Fi SDR is made available to the general heap, providing additional headroom for networking and everyday applications.

Dedicated Bluetooth sessions provide a protected radio memory pool when required. If memory fragmentation prevents Bluetooth from starting, slowphaseOS offers a restart into this session mode.

Wi-Fi SDR remains available through a dedicated, temporary session.

Additional changes address memory leaks and fragmentation in selected settings, clock and file management routines.

The aim is not to eliminate the hardware's limitations, but to work within them more effectively.

## WebUI

The inherited Bruce WebUI provides browser-based access to files and device management.

slowphaseOS extends it with a firmware upload page, which copies a signed update package (`slowphaseOS.bin` and its `.sha256`, `.sig` and `.sig2` files) to the microSD card. Nothing is installed from the browser.

The update is then completed on the Cardputer, in Config > Firmware:

- Checking and staging firmware updates
- Saving the running firmware as a known-good recovery image
- Verifying stored firmware copies
- Installing staged updates through slowboot

The WebUI is accessible at `slowphase.local` where local hostname resolution is supported, and the upload page at `slowphase.local/firmware`.

Change the default WebUI credentials before use.

## slowboot

**A dedicated recovery environment for slowphaseOS.**

slowboot replaces the Launcher-based firmware installation workflow with a small, independent recovery application.

It occupies its own factory partition and remains separate from the main firmware. During normal operation, the Cardputer ADV boots directly into slowphaseOS without passing through slowboot.

slowboot contains no networking, WebUI or general-purpose applications.

Its responsibilities are deliberately limited to firmware installation, verification and recovery.

<p align="center">
  <img src="docs/assets/screenshots/slowboot.png" width="49%" alt="slowboot main menu, headed 'slowphaseOS is installed': the layout, installed version 0.1.0, no staged update and a known-good copy signed with the release key, above the options Start slowphaseOS, Verify SD copies, Partition table and Details.">
  <img src="docs/assets/screenshots/firmware.png" width="49%" alt="Firmware screen in slowphaseOS: running 0.1.0, known-good 0.1.0 signed, status 'running is known-good', nothing staged, above the options Check incoming, Stage incoming and Verify SD copies.">
</p>

### Update and recovery features

- Ed25519 signature verification
- SHA-256 firmware integrity checks
- Validation of firmware identity and partition compatibility
- Verification of a signed known-good image before installation
- Independent verification of firmware written to flash
- First-boot health checks
- Automatic fallback to slowboot following a failed firmware trial
- User-confirmed restoration of a signed known-good firmware image
- Recovery state reconstruction following interrupted updates

slowboot never automatically retries an interrupted or failed installation.

The standard ESP-IDF bootloader and USB recovery mechanisms remain available. Neither slowphaseOS nor slowboot writes eFuses.

The exact v0.1.0 binaries and some physical power-loss scenarios remain untested on hardware.

For technical details, see the [slowboot design documentation](docs/SLOWBOOT.md).

## Screenshots

The screenshots above are rendered on a computer from the slowphaseOS and slowboot source code, using the firmware's own drawing code, fonts and icons at the native 240 × 135 resolution (shown enlarged 3×). The clock, battery level, memory figures and SSH session are sample data, and the SSH host is fictional. The hero image is an illustration.

The full set, including the list launcher, calculator, colour presets and the Classic Bruce interface, is in [docs/assets/screenshots](docs/assets/screenshots). See [docs/SCREENSHOTS.md](docs/SCREENSHOTS.md) for how they are made and how to regenerate them.

## Relationship with Bruce

slowphaseOS is derived from Bruce 1.17 and retains much of its functionality, including:

- Wi-Fi and Bluetooth utilities
- Sub-GHz RF and supported CC1101 hardware
- RFID and NFC
- Infrared
- NRF24
- File management
- Clock
- Wire Tools
- JavaScript interpreter
- Other inherited utilities

LoRa, FM radio, GPS and Ethernet have been removed from this build.

slowphaseOS is not intended to replace Bruce as a general-purpose firmware project. Its development is focused on personal requirements and the capabilities of the Cardputer ADV.

Many inherited tools are intended for security testing. Only use them on devices and networks you own or are authorised to test, and comply with applicable laws.

## Hardware

| Specification | Details |
| --- | --- |
| Supported device | M5Stack Cardputer ADV |
| Microcontroller | ESP32-S3 |
| Flash | 8 MB |
| PSRAM | None |
| Display | 240 × 135 pixels |
| Storage | microSD |

The M5Stack Cardputer ADV is the only supported device.

Although inherited Bruce source code for other hardware remains in the repository, those devices are not supported by slowphaseOS.

## Installation

See the **[installation guide](docs/INSTALL.md)** before flashing slowphaseOS.

The guide covers:

- Full flash backup
- Installation on macOS, Windows and Linux
- The custom partition layout
- microSD card preparation
- Creating a known-good recovery image
- Firmware updates
- USB recovery

Firmware packages will be available through [GitHub Releases](https://github.com/slowphase/slowphaseOS/releases).

Always make a full backup before installing.

## Building from source

slowphaseOS and slowboot can be built from the included source code.

Users maintaining their own builds can generate their own signing keys and sign their firmware independently.

See the [building guide](docs/BUILDING.md) and [signing guide](docs/SIGNING.md) for details.

## Documentation

| Document | Contents |
| --- | --- |
| [Installation](docs/INSTALL.md) | Initial installation and configuration |
| [Building](docs/BUILDING.md) | Building both firmware components |
| [Signing](docs/SIGNING.md) | Firmware signing and key management |
| [slowboot](docs/SLOWBOOT.md) | Recovery architecture and update process |
| [Partitions](docs/PARTITIONS.md) | Flash layout |
| [Recovery](docs/RECOVERY.md) | Restoring a working device |
| [Firmware formats](docs/FIRMWARE-FORMATS.md) | Firmware package formats |
| [Screenshots](docs/SCREENSHOTS.md) | How the screenshots are rendered from source |
| [Changelog](CHANGELOG.md) | Changes between releases |
| [Security](SECURITY.md) | Security information |
| [Credits](CREDITS.md) | Upstream projects and contributors |

## Project philosophy

slowphaseOS is built around a few simple ideas:

- Make the Cardputer useful beyond its original purpose.
- Prioritise readability and practical functionality.
- Respect the limitations of the hardware.
- Keep firmware recovery independent and predictable.
- Share the work without promising a permanent development commitment.

## Credits

slowphaseOS would not exist without [Bruce](https://github.com/BruceDevices/firmware) and the work of its developers and contributors.

Thanks also to M5Stack and the wider open-source embedded systems community.

slowphaseOS is an independent project. It is not affiliated with or endorsed by M5Stack or the Bruce project.

See [CREDITS.md](CREDITS.md) and [THIRD_PARTY.md](slowphaseOS/THIRD_PARTY.md) for attribution and third-party notices.

## Licence

slowphaseOS and slowboot are licensed under the **GNU Affero General Public License v3.0 or later**, consistent with their Bruce origins.

See [LICENSE](LICENSE) for the full licence.

The software is provided as is, without warranty of any kind. Use is entirely at your own risk.
