# Building slowphaseOS and slowboot

You can rebuild, modify, sign and install both components yourself. Nothing here depends on the original author: you sign your builds with your own key ([SIGNING.md](SIGNING.md)).

## Requirements

- **git**
- **Python 3.8 to 3.13**
- **PlatformIO Core 6.1.19** (`python3 -m pip install "platformio==6.1.19"`). Newer 6.1.x versions are likely to work but are not what the release was built with.
- **pyelftools** for the packaging checks (`python3 -m pip install pyelftools`)
- A **C/C++ compiler** for the host tests: clang or gcc (macOS: `xcode-select --install`; Debian/Ubuntu: `sudo apt install build-essential`; Windows: use WSL, or skip the host tests)
- About 6 GB of free disk space for the toolchain, framework and build files, and an internet connection for the first build

PlatformIO downloads everything else on the first build, pinned in the project files:

| Component | Version | Source |
|---|---|---|
| pioarduino platform-espressif32 | 55.03.39 | `slowphaseOS/platformio.ini`, `slowboot/platformio.ini` |
| Arduino-ESP32 core | 3.3.9 | from the platform |
| Arduino-ESP32 libraries (ESP-IDF 5.5.4 build, with exFAT) | `main_esp32-arduino-libs-20260826-181233` | `platform_packages` in both `platformio.ini` files |
| Xtensa toolchain | esp-elf 14.2.0 (20260121) | from the platform |
| esptool | 5.3.0 | from the platform |
| Libraries | exact versions and commits | `lib_deps` in `slowphaseOS/platformio.ini` |

## Get the source

```
git clone --recursive <repository URL> slowphaseOS-public
cd slowphaseOS-public
```

If you cloned without `--recursive`, run `git submodule update --init --recursive`. The build also tries to fetch missing submodules itself.

If you are working from the release's source archive instead of git, it already contains the submodules; see `SOURCE-README.txt` inside it.

## Build everything (macOS and Linux)

```
bash tools/build.sh
```

This:

1. builds slowphaseOS (`slowphaseOS/`, environment `m5stack-cardputer`) and slowboot (`slowboot/`, environment `cardputer-adv`)
2. runs the host tests (`tools/run-host-tests.sh`)
3. checks, signs and packages the release into `dist/v<version>/` (`tools/package.py`)
4. runs the packaged files through the firmware-store and slowboot code (release check)

Signing needs your private key. Without one, use `bash tools/build.sh --unsigned`: the images can then only be written over USB, because slowphaseOS refuses to stage and slowboot refuses to install unsigned images.

The first build takes a while (on a two-core machine roughly 15 minutes for slowphaseOS, under a minute for slowboot). Later builds are incremental.

## Build step by step (any system, including Windows)

```
cd slowphaseOS
pio run -e m5stack-cardputer
cd ../slowboot
pio run -e cardputer-adv
cd ..
python3 tools/package.py            # or: python3 tools/package.py --unsigned
```

On Windows use `python` instead of `python3`. The host tests are a bash script; run them from WSL or Git Bash (`bash tools/run-host-tests.sh dist/v0.1.0`) if you want them.

Build outputs:

- `slowphaseOS/.pio/build/m5stack-cardputer/firmware.bin` and `bootloader.bin`
- `slowboot/.pio/build/cardputer-adv/firmware.bin`, `bootloader.bin` and `partitions.bin` (the slowboot layout table)

Use the files from `dist/` for installing. The `firmware.factory.bin` and `Bruce-m5stack-cardputer.bin` files that the Bruce build scripts and the platform also produce use other layouts and are **not** suitable for the slowphaseOS layout.

## What `tools/package.py` checks

- both app images: ESP image structure, XOR checksum and appended SHA-256, ESP32-S3 chip id, the identity marker and version
- both images contain exactly the public key from `slowphaseOS/include/slowphase_release_key.h`
- the bootloaders from both builds are identical, and the header says 8 MB flash
- the built partition table matches `slowboot/slowboot_layout.csv` (including its MD5 entry), the layout is contiguous to 8 MB, slowphaseOS fits its partition and slowboot stays under 85% of its partition
- slowphaseOS's static RAM ends below the 64 KiB Wi-Fi SDR bank, and slowboot links its installer
- signatures are created and then verified, and their fields (type, target, protocol, version, minimum slot) are as expected

It then writes the release files described in [FIRMWARE-FORMATS.md](FIRMWARE-FORMATS.md), including the full 8 MB image.

## Release archives

`bash tools/source-archives.sh` (after packaging, with everything committed) adds the complete corresponding source to `dist/v<version>/`: the repository with its submodules, and the exact library sources the build used. It then rewrites `SHA256SUMS`. If you distribute binaries, the AGPL requires you to offer the corresponding source; these two archives are a convenient way to do it.

## Making changes

- slowphaseOS's own code is mostly in `slowphaseOS/src/modules/slowphase/` (interface, Vitals, SSH, firmware store, signatures, first-start check), `slowphaseOS/src/modules/lab/` (Lab) and the changed Bruce files listed in [CHANGELOG.md](../CHANGELOG.md).
- slowboot is `slowboot/src/`. It shares the firmware-store and signature sources with slowphaseOS.
- The version numbers are in `slowphaseOS/include/slowphase_version.h` and `slowboot/src/sb_version.h`. Raise the slowphaseOS version for every build you intend to install through slowboot, so you can tell builds apart.
- The menu order is stored by app name. New apps should be appended to `NAMES` in `slowphaseOS/src/core/menu_order.h` (a host test checks every home-screen app is listed).
- Keep slowphaseOS free of flash writes other than the two `otadata` writes it already has, and keep slowboot's writes inside `sb_bootsel.cpp` and `sb_install.cpp`; the host tests enforce this.

## Installing your build

- **First time, or with a different key:** write `dist/v<version>/slowphaseOS-v<version>-full-8MB.bin` over USB as in [INSTALL.md](INSTALL.md). That installs your slowboot and slowphaseOS, both trusting your key.
- **Later updates:** put your signed `slowphaseOS.bin`, `.sha256`, `.sig` and `.sig2` in `/slowphase/firmware/incoming/` on the SD card (or upload them through the WebUI) and use Config: Firmware: Stage incoming, then Install.

## Reproducibility

The build is pinned as far as practical: platform, framework package, toolchain and every library are fixed to exact versions or commits, web assets are embedded without an online minifier, and the packaging is deterministic for given build outputs.

Byte-identical rebuilds are still not guaranteed. The build embeds the current year (`pre_build_current_year.py`), and the compiler toolchain differs between host operating systems. The v0.1.0 release was built on Linux (x86_64) with Python 3.13 and PlatformIO 6.1.19; its `build-info.json` lists the source commit. To compare your build with the release, compare sizes and behaviour rather than hashes, or rebuild on a similar Linux system.

## Bruce's other boards

The `slowphaseOS/` tree still contains Bruce's definitions for many other boards. They are not supported, have not been built with the slowphaseOS changes and may not compile.
