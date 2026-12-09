# Security

slowphaseOS is a personal project shared as is. There is no security support commitment and no guaranteed response time.

## Reporting a problem

- If the repository has GitHub's private vulnerability reporting switched on (Security tab: "Report a vulnerability"), please use it for anything that could put users at risk.
- Otherwise, open an issue that describes the problem in general terms, without exploit details, and ask for a private channel.
- Problems in Bruce itself are best reported to the [Bruce project](https://github.com/BruceDevices/firmware).

## What the signatures protect, and what they do not

**Protected:** the update path through the device. slowphaseOS only stages, and slowboot only installs or restores, images signed with the Ed25519 key compiled into the firmware (`slowphaseOS/include/slowphase_release_key.h`). A file uploaded through the WebUI or copied to the SD card that is unsigned, signed with another key, built for another board or type of image, or altered in any way is refused before anything is written to flash. slowboot also re-checks everything immediately before writing and reads the result back.

**Not protected, by design:**

- **USB access.** Secure Boot and flash encryption are not enabled, and slowphaseOS and slowboot never write eFuses. Anyone with the device and a USB cable can read the whole flash (including saved Wi-Fi passwords and settings) and write any firmware. This keeps the standard USB recovery tools usable; treat physical access as full access.
- **Data at rest.** Settings, saved Wi-Fi networks, the WebUI login, saved SSH hosts and the device SSH key are stored unencrypted in flash (NVS and LittleFS). Flash backups therefore contain them too: keep backups private.
- **The WebUI** uses plain HTTP on the local network with a username and password (default `admin` / `slowphase`; change it). Only start it on networks you trust, and stop it when you are done.
- **SSH** verifies host keys (first-use fingerprint, warning on change) and never stores passwords. The terminal is a small line-oriented client, not a hardened one.
- **Bruce's tools** include deliberately offensive functions (Wi-Fi, Bluetooth, sub-GHz, IR, NFC). Use them only where you are allowed to.

## Keys

- The private key for the official releases is not in this repository and never has been.
- Your own key lives in `~/.slowphaseOS/signing-key/` by default (see [docs/SIGNING.md](docs/SIGNING.md)). Anyone who has it can sign firmware your devices will accept.
- If a signing key is ever exposed, devices trusting it should be re-flashed over USB with builds trusting a new key.

## Known limitations

- The exact v0.1.0 binaries have not been tested on hardware (see [CHANGELOG.md](CHANGELOG.md)).
- Power loss during a slowboot install has been analysed and host-tested but not tested on hardware. Standard USB recovery remains available independently of slowphaseOS and slowboot ([docs/RECOVERY.md](docs/RECOVERY.md)).
- The stock bootloader skips the first-start check after waking from deep sleep; slowphaseOS therefore blocks Deep Sleep until a new image has validated itself.
