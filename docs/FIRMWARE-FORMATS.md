# Firmware files and the SD card store

All files are plain text unless stated otherwise. Parsers are strict: unknown or out-of-order fields in signature files make them invalid.

## Release files

| File | What it is |
|---|---|
| `slowphaseOS.bin` | ESP32-S3 app image (ESP-IDF format with appended SHA-256) for the `slowph` (ota_0) partition |
| `slowphaseOS.bin.sha256` | `<sha256 hex>  slowphaseOS.bin` |
| `slowphaseOS.bin.sig` | format 1 signature (needed by slowphaseOS to stage) |
| `slowphaseOS.bin.sig2` | format 2 signature (needed by slowboot to install or restore) |
| `slowboot.bin` | ESP32-S3 app image for the `slowboot` (factory) partition |
| `slowboot.bin.sig2` | format 2 signature with `type=slowboot` (for checking a slowboot image before writing it over USB) |
| `bootloader.bin`, `partition-table.bin` | stock bootloader and the slowboot layout table |
| `slowphaseOS-v<ver>-full-8MB.bin` | all of the above at their offsets, every other byte `0xFF` (blank NVS, boot selection, LittleFS and core dump) |
| `slowphaseOS-v<ver>-sd-update.zip` | `slowphase/firmware/incoming/` with the four slowphaseOS update files, ready to unzip at the SD card root |
| `build-info.json` | sizes, partition headroom, hashes, key id and source commit of the build |
| `SHA256SUMS` | SHA-256 of every release file |

Every slowphaseOS image contains the marker `SLOWPHASE_ID:1:slowphaseOS:<version>:`, and every slowboot image `SLOWPHASE_ID:1:slowboot:<version>:`. The firmware store refuses images without the slowphaseOS marker.

## Format 1 signature (`.sig`)

```
slowphase-sig=1
key=<first 16 hex digits of SHA-256(public key)>
sha256=<64 hex>
version=<version>
size=<bytes>
sig=<128 hex: Ed25519 signature>
end=1
```

The signed message is, byte for byte:

```
slowphaseOS-release:1\nkey=<key>\nsha256=<sha256>\nversion=<version>\nsize=<size>\n
```

## Format 2 signature (`.sig2`)

```
slowphase-sig=2
key=<16 hex>
type=<slowphaseOS|slowboot>
target=cardputer-adv
chip=esp32s3
flash=8MB
protocol=1
slot-min=<size rounded up to 64 KB>
sha256=<64 hex>
version=<version>
size=<bytes>
sig=<128 hex>
end=1
```

The signed message is `slowphaseOS-release:2\n` followed by `key`, `type`, `target`, `chip`, `flash`, `protocol`, `slot-min`, `sha256`, `version` and `size`, each as `name=value\n`, in that order.

`tools/slowsign.py` writes and verifies both formats; the firmware verifies them with its own code (`slowphaseOS/src/modules/slowphase/fw_sig.cpp`, `fw_ed25519.cpp`). Host tests check that the two agree byte for byte.

## SD card store

slowphaseOS keeps everything under `/slowphase/firmware/` on the SD card:

```
incoming/slowphaseOS.bin (+ .sha256, .sig, .sig2)   uploaded files (untrusted until checked)
images/<first 16 hex of sha256>.bin                 content-addressed copies, never overwritten
images/<first 16 hex of sha256>.sig2                format 2 signature kept beside its image
staged.txt                                          manifest of the update waiting to be installed
current.txt                                         manifest of the known-good image
previous.txt                                        manifest of the known-good before it
slowboot-tx-a.txt, slowboot-tx-b.txt                install hand-over record (two copies)
test-rollback                                       present only when a rollback test is armed
```

Crash safety: images and manifests are written as `*.tmp`, read back and checked, then renamed into place. A manifest is the only thing that makes an image "staged" or "known-good", so an interrupted operation leaves either the old state or the new one. Images are deleted only when no manifest refers to them.

### Manifest (`staged.txt`, `current.txt`, `previous.txt`)

```
slowphase-manifest=1
file=images/<16 hex>.bin
version=<version>
size=<bytes>
sha256=<64 hex>
identity=slowphaseOS
structure=ok
authenticated=<yes|no>
key=<16 hex>            (only when authenticated=yes)
sig=<128 hex>           (only when authenticated=yes)
source=<sd-incoming|running-flash>
created=<time>
known_good=<yes|no>
end=1
```

### Install hand-over record (`slowboot-tx-a.txt` / `-b.txt`)

```
slowboot-tx=1
seq=<n>
phase=<requested|writing|written|activated>
sha256=<64 hex>
version=<version>
check=<checksum of the lines above>
```

slowphaseOS writes `requested`; slowboot writes the later phases. The newer valid copy wins. The record is advisory: slowboot always trusts what it measures in flash ([SLOWBOOT.md](SLOWBOOT.md), section 5.1).

## Other slowphaseOS files

| Where | File |
|---|---|
| LittleFS | `/slowphase/ssh_hosts.txt` (saved SSH hosts, no passwords), `/slowphase/ssh/` (device SSH key, known hosts), Bruce's `bruce.conf` and pin settings |
| SD card | `/slowphase/memory.csv` (when you save the Vitals per-app table) |
