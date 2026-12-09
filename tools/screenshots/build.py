#!/usr/bin/env python3
"""Build the slowphaseOS screenshot renderer for the host (macOS or Linux).

The renderer compiles the firmware's own drawing code (slowphaseOS sources, its
TFT_eSPI fork and display drivers) with a C++ compiler for the computer you are
using, links it against small host stand-ins for the ESP32 libraries, and drives
an emulated ST7789 panel. Nothing here is part of the device firmware.

Symbols the selected firmware sources use but the renderer does not provide are
filled with generated stubs: a stubbed function prints its name and returns zero,
and stubbed data is zero-filled. The list is printed with --verbose so it is
always visible what was not rendered from real code.

Builds two programs in build/screenshots: slowphase-screens and slowboot-screens.

Usage:  python3 tools/screenshots/build.py [--verbose] [--clean]
"""
import configparser
import hashlib
import os
import re
import shlex
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
FW = REPO / "slowphaseOS"
SB = REPO / "slowboot"
OUT = Path(os.environ.get("SCREENSHOT_BUILD_DIR", REPO / "build" / "screenshots"))
CXX = os.environ.get("CXX", "c++")
VERBOSE = "--verbose" in sys.argv

# Firmware sources compiled for the host. Everything the launcher, the Lab, Vitals,
# SSH and firmware screens draw comes from these files.
FW_SOURCES = (
    ["src/main.cpp"]
    + sorted(str(p.relative_to(FW)) for p in (FW / "src/core").glob("*.cpp"))
    + sorted(str(p.relative_to(FW)) for p in (FW / "src/core/menu_items").glob("*.cpp"))
    + ["src/core/tftLogger/tftLogger.cpp"]
    + sorted(str(p.relative_to(FW)) for p in (FW / "src/modules/slowphase").glob("*.cpp"))
    + sorted(str(p.relative_to(FW)) for p in (FW / "src/modules/lab").glob("*.cpp"))
    + ["lib/TFT_eSPI/TFT_eSPI.cpp", "lib/DisplayDrivers/src/backends/tftespi.cpp", "lib/DisplayDrivers/src/DisplayConfig.cpp"]
)
# Firmware files left out on purpose (hardware drivers, radio stacks, web server).
FW_EXCLUDE = {
    # Apps slowphaseOS compiles out (SLOWPHASE_NO_ETHERNET, _FM, _GPS, _LORA).
    "src/core/menu_items/EthernetMenu.cpp", "src/core/menu_items/FMMenu.cpp",
    "src/core/menu_items/GpsMenu.cpp", "src/core/menu_items/LoRaMenu.cpp",
    # Hardware-only code that draws nothing: LEDs, CPU clock and watchdogs, buses, the
    # SD file manager and password hashing. Calls into these are stubbed (they return 0).
    "src/core/led_control.cpp", "src/core/powerSave.cpp", "src/core/bus_HAL.cpp",
    "src/core/sd_functions.cpp", "src/core/passwords.cpp", "src/core/startup_app.cpp",
}
HOST_SOURCES = ["host/st7789_emu.cpp", "host/host_runtime.cpp", "host/board_cardputer.cpp", "host/fake_libssh.cpp", "scenes.cpp"]


def pio_defines(ini_files, sections, unflag_section=None):
    """The -D flags PlatformIO would pass for an environment."""
    def flags(text):
        out = []
        for line in text.splitlines():
            line = line.split(";")[0].strip()
            if not line or line.startswith("#") or line.startswith("${"):
                continue
            out += shlex.split(line, posix=True)
        return out

    cp = configparser.ConfigParser(interpolation=None, strict=False)
    cp.optionxform = str
    cp.read(ini_files)
    raw = []
    for sec, key in sections:
        raw += flags(cp[sec].get(key, ""))
    unflags = set(flags(cp[unflag_section].get("build_unflags", ""))) if unflag_section else set()
    res, i = [], 0
    while i < len(raw):
        x = raw[i]
        if x == "-D":
            x = "-D" + raw[i + 1]
            i += 1
        i += 1
        if x.startswith("-D") and x not in unflags and x[2:] not in unflags:
            res.append(x)
    return res


def board_defines():
    return pio_defines([FW / "platformio.ini", FW / "boards/m5stack-cardputer/m5stack-cardputer.ini"],
                       [("env", "build_flags"), ("env", "build_src_flags"), ("env:m5stack-cardputer", "build_flags")],
                       "env:m5stack-cardputer")


def libdeps_dir():
    d = FW / ".pio/libdeps/m5stack-cardputer"
    if not (d / "ArduinoJson").is_dir():
        sys.exit("Library dependencies are missing. Run 'pio pkg install -d slowphaseOS -e m5stack-cardputer' once.")
    return d


def common_flags():
    ld = libdeps_dir()
    inc = [HERE / "host", FW / "include", FW / "src", FW / "boards/m5stack-cardputer", FW / "lib/DisplayDrivers/src",
           FW / "lib/TFT_eSPI", FW / "lib/HAL", FW / "lib", FW / "lib/utility", FW / "lib/Bad_Usb_Lib", FW / "lib/PN532_SRIX", FW / "lib/PN532_SRIX/src", FW / "lib/Adafruit-PN532", FW / "lib/Adafruit-BusIO", ld / "ArduinoJson/src", ld / "ESP32Time",
           ld / "NTPClient", ld / "SimpleCLI/src", ld / "ESP Chameleon Ultra/src", ld / "FFT/src", ld / "ESP PN32BLE/src", ld / "ESP PN532Killer/src", ld / "ESP PN532 UART/src", REPO]
    return (["-std=gnu++17", "-O1", "-g0", "-w", "-fno-pie", "-fno-exceptions", "-DARDUINO=10819", "-DSCREENSHOT_HOST=1"]
            + board_defines() + [f"-I{p}" for p in inc])


def compile_one(src, obj, flags):
    """Compile unless the source, the flags and every header are unchanged (content hash)."""
    obj.parent.mkdir(parents=True, exist_ok=True)
    key = hashlib.sha256((" ".join(flags) + headers_digest()).encode() + src.read_bytes()).hexdigest()
    stamp = obj.with_suffix(".key")
    if obj.exists() and stamp.exists() and stamp.read_text() == key:
        return src, None
    r = subprocess.run([CXX, "-c", *flags, str(src), "-o", str(obj)], capture_output=True, text=True)
    if r.returncode == 0:
        stamp.write_text(key)
    return src, (r.stderr if r.returncode else None)


_digest = None


def headers_digest():
    global _digest
    if _digest is None:
        h = hashlib.sha256()
        for root in (HERE / "host", FW / "src", FW / "include", FW / "lib", FW / "boards/m5stack-cardputer", SB / "src"):
            for p in sorted(root.rglob("*.h")):
                h.update(str(p).encode())
                h.update(p.read_bytes())
        _digest = h.hexdigest()
    return _digest


def compile_all(sources, flags, objdir):
    objs, failed = [], []
    with ThreadPoolExecutor(max_workers=os.cpu_count() or 2) as ex:
        futs = []
        for src in sources:
            obj = objdir / (str(src.relative_to(REPO)).replace("/", "_") + ".o")
            objs.append(obj)
            futs.append(ex.submit(compile_one, src, obj, flags))
        for f in futs:
            src, err = f.result()
            if err:
                failed.append((src, err))
    if failed:
        for src, err in failed:
            print(f"--- {src.relative_to(REPO)}")
            print("\n".join(l for l in err.splitlines() if "error" in l)[:4000])
        sys.exit(f"{len(failed)} source file(s) did not compile")
    return objs


def undefined_symbols(objs):
    defined, undefined = set(), {}
    for obj in objs:
        out = subprocess.run(["nm", "-P", str(obj)], capture_output=True, text=True).stdout
        for line in out.splitlines():
            parts = line.split()
            if len(parts) < 2:
                continue
            name, kind = parts[0], parts[1]
            if kind == "U":
                undefined.setdefault(name, obj)
            elif kind in "TtDdBbRrVvWwCuSs" and kind not in "U":
                defined.add(name)
    return {n: o for n, o in undefined.items() if n not in defined}


def is_function(name, obj, cache={}):
    """True when references to `name` in `obj` are calls (branch relocations)."""
    if obj not in cache:
        out = subprocess.run(["objdump", "-r", str(obj)], capture_output=True, text=True).stdout
        kinds = {}
        for line in out.splitlines():
            parts = line.split()
            if len(parts) >= 3:
                sym = re.sub(r"[-+]0x[0-9a-f]+$", "", parts[2])
                kinds.setdefault(sym, set()).add(parts[1])
        cache[obj] = kinds
    kinds = cache[obj].get(name, set())
    return bool(kinds) and all(("PLT" in k or "BRANCH" in k or "CALL" in k) for k in kinds)


def demangle(names):
    out = subprocess.run(["c++filt"], input="\n".join(names), capture_output=True, text=True).stdout.splitlines()
    return dict(zip(names, out)) if len(out) == len(names) else {n: n for n in names}


def write_stubs(undef, path):
    """C++ stubs bound to the exact symbol names with asm labels (works for ELF and Mach-O)."""
    lines = ["// Generated by tools/screenshots/build.py: symbols the firmware sources use that",
             "// the renderer does not provide. Functions log their name and return 0; data is zero-filled.",
             "extern \"C\" long hostStubCalled(const char *name);"]
    fns = []
    dem = demangle(list(undef))
    for i, (name, obj) in enumerate(sorted(undef.items())):
        label = name
        pretty = dem.get(name, name).replace("\\", "").replace('"', "'")
        if is_function(name, obj):
            fns.append(name)
            lines.append(f'extern "C" long stub_fn_{i}() __asm__("{label}");')
            lines.append(f'long stub_fn_{i}() {{ return hostStubCalled("{pretty}"); }}')
        else:
            lines.append(f'extern "C" {{ alignas(64) char stub_data_{i}[4096] __asm__("{label}"); }}')
    path.write_text("\n".join(lines) + "\n")
    return fns


def link_missing(objs, extra, exe):
    r = subprocess.run([CXX, "-no-pie", *map(str, objs), *extra, "-o", str(exe), "-lpthread"], capture_output=True, text=True)
    if r.returncode == 0:
        return set(), r
    gnu = set(re.findall(r"undefined reference to `([^']+)'", r.stderr))
    mach = set(re.findall(r'^\s+"([^"]+)", referenced from', r.stderr, re.M))
    return gnu | mach, r


def link_with_stubs(objs, exe, workdir):
    """Link; symbols nothing provides get generated stubs (listed with --verbose)."""
    undef = undefined_symbols(objs)
    missing, _ = link_missing(objs, [], exe)
    if sys.platform == "darwin":
        names = {n[1:] if n.startswith("_") else n: n for n in undef}
        dem = demangle(list(names))
        undef = {names[n]: undef[names[n]] for n in names if dem[n] in missing or "_" + n in missing or n in missing}
    else:
        dem = demangle(list(undef))
        undef = {n: o for n, o in undef.items() if dem[n] in missing or n in missing}
    stubs = workdir / "autostubs.cpp"
    fns = write_stubs(undef, stubs)
    stub_obj = workdir / "autostubs.o"
    r = subprocess.run([CXX, "-c", "-w", "-fno-pie", str(stubs), "-o", str(stub_obj)], capture_output=True, text=True)
    if r.returncode:
        print(r.stderr[-4000:])
        sys.exit("stub generation failed")
    if VERBOSE:
        for n in sorted(undef):
            print("  stub:", demangle([n])[n])
    print(f"{exe.name}: {len(objs)} objects, {len(undef)} stubbed symbols ({len(fns)} functions)")
    missing, r = link_missing(objs, [str(stub_obj)], exe)
    if r.returncode:
        print(r.stderr[-6000:])
        sys.exit("link failed")
    print(f"built {exe.relative_to(REPO)}")


def build_slowphase():
    work = OUT / "slowphaseOS"
    work.mkdir(parents=True, exist_ok=True)
    sources = [FW / s for s in FW_SOURCES if s not in FW_EXCLUDE] + [HERE / s for s in HOST_SOURCES]
    objs = compile_all(sources, common_flags(), work / "obj")
    link_with_stubs(objs, OUT / "slowphase-screens", work)


def build_slowboot():
    """slowboot is a separate program with its own TFT_eSPI configuration."""
    work = OUT / "slowboot"
    work.mkdir(parents=True, exist_ok=True)
    defines = pio_defines([SB / "platformio.ini"], [("env:cardputer-adv", "build_flags")])
    inc = [HERE / "host/slowboot", HERE / "host", SB / "src", FW / "include", FW / "src/modules/slowphase", FW / "lib/TFT_eSPI", REPO]
    flags = (["-std=gnu++17", "-O1", "-g0", "-w", "-fno-pie", "-fno-exceptions", "-DARDUINO=10819", "-DSCREENSHOT_HOST=1"]
             + defines + [f"-I{p}" for p in inc])
    sources = (sorted(SB.glob("src/*.cpp")) + [FW / "lib/TFT_eSPI/TFT_eSPI.cpp"]
               + [HERE / s for s in ["host/st7789_emu.cpp", "host/host_runtime.cpp", "host/slowboot/slowboot_host.cpp"]])
    objs = compile_all(sources, flags, work / "obj")
    link_with_stubs(objs, OUT / "slowboot-screens", work)


def main():
    if "--clean" in sys.argv and OUT.exists():
        shutil.rmtree(OUT)
    OUT.mkdir(parents=True, exist_ok=True)
    build_slowphase()
    build_slowboot()


if __name__ == "__main__":
    main()
