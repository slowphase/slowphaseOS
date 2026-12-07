# Signing keys

slowphaseOS and slowboot each trust exactly one Ed25519 public key, compiled in from `slowphaseOS/include/slowphase_release_key.h`. Updates through the SD card or the WebUI, and installs and restores through slowboot, are only accepted when they are signed with the matching private key.

The official releases are signed with the slowphaseOS public-edition key:

```
key id      08ef876e6d9daae1
public key  d506f75fa0f9fc9d222edd3fe35ecbe1de9a612b13dffc51eed4abd9524b4904
```

If you build your own firmware, you use **your own** key. You never need anyone else to sign for you.

## Create your own key

You need Python 3.8 or newer; the tool uses only the standard library.

```
python3 tools/slowsign.py keygen --replace-header
```

This:

- creates a random 32-byte private key (an Ed25519 seed) in `~/.slowphaseOS/signing-key/ed25519.seed` with permissions `600` (set `SLOWPHASE_KEY_DIR` to use another folder)
- replaces `slowphaseOS/include/slowphase_release_key.h` with your public key, so the next slowphaseOS and slowboot builds trust your key
- shows a **backup line** (64 hex digits in groups of eight) once, in the terminal only, never in a log

Store the backup line in a password manager. Anyone who has it can sign firmware your devices will accept. If you lose it, you can still install your builds over USB, but not through the SD card or slowboot.

Never commit the private key. The repository's `.gitignore` excludes `*.seed`, and the default key folder is outside the repository.

Other commands:

```
python3 tools/slowsign.py pubkey      # key id and public key from the header
python3 tools/slowsign.py backup      # show the backup line again
python3 tools/slowsign.py restore     # rebuild the private key from the backup line
python3 tools/slowsign.py selftest    # RFC 8032 test vectors
```

## Sign

`tools/package.py` signs automatically (it refuses if your private key does not match the header). To sign by hand:

```
python3 tools/slowsign.py sign  slowphaseOS.bin 0.1.0 slowphaseOS.bin.sig
python3 tools/slowsign.py sign2 slowphaseOS.bin 0.1.0 slowphaseOS slowphaseOS.bin.sig2
python3 tools/slowsign.py sign2 slowboot.bin    0.1.0 slowboot    slowboot.bin.sig2
```

The version you sign must be the version compiled into the image, or the firmware refuses it.

## Verify

Anyone can check a release against a public key without a private key:

```
python3 tools/slowsign.py verify slowphaseOS.bin
python3 tools/slowsign.py verify slowphaseOS.bin --pubkey d506f75fa0f9fc9d222edd3fe35ecbe1de9a612b13dffc51eed4abd9524b4904
```

The first form uses the key in the header of your checkout; the second uses the key you give it.

## Switching a device to your key

A device only trusts the key it was built with, so the first build with your key has to go on over USB:

1. Create your key (above) and build (`bash tools/build.sh`).
2. Write `dist/v<version>/slowphaseOS-v<version>-full-8MB.bin` over USB ([INSTALL.md](INSTALL.md)). This replaces slowboot and slowphaseOS with builds that trust your key. Settings are erased; to keep them, write only `slowboot.bin` at `0x10000` and `slowphaseOS.bin` at `0xB0000`, then erase `otadata` (see [RECOVERY.md](RECOVERY.md)).
3. Save a known-good copy signed with your key (Config: Firmware: Save known-good, with your signed files in `incoming/`). Known-good copies signed with the old key are no longer accepted.

From then on, update through the SD card or the WebUI with files signed by your key.

## How the signing code is checked

- `tools/slowsign.py` implements Ed25519 from RFC 8032 section 6 and runs the RFC test vectors every time it starts.
- The firmware verifies with its own small-stack implementation (`fw_ed25519.cpp`), with its own SHA-512.
- The host tests check the firmware verifier against the RFC vectors, against 1,000 signatures from an independent implementation (libssh's), and against signatures written by `slowsign.py`; they also run the real release files through the firmware-store and slowboot code.
