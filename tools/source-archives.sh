#!/usr/bin/env bash
# Writes the "complete corresponding source" release archives into dist/v<version>/:
#   slowphaseOS-v<version>-source.tar.gz     this repository at HEAD, submodules included
#   slowphaseOS-v<version>-libraries.tar.gz  the exact PlatformIO library sources used by the build
# Run after tools/package.py, from a clean checkout (commit first). macOS and Linux.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
VER=$(sed -n 's/^#define SLOWPHASE_VERSION "\(.*\)"/\1/p' slowphaseOS/include/slowphase_version.h)
OUT="$ROOT/dist/v$VER"; mkdir -p "$OUT"
[ -z "$(git status --porcelain)" ] || { echo "Commit or remove local changes first (git status)"; exit 1; }
LIBS=slowphaseOS/.pio/libdeps/m5stack-cardputer
[ -d "$LIBS" ] || { echo "Build slowphaseOS first (the libraries are downloaded by the build)"; exit 1; }
P="slowphaseOS-v$VER-source"
T="$(mktemp -d "${TMPDIR:-/tmp}/slowphase-src.XXXXXX")"; trap 'rm -rf "$T"' EXIT
mkdir -p "$T/x"
git archive --format=tar --prefix="$P/" HEAD | tar -xf - -C "$T/x"
git submodule foreach --quiet "git archive --format=tar --prefix=\"$P/\$sm_path/\" HEAD | tar -xf - -C \"$T/x\""
cat > "$T/x/$P/SOURCE-README.txt" <<EOF
slowphaseOS v$VER: complete corresponding source

This archive is the slowphaseOS public repository at commit $(git rev-parse HEAD),
with the contents of all git submodules included.

The third-party libraries that PlatformIO downloads during the build are pinned in
slowphaseOS/platformio.ini. The exact sources used for the v$VER build are published
separately as slowphaseOS-v$VER-libraries.tar.gz; to build offline, extract it so that
its m5stack-cardputer folder ends up at slowphaseOS/.pio/libdeps/m5stack-cardputer.
They include the build-time patches applied by slowphaseOS/patch_library_conflicts.py.

Build instructions: docs/BUILDING.md. Licence: LICENSE (AGPL-3.0-or-later) and CREDITS.md.
EOF
TAROPTS=(--owner=0 --group=0 --numeric-owner)
if tar --version 2>/dev/null | grep -q GNU; then TAROPTS+=(--sort=name --mtime="$(git log -1 --format=%cI)"); fi
tar "${TAROPTS[@]}" -czf "$OUT/$P.tar.gz" -C "$T/x" "$P"
tar "${TAROPTS[@]}" --exclude=.git --exclude='*.pio-link' --exclude=integrity.dat --exclude=.DS_Store \
    -czf "$OUT/slowphaseOS-v$VER-libraries.tar.gz" -C "$(dirname "$LIBS")" "$(basename "$LIBS")"
( cd "$OUT" && for f in $(ls | grep -v '^SHA256SUMS$' | sort); do
    if command -v sha256sum >/dev/null; then sha256sum "$f"; else shasum -a 256 "$f"; fi; done > SHA256SUMS )
ls -l "$OUT"
