#!/usr/bin/env bash
# slowphaseOS host tests: compiles real firmware sources for your computer and checks them.
# Never connects to a device. Run from anywhere:  bash tools/run-host-tests.sh [release-dir]
#
# Needs: python3, a C/C++ compiler (clang or gcc; set CC/CXX to choose), and the LibSSH-ESP32
# sources that PlatformIO downloads on the first slowphaseOS build (used as an independent
# Ed25519 signer in the signature tests). If release-dir is given (for example
# dist/v0.1.0), the real release files are also run through the firmware and slowboot code.
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
CXX="${CXX:-$(command -v clang++ || command -v g++)}"
CC="${CC:-$(command -v clang || command -v gcc)}"
export CXX CC
REL="${1:-}"
SSH_SRC=slowphaseOS/.pio/libdeps/m5stack-cardputer/LibSSH-ESP32/src
WORK="$(mktemp -d "${TMPDIR:-/tmp}/slowphase-tests.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT
fail=0
step() {
    local name="$1"; shift
    echo "=== $name"
    if "$@"; then echo "--- $name: PASS"; else echo "--- $name: FAIL"; fail=1; fi
}
cxx() { local out="$1"; shift; "$CXX" "$@" -o "$WORK/$out" && "$WORK/$out"; }
fwobjs() { # libssh's reference Ed25519 (independent test signer) and the SHA-512 shim
    local T="$WORK/fwobjs"; [ -f "$T/sha.o" ] && return 0
    mkdir -p "$T"
    [ -f "$SSH_SRC/external/ed25519.c" ] || { echo "LibSSH-ESP32 sources missing: build slowphaseOS once first (pio run)"; return 1; }
    for f in ed25519 ge25519 sc25519 fe25519; do
        "$CC" -std=c99 -O1 -w -c -Itests/firmware/shim -I"$SSH_SRC" -I"$SSH_SRC/external" "$SSH_SRC/external/$f.c" -o "$T/$f.o" || return 1
    done
    "$CC" -std=c99 -O1 -c -Itests/firmware/shim tests/firmware/shim/sha512_shim.c -o "$T/sha.o"
}
fwtest() {
    fwobjs || return 1
    local args=()
    if [ -n "$REL" ] && [ -f "$REL/slowphaseOS.bin" ]; then
        local v; v=$(sed -n 's/^#define SLOWPHASE_VERSION "\(.*\)"/\1/p' slowphaseOS/include/slowphase_version.h)
        args=("$REL/slowphaseOS.bin" "$(cut -c1-64 "$REL/slowphaseOS.bin.sha256")" "$v")
    fi
    "$CXX" -std=c++20 -O1 -I. tests/firmware/fw_test.cpp "$WORK"/fwobjs/*.o -o "$WORK/fw" && "$WORK/fw" "${args[@]}"
}
sbtest() {
    fwobjs || return 1
    "$CXX" -std=c++20 -O1 -I. -IslowphaseOS/src/modules/slowphase tests/slowboot/sb_test.cpp "$WORK"/fwobjs/*.o -o "$WORK/sb" && "$WORK/sb"
}
relcheck() {
    fwobjs || return 1
    local v; v=$(sed -n 's/^#define SLOWPHASE_VERSION "\(.*\)"/\1/p' slowphaseOS/include/slowphase_version.h)
    "$CXX" -std=c++20 -O1 -I. -IslowphaseOS/src/modules/slowphase tests/release/release_check.cpp "$WORK"/fwobjs/*.o -o "$WORK/rel" && "$WORK/rel" "$REL" "$v"
}
diag() {
    "$CXX" -std=c++20 -DENABLE_RAM_LOGGING=1 -Itests/diagnostics/fakes -IslowphaseOS/src -IslowphaseOS/include -I. \
        tests/diagnostics/regression.cpp slowphaseOS/src/core/ram_profile.cpp -o "$WORK/diag" && "$WORK/diag"
}
step diagnostics diag
step menu-order python3 tests/menu_order/check_order.py
step menu-names python3 tests/menu_order/check_names.py
step ssh-terminal cxx vt -std=c++20 -I. tests/ssh/vt_term_test.cpp
step ssh-keys cxx keytap -std=c++20 -Itests/diagnostics/fakes -I. tests/ssh/keytap_test.cpp
step firmware-store-and-signatures fwtest
step signer-selftest python3 tools/slowsign.py selftest
step signer-secret-output bash -c 'D=$(mktemp -d) && cd "$D" && python3 -c "import sys; sys.path.insert(0, \"$0/tools\"); import slowsign; slowsign.to_terminal(\"SECRET\")" </dev/null >out.txt 2>&1; ! grep -q SECRET out.txt && [ "$(ls -A "$D")" = "out.txt" ] && echo "PASS: the backup line is never written to stdout, stderr or a file"' "$ROOT"
step slowboot-logic sbtest
step slowboot-guards python3 tests/slowboot/check_guards.py
SB_OUT=slowboot/.pio/build/cardputer-adv
if [ -f "$SB_OUT/firmware.elf" ]; then
    step slowboot-binary python3 tests/slowboot/check_guards.py "$SB_OUT/firmware.elf" "$SB_OUT/firmware.bin"
fi
step slowboot-header-fit python3 tests/slowboot/check_header_fit.py
step boot-logo cxx bootlogo -std=c++17 -O1 -I. tests/bootlogo/model_test.cpp
step rgb565-entry cxx rgb565 -std=c++17 tests/ui/rgb565_test.cpp
step slowphase-ui cxx spui -std=c++20 -Itests/diagnostics/fakes -IslowphaseOS/src -IslowphaseOS/include -I. tests/ui/spui_test.cpp
step text-wrap cxx wrap -std=c++17 tests/ui/wrap_test.cpp slowphaseOS/src/modules/slowphase/text_wrap.cpp
step ble-session cxx session -std=c++20 -Itests/memory/fakes -I. tests/memory/session_test.cpp
step lab cxx lab -std=c++17 -Wall -IslowphaseOS/src/modules/lab tests/lab/lab_test.cpp slowphaseOS/src/modules/lab/lab_core.cpp slowphaseOS/src/modules/lab/lab_elements.cpp
step backup python3 tests/backup/check_backup.py
step clock-cleanup python3 tests/clock/check_cleanup.py
step clock-stack python3 tests/clock_stack/check_tasks.py
step ui-read-only bash -c '! grep -nE "saveFile|bruceConfig\\.(set|save)|Preferences|nvs_|esp_partition_(write|erase)|esp_ota_(begin|write|end|set)|esp_flash_|Update\\.|LittleFS|SD\\." slowphaseOS/src/modules/slowphase/slowphase_ui*.cpp slowphaseOS/src/modules/slowphase/slowphase_ui.h slowphaseOS/src/modules/slowphase/spui_keys.h && echo "PASS: slowphaseUI only draws and reads keys"'
step no-flash-writes bash -c '! grep -nE "esp_partition_(write|erase)|esp_ota_(begin|write|end|set_boot)|esp_flash_(write|erase)|Update\.(begin|write)" slowphaseOS/src/modules/slowphase/fw_*.cpp slowphaseOS/src/modules/slowphase/firmware_menu.cpp slowphaseOS/src/modules/slowphase/text_wrap.cpp slowphaseOS/src/modules/slowphase/boot_logo*.cpp && echo "PASS: firmware-store, signature and boot-logo code has no flash write, erase or boot-change calls"'
step slowboot-entry-only bash -c 'F=slowphaseOS/src/modules/slowphase/slowboot_entry.cpp; ! grep -rnE "esp_partition_(write|erase)|esp_ota_(begin|write|end)|esp_flash_(write|erase)|Update\.(begin|write)" slowphaseOS/src --include=*.cpp && [ "$(grep -c esp_ota_set_boot_partition "$F")" = 1 ] && ! grep -rln esp_ota_set_boot_partition slowphaseOS/src --include=*.cpp | grep -v slowboot_entry.cpp && ! grep -rln esp_ota_mark_app slowphaseOS/src --include=*.cpp | grep -v fw_trial.cpp && echo "PASS: slowphaseOS writes flash only to select slowboot and to validate a new image"'
step no-efuse-writes bash -c '! grep -rnE "esp_efuse_(write|burn|set)|efuse_hal_program|esp_efuse_batch_write" slowphaseOS/src slowboot/src && echo "PASS: no eFuse write calls in slowphaseOS or slowboot source"'
if [ -n "$REL" ]; then
    step release-check relcheck
fi
echo
if [ "$fail" -ne 0 ]; then echo "HOST TESTS: FAIL"; exit 1; fi
echo "HOST TESTS: PASS"
