#!/usr/bin/env bash
# Regenerates the slowphaseOS screenshots from the firmware source code.
#
#   bash tools/screenshots/render.sh --update release-v0.1.0     # write docs/assets/screenshots
#   bash tools/screenshots/render.sh --update release-v0.1.0 --check   # compare only (visual regression)
#
# --update names a folder holding the signed SD update package (slowphaseOS.bin with its
# .sha256, .sig and .sig2 files, as tools/package.py writes them). Without it the Firmware
# and slowboot screens use the unsigned build output and show it as unsigned.
# Needs: python3, a C++17 compiler (Xcode Command Line Tools on macOS) and the
# slowphaseOS library dependencies (pio pkg install -d slowphaseOS -e m5stack-cardputer).
set -euo pipefail
cd "$(dirname "$0")/../.."

update=""
check=0
while [ $# -gt 0 ]; do
    case "$1" in
        --update) update="$2"; shift 2 ;;
        --check) check=1; shift ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
done

python3 tools/screenshots/build.py

out=build/screenshots
rm -rf "$out/frames" "$out/card"
mkdir -p "$out/frames" "$out/card"

if [ -n "$update" ]; then
    image="$update/slowphaseOS.bin"
    "$out/slowphase-screens" --out "$out/frames" --update "$update" --sd-export "$out/card"
else
    image=slowphaseOS/.pio/build/m5stack-cardputer/firmware.bin
    [ -f "$image" ] || { echo "Build slowphaseOS first (bash tools/build.sh) or pass --update." >&2; exit 2; }
    "$out/slowphase-screens" --out "$out/frames" --firmware "$image" --sd-export "$out/card"
fi
# slowboot reads the microSD card exactly as the Firmware scene left it.
"$out/slowboot-screens" --out "$out/frames" --card "$out/card" --firmware "$image"

if [ "$check" = 1 ]; then
    python3 tools/screenshots/to_png.py --check "$out/frames" docs/assets/screenshots/native
else
    rm -f docs/assets/screenshots/*.png docs/assets/screenshots/native/*.png
    python3 tools/screenshots/to_png.py "$out/frames" docs/assets/screenshots/native --scale 1 >/dev/null
    python3 tools/screenshots/to_png.py "$out/frames" docs/assets/screenshots --scale 3 >/dev/null
    echo "Screenshots written to docs/assets/screenshots (3x) and docs/assets/screenshots/native (240 x 135)."
fi
