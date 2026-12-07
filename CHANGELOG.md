# Changelog

Public releases use their own version numbers. They are snapshots of a personal project and will be infrequent.

## v0.1.0 (pre-release)

First public release: slowphaseOS 0.1.0 with slowboot 0.1.0, for the M5Stack Cardputer ADV.

**Testing status.** This release is built from the source of the author's private slowphaseOS 0.0.36 and slowboot 0.3.0, which were installed and used on a Cardputer ADV, including a real install through slowboot with first-start validation, and a deliberately failed first start followed by rollback and Restore known-good. The public source differs from that baseline only as listed below. The exact v0.1.0 binaries have **not** been run on hardware; they have been checked with the host tests and the release check described in [docs/BUILDING.md](docs/BUILDING.md). The stock bootloader and the partition table in this release are byte-identical to the ones used on that hardware.

### Changes from the private baseline (slowphaseOS 0.0.36, slowboot 0.3.0)

- **Removed a private app** that only worked with the author's own server (its source, menu entry, icon and data), and the preset SSH host that pointed at that server. The SSH app now starts with an empty host list.
- **New signing key** for the public edition (key id `08ef876e6d9daae1`). Builds trust only this key; the private key is not shared with the private builds.
- **Versions:** slowphaseOS 0.1.0 (was 0.0.36) and slowboot 0.1.0 (was 0.3.0).
- **slowboot:** long screen titles no longer run into the version text in the header (the version switches to a short form when needed); messages that referred to the author's own recovery scripts now refer to USB recovery.
- **Build:** slowboot's assert messages no longer contain the build machine's folder names (`-fmacro-prefix-map`); every library is pinned to the exact version or commit the baseline was built with; web assets are always embedded without Bruce's online minifier (set `BRUCE_ONLINE_MINIFY=1` to use it); submodules are declared at the repository root.
- **Comments only:** personal notes and references to private documents replaced with references to the public docs; attribution for the TweetNaCl-derived Ed25519 verifier.
- **New in the repository:** documentation, `tools/build.sh`, `tools/package.py`, `tools/source-archives.sh`, `tools/run-host-tests.sh`, a public signing tool (`tools/slowsign.py`, with a separate default key folder and a `verify` command), a release check that runs the real release files through the firmware-store and slowboot code, and a slowboot header-layout test.

The ENV monitor that appears in the author's notes was only ever a plan; it does not exist in the code, so there is nothing to include.

### What slowphaseOS adds to Bruce 1.17

- **Interface:** slowphaseUI (palette, GLCD font sizes, shared screen pieces), grid and list launcher with icons, customisable menu order, scrolling labels, colour presets and RGB565 entry, "Classic (Bruce)" style option, menus that stay open after an app quits, boot logo
- **Apps:** Lab (science classroom tools), Vitals (memory and app-slot readouts, trace, per-app lows), Power, a dedicated SSH app
- **Memory:** Wi-Fi SDR bank given to the heap on a normal start; one-shot Bluetooth sessions with a radio-only memory pool; one-shot SDR sessions; fixes in clock, settings save and file copy paths
- **IR:** Esc goes back exactly one level and the file list keeps its position
- **Firmware management:** signed SD/WebUI updates, known-good copies, install through slowboot, first-start validation and rollback, rollback test
- **WebUI:** `slowphase.local`, default login `admin` / `slowphase`, firmware upload page
- **Removed:** LoRa, FM, GPS and Ethernet menus and code; Bruce's Carousel launcher; the M5Launcher-based layout (replaced by the slowboot layout)
- **slowboot:** new recovery and installer app in the factory partition

The full list of changed files relative to Bruce 1.17 can be reproduced by comparing `slowphaseOS/` with Bruce's `1.17` source.
