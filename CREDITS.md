# Credits and third-party notices

slowphaseOS stands almost entirely on other people's work. Thank you to everyone below.

## Bruce

slowphaseOS is a fork of **[Bruce](https://github.com/BruceDevices/firmware) 1.17** (upstream commit `2b6ba4d490bfcf94ce2574c6154537dbd5838c3d`), licensed under the GNU Affero General Public License v3.0 or later. Bruce's own acknowledgements, feature list and disclaimer are kept in [`slowphaseOS/README-BRUCE.md`](slowphaseOS/README-BRUCE.md), and its third-party attribution for derived RF, NFC and RFID code (including code derived from the Flipper Zero firmware and other projects) is in [`slowphaseOS/THIRD_PARTY.md`](slowphaseOS/THIRD_PARTY.md). All upstream copyright notices in the source files are preserved.

Bruce in turn credits, among others, @bmorcelli, @IncursioHack, @Luidiblu, @eadmaster, @rennancockles, @7h30th3r0n3, @Tawank, @geo-tp, @pablonymous, Smoochiee and TH3_KR4K3N, and builds on ESP32Marauder, M5Launcher, Evil-M5Project and M5Stick-Nemo.

slowboot reuses Bruce's display driver fork and board definitions. It contains no M5Launcher code.

## Frameworks and tools (downloaded by PlatformIO at build time)

| Component | Licence |
|---|---|
| [pioarduino platform-espressif32](https://github.com/pioarduino/platform-espressif32) | Apache-2.0 |
| [Arduino-ESP32](https://github.com/espressif/arduino-esp32) 3.3.9 | LGPL-2.1 |
| [ESP-IDF](https://github.com/espressif/esp-idf) 5.5.4 (prebuilt libraries and bootloader, via the [esp32-arduino-lib-builder](https://github.com/bmorcelli/esp32-arduino-lib-builder) build used by Bruce) | Apache-2.0 (and component licences) |
| Espressif Xtensa toolchain (GCC) | GPL-3.0 with runtime exception |
| [esptool](https://github.com/espressif/esptool) | GPL-2.0-or-later |
| [PlatformIO Core](https://github.com/platformio/platformio-core), [SCons](https://scons.org) | Apache-2.0, MIT |

## Libraries

The exact versions and commits are pinned in [`slowphaseOS/platformio.ini`](slowphaseOS/platformio.ini). The release's library archive contains the exact library sources used for the v0.1.0 build, each with its own licence file, which is authoritative. Licences as stated by each library:

| Library | Licence |
|---|---|
| ArduinoJson, FastLED, RadioLib, SimpleCLI, BER-TLV, ESP32Time, ESP32-PsRamFS, FFT, mquickjs | MIT |
| NimBLE-Arduino, AnimatedGIF, PNGdec | Apache-2.0 |
| LibSSH-ESP32, ESPAsyncWebServer, AsyncTCP, IRremoteESP8266, Arduino_MFRC522v2 | LGPL-2.1 |
| ESP8266Audio, RF24 | GPL-3.0 / GPL-2.0 |
| ESP-ChameleonUltra, ESP-Amiibolink, ESP-PN532BLE, ESP-PN532-UART, ESP-PN532Killer | AGPL-3.0 |
| WireGuard-ESP32 | ISC (with BSD-licensed parts) |
| Adafruit GFX, Adafruit SH110X, Adafruit Si4713, Adafruit TCA8418, Adafruit BusIO, Adafruit PN532 (Bruce forks) | BSD |
| JPEGDecoder, SmartRC-CC1101-Driver-Lib, NTPClient, Time, TinyGPSPlus, OneWire, ESP8266SAM | see each library (various permissive or LGPL terms) |
| ST25R3916-fork, NFC-RFAL-fork | STMicroelectronics SLA0052 software licence agreement |

Libraries vendored in this repository: TFT_eSPI (Bodmer, FreeBSD and MIT notices in `slowphaseOS/lib/TFT_eSPI`), Bruce's other `slowphaseOS/lib/` folders, and Adafruit TCA8418 1.0.2 (BSD) in `slowboot/lib/Adafruit_TCA8418`. Git submodules: DisplayDrivers, SensorLib, XPowersLib, ESP32_Button, RotaryEncoder, Adafruit-PN532 and Adafruit-BusIO (see `.gitmodules`; each carries its own licence).

**Note on the STMicroelectronics libraries.** Bruce 1.17 links two NFC libraries published by STMicroelectronics under its SLA0052 licence, which has its own conditions. slowphaseOS inherits this from Bruce unchanged and has not resolved how those terms interact with the AGPL; if this matters for your use, read the licence files in those libraries.

## Algorithms and references

- Ed25519 signatures: RFC 8032. The firmware verifier (`fw_ed25519.cpp`) follows the structure of the public-domain TweetNaCl implementation; the signing tool follows the RFC 8032 reference code. libssh's reference Ed25519 is used only in host tests, as an independent signer.
- Periodic table data: IUPAC standard atomic weights, rounded as is usual in Australian school science.

## slowphaseOS

slowphaseOS changes and slowboot: Copyright (C) 2026 the slowphaseOS contributors, licensed under the GNU Affero General Public License v3.0 or later.
