# Screenshots

The screenshots in this repository are rendered on a computer from the slowphaseOS and slowboot source code. They are not photographs, mock-ups or AI-generated images.

The hero image at the top of the README is a separate illustration, not a screenshot.

## TL;DR

```sh
bash tools/screenshots/render.sh --update release-v0.1.0
```

This builds the renderer, replays a scripted session on each screen and writes the PNG files to `docs/assets/screenshots/`. Add `--check` to compare against the committed screenshots instead of replacing them.

## How it works

The renderer in `tools/screenshots/` compiles the firmware's own drawing code for your computer instead of for the Cardputer:

- **The real firmware runs.** Each scene starts slowphaseOS with its own `setup()` and `loop()` from `slowphaseOS/src/main.cpp`, then presses keys the way the Cardputer ADV keyboard does. slowboot is rendered the same way from `slowboot/src/sb_main.cpp`.
- **The real display driver draws.** Drawing goes through the firmware's TFT_eSPI fork, fonts and icons. Its SPI output is decoded by a small ST7789 emulator (`host/st7789_emu.cpp`) that keeps the panel's frame memory, so every pixel is the RGB565 value the panel would receive.
- **Native resolution.** Frames are captured at 240 × 135 and saved as PNG files. `docs/assets/screenshots/native/` holds the 1:1 frames; `docs/assets/screenshots/` holds copies enlarged 3× with nearest-neighbour scaling, so pixels stay sharp.
- **Nothing on the device changes.** The renderer is a separate program on your computer. No firmware source was changed for it, and it adds nothing to the firmware's RAM or flash use.

The Firmware and slowboot screens go one step further: the application slot holds the actual `slowphaseOS.bin` from the update package, the package sits on an in-memory microSD card, and the firmware hashes it and checks its Ed25519 signatures with its own code. slowboot then reads the card exactly as the slowphaseOS scene left it.

## What is sample data

Some values cannot come from a computer, so the renderer supplies fixed, deterministic stand-ins:

| Shown on screen | Where it comes from |
| --- | --- |
| Clock (10:24 when the launcher first appears) | Fixed start time in `host/board_cardputer.cpp` |
| Battery (82%) | Fixed value in `host/board_cardputer.cpp` |
| Memory figures in Vitals | Sample values in `host/esp_heap_caps.h`, not measurements from a device |
| SSH host, user and terminal output | A fictional host on documentation addresses (RFC 5737) and a scripted transcript in `scenes.cpp`; no network is used |
| Saved SSH device key | A placeholder file; no key is generated or shown |
| Launcher layout and colour presets | A settings file written before start-up, as Config > Display & UI would save it |

Everything else (layout, text, colours, icons, menus, results, hashes and signature checks) is produced by the firmware code.

## Requirements

- macOS or Linux
- Python 3 (standard library only)
- A C++17 compiler: on macOS, the Xcode Command Line Tools (`xcode-select --install`); on Linux, `g++`
- The slowphaseOS library dependencies, downloaded once with PlatformIO:

```sh
pio pkg install -d slowphaseOS -e m5stack-cardputer
```

Building slowphaseOS with `bash tools/build.sh` also downloads them.

## Regenerating the screenshots

1. Build or download the signed SD update package for the version you want to show. It is the folder that holds `slowphaseOS.bin`, `slowphaseOS.bin.sha256`, `slowphaseOS.bin.sig` and `slowphaseOS.bin.sig2` (for example the `release-v0.1.0` folder written by `tools/package.py`).
2. From the repository folder, run:

```sh
bash tools/screenshots/render.sh --update release-v0.1.0
```

3. Check the new files in `docs/assets/screenshots/` before committing them.

Without `--update`, the renderer uses the unsigned build output in `slowphaseOS/.pio/build/m5stack-cardputer/firmware.bin`, and the Firmware screens show it as unsigned.

## Visual regression checks

After changing interface code, compare every screen with the committed ones:

```sh
bash tools/screenshots/render.sh --update release-v0.1.0 --check
```

The command lists each screen that changed, is new or is missing, and exits with an error if there is any difference. Rendering is deterministic: the same source and package always give identical frames.

## Scenes

| File | Screen |
| --- | --- |
| `boot.png` | Animated start-up logo |
| `launcher-01.png`, `launcher-02.png` | Launcher, Grid layout, pages 1 and 2 |
| `launcher-list.png` | Launcher, List layout |
| `lab-menu.png` | Lab |
| `lab-periodic-table.png` | Periodic table search |
| `lab-calculator.png` | Calculator |
| `lab-solver.png` | Ohm's law solver |
| `vitals.png` | Vitals, first page |
| `ssh-hosts.png`, `ssh.png` | Saved SSH hosts and a terminal session |
| `firmware-check.png`, `firmware-saved.png`, `firmware.png` | Config > Firmware: checking an update, saving a known-good copy, overview |
| `slowboot.png`, `slowboot-details.png` | slowboot main menu and details |
| `theme-cyan.png`, `theme-bruce.png` | Cyan and Bruce default colour presets |
| `classic.png` | Classic Bruce interface |

To add a scene, add an entry to `scenes()` in `tools/screenshots/scenes.cpp` (slowphaseOS) or `host/slowboot/slowboot_host.cpp` (slowboot). A scene is a list of steps: `key("down")`, `typeText("12")`, `idle(500)` (simulated milliseconds) and `shot("name")`. Keys are `up`, `down`, `left`, `right` (the `;` `.` `,` `/` keys), `ok`, `back`, `del`, `tab`, `char:x` and `fn:x`.

## Limitations

- Only code that draws is compiled. Hardware drivers, radio stacks, the web server and similar code are left out; `python3 tools/screenshots/build.py --verbose` lists every function and variable replaced by a stub (a stubbed function returns 0). Set `SCREENSHOT_TRACE=1` when running a scene to see which stubs were called.
- The WebUI is a set of web pages served to a browser, so it is not rendered here.
- Timing-dependent animation frames (the start-up logo) are captured at a fixed simulated time.
- The renderer has been run on Linux. It is written for macOS too (the system compiler and tools), but has not yet been run there.
