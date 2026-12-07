#!/usr/bin/env bash
# Builds slowphaseOS and slowboot, runs the host tests, then checks, signs and packages the
# release into dist/v<version>/. macOS and Linux (Windows: see docs/BUILDING.md).
# Never connects to or flashes a device.
#
#   bash tools/build.sh             full build, tests, signed package
#   bash tools/build.sh --unsigned  same, without signing (for local experiments)
#
# Needs: git, Python 3.8+, PlatformIO Core (pio) 6.1.x, a C/C++ compiler for the host tests,
# and pyelftools (pip install pyelftools). Signing needs your private key, see docs/SIGNING.md.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
PIO="${PIO:-$(command -v pio || command -v platformio || true)}"
[ -n "$PIO" ] || { echo "PlatformIO Core not found (pip install platformio==6.1.19)"; exit 1; }
if [ -e .git ]; then git submodule update --init --recursive; fi
VER=$(sed -n 's/^#define SLOWPHASE_VERSION "\(.*\)"/\1/p' slowphaseOS/include/slowphase_version.h)
echo "=== slowphaseOS $VER"
(cd slowphaseOS && "$PIO" run -e m5stack-cardputer)
echo "=== slowboot"
(cd slowboot && "$PIO" run -e cardputer-adv)
echo "=== host tests"
bash tools/run-host-tests.sh
echo "=== package"
python3 tools/package.py "$@"
echo "=== release check (the packaged files through the firmware and slowboot code)"
bash tools/run-host-tests.sh "dist/v$VER" | tail -n 25
echo "BUILD RESULT: PASS (dist/v$VER)"
