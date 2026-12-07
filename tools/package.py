#!/usr/bin/env python3
"""Checks, signs and packages a slowphaseOS release from clean build outputs.
Never opens a serial port or touches a device.

Run after building both projects (see docs/BUILDING.md):
    python3 tools/package.py            # writes dist/v<version>/
Options:
    --out DIR        output folder (default dist/v<version>)
    --unsigned       skip signing (for local experiments; such images cannot be staged or
                     installed through slowboot, only flashed over USB)

Signing uses the private key in ~/.slowphaseOS/signing-key/ed25519.seed (or the folder in
SLOWPHASE_KEY_DIR); it must match slowphaseOS/include/slowphase_release_key.h, which both
slowphaseOS and slowboot are compiled with. Needs Python 3.8+ and pyelftools
(pip install pyelftools) for the memory-layout checks.
"""
import argparse
import hashlib
import json
import re
import shutil
import struct
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / 'tools'))
import slowsign  # noqa: E402

OS_BUILD = ROOT / 'slowphaseOS/.pio/build/m5stack-cardputer'
SB_BUILD = ROOT / 'slowboot/.pio/build/cardputer-adv'
LAYOUT_CSV = ROOT / 'slowboot/slowboot_layout.csv'
FLASH_SIZE = 0x800000
BOOTLOADER_OFFSET, TABLE_OFFSET = 0x0, 0x8000
SDR_BANK = (0x3FCC0000, 0x3FCD0000)


def die(msg):
    sys.exit(f'PACKAGE FAILED: {msg}')


def sha(data):
    return hashlib.sha256(data).hexdigest()


def read_define(path, name):
    m = re.search(rf'#define {name} "([^"]+)"', path.read_text())
    if not m:
        die(f'{name} not found in {path}')
    return m.group(1)


def check_app_image(data, label):
    """ESP-IDF app image: magic, chip id, XOR checksum and appended SHA-256 (as the bootloader checks)."""
    if len(data) < 64 or data[0] != 0xE9:
        die(f'{label}: not an ESP image')
    if struct.unpack_from('<H', data, 12)[0] != 9:
        die(f'{label}: not built for the ESP32-S3 (chip id {struct.unpack_from("<H", data, 12)[0]})')
    if data[23] != 1:
        die(f'{label}: no appended SHA-256')
    cursor, checksum = 24, 0xEF
    for _ in range(data[1]):
        _, length = struct.unpack_from('<II', data, cursor)
        cursor += 8
        if cursor + length > len(data):
            die(f'{label}: segment runs past the end')
        for b in data[cursor:cursor + length]:
            checksum ^= b
        cursor += length
    pos = cursor // 16 * 16 + 15
    if data[pos] != checksum:
        die(f'{label}: image checksum wrong')
    if data[pos + 1:] != hashlib.sha256(data[:pos + 1]).digest():
        die(f'{label}: appended SHA-256 wrong or trailing bytes present')


def parse_layout():
    rows = []
    for line in LAYOUT_CSV.read_text().splitlines():
        if line.strip() and not line.lstrip().startswith('#'):
            name, typ, sub, off, size = [x.strip() for x in line.split(',')[:5]]
            rows.append(dict(name=name, type=typ, subtype=sub, offset=int(off, 16), size=int(size, 16)))
    return rows


TYPES = {'app': 0, 'data': 1}
SUBTYPES = {('app', 'factory'): 0x00, ('app', 'ota_0'): 0x10, ('data', 'ota'): 0x00, ('data', 'nvs'): 0x02,
            ('data', 'coredump'): 0x03, ('data', 'spiffs'): 0x82}


def check_partition_table(table, rows):
    """Binary table from the build must equal the CSV, end with the MD5 entry, then 0xFF."""
    entries, i = [], 0
    while i + 32 <= len(table):
        e = table[i:i + 32]
        if e[:2] == b'\xAA\x50':
            typ, sub, off, size = e[2], e[3], *struct.unpack_from('<II', e, 4)
            name = e[12:28].split(b'\0')[0].decode()
            entries.append(dict(name=name, type=typ, subtype=sub, offset=off, size=size))
            i += 32
            continue
        if e[:2] == b'\xEB\xEB':
            if e[16:32] != hashlib.md5(table[:i]).digest():
                die('partition table MD5 entry wrong')
            if any(b != 0xFF for b in table[i + 32:]):
                die('partition table has data after the MD5 entry')
            break
        die('partition table: unexpected entry')
    else:
        die('partition table: no MD5 entry')
    want = [dict(name=r['name'], type=TYPES[r['type']], subtype=SUBTYPES[(r['type'], r['subtype'])],
                 offset=r['offset'], size=r['size']) for r in rows]
    if entries != want:
        die(f'partition table differs from {LAYOUT_CSV.name}:\n  built {entries}\n  csv   {want}')
    return entries


def elf_checks(elf_path, label):
    try:
        from elftools.elf.elffile import ELFFile
    except ImportError:
        die('pyelftools missing: pip install pyelftools')
    out = {}
    with open(elf_path, 'rb') as f:
        elf = ELFFile(f)
        secs = {s.name: s['sh_size'] for s in elf.iter_sections()}
        out['static_ram_bytes'] = sum(secs.get(n, 0) for n in ('.dram0.data', '.dram0.bss', '.noinit'))
        heap_start = reserved = None
        names = set()
        for sym in elf.get_section_by_name('.symtab').iter_symbols():
            names.add(sym.name)
            if sym.name == '_heap_start':
                heap_start = sym['st_value']
            if 'reserved_region_bruce_sdr_bank' in sym.name:
                sec = elf.get_section(sym['st_shndx'])
                reserved = struct.unpack_from('<II', sec.data(), sym['st_value'] - sec['sh_addr'])
        out['heap_start'] = hex(heap_start) if heap_start else None
        if label == 'slowphaseOS':
            # The Wi-Fi SDR bank (64 KiB of internal RAM) is reserved from the heap; static RAM
            # must end below it, or an SDR capture would overwrite live variables.
            if reserved != SDR_BANK:
                die(f'slowphaseOS: SDR bank reservation is {reserved}, expected {SDR_BANK}')
            if heap_start is None or heap_start > SDR_BANK[0]:
                die('slowphaseOS: static RAM runs into the SDR bank')
            out['static_ram_margin_before_sdr_bank_bytes'] = SDR_BANK[0] - heap_start
        if label == 'slowboot':
            missing = [s for s in ('esp_ota_begin', 'esp_ota_write', 'esp_ota_end') if s not in names]
            if missing:
                die(f'slowboot: installer functions not linked: {missing}')
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--out')
    ap.add_argument('--unsigned', action='store_true')
    a = ap.parse_args()
    slowsign._selftest()

    ver = read_define(ROOT / 'slowphaseOS/include/slowphase_version.h', 'SLOWPHASE_VERSION')
    sbver = read_define(ROOT / 'slowboot/src/sb_version.h', 'SLOWBOOT_VERSION')
    out = Path(a.out) if a.out else ROOT / f'dist/v{ver}'
    pub = slowsign.header_pubkey()
    if not pub:
        die('slowphaseOS/include/slowphase_release_key.h missing (run tools/slowsign.py keygen)')
    kid = slowsign.key_id(pub)

    files = {k: p for k, p in {
        'os_bin': OS_BUILD / 'firmware.bin', 'os_elf': OS_BUILD / 'firmware.elf', 'os_boot': OS_BUILD / 'bootloader.bin',
        'sb_bin': SB_BUILD / 'firmware.bin', 'sb_elf': SB_BUILD / 'firmware.elf', 'sb_boot': SB_BUILD / 'bootloader.bin',
        'sb_table': SB_BUILD / 'partitions.bin'}.items()}
    for k, p in files.items():
        if not p.is_file():
            die(f'missing build output {p.relative_to(ROOT)}: build both projects first')
    app = files['os_bin'].read_bytes()
    sb = files['sb_bin'].read_bytes()
    boot = files['sb_boot'].read_bytes()
    table = files['sb_table'].read_bytes()

    # ---- images ----
    check_app_image(app, 'slowphaseOS.bin')
    check_app_image(sb, 'slowboot.bin')
    if f'SLOWPHASE_ID:1:slowphaseOS:{ver}:'.encode() not in app:
        die(f'slowphaseOS.bin does not carry the identity for version {ver}')
    if f'SLOWPHASE_ID:1:slowboot:{sbver}:'.encode() not in sb:
        die(f'slowboot.bin does not carry the identity for version {sbver}')
    for label, img in (('slowphaseOS', app), ('slowboot', sb)):
        if pub not in img or kid.encode() not in img:
            die(f'{label} does not contain the public key from slowphase_release_key.h')
    if files['os_boot'].read_bytes() != boot:
        die('the slowphaseOS and slowboot builds produced different bootloaders')
    if boot[0] != 0xE9 or struct.unpack_from('<H', boot, 12)[0] != 9:
        die('bootloader.bin is not an ESP32-S3 bootloader')
    flash_byte = boot[3]
    if flash_byte >> 4 != 0x3:  # 8 MB
        die(f'bootloader header does not say 8 MB flash (byte 3 = 0x{flash_byte:02x})')

    # ---- layout and fit ----
    rows = parse_layout()
    for x, y in zip(rows, rows[1:]):
        if x['offset'] + x['size'] != y['offset']:
            die(f'layout gap/overlap between {x["name"]} and {y["name"]}')
    if rows[-1]['offset'] + rows[-1]['size'] != FLASH_SIZE:
        die('layout does not end at 8 MB')
    part = {r['name']: r for r in rows}
    factory, ota0 = part['slowboot'], part['slowph']
    if (factory['subtype'], factory['offset']) != ('factory', 0x10000) or ota0['subtype'] != 'ota_0':
        die('unexpected app partitions')
    check_partition_table(table, rows)
    if len(app) > ota0['size']:
        die('slowphaseOS.bin does not fit its partition')
    if len(sb) > factory['size'] * 0.85:
        die('slowboot.bin is more than 85% of its partition')
    if len(boot) > TABLE_OFFSET - BOOTLOADER_OFFSET or len(table) > 0x1000:
        die('bootloader or partition table too large')

    elf_os = elf_checks(files['os_elf'], 'slowphaseOS')
    elf_sb = elf_checks(files['sb_elf'], 'slowboot')

    # ---- output ----
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    names = {'slowphaseOS.bin': app, 'slowboot.bin': sb, 'bootloader.bin': boot, 'partition-table.bin': table}
    for n, d in names.items():
        (out / n).write_bytes(d)
    (out / 'slowphaseOS.bin.sha256').write_text(f'{sha(app)}  slowphaseOS.bin\n')
    (out / 'slowboot.bin.sha256').write_text(f'{sha(sb)}  slowboot.bin\n')
    signed = not a.unsigned
    if signed:
        py = sys.executable
        st = ROOT / 'tools/slowsign.py'
        for cmd in (['sign', out / 'slowphaseOS.bin', ver, out / 'slowphaseOS.bin.sig'],
                    ['sign2', out / 'slowphaseOS.bin', ver, 'slowphaseOS', out / 'slowphaseOS.bin.sig2'],
                    ['sign2', out / 'slowboot.bin', sbver, 'slowboot', out / 'slowboot.bin.sig2']):
            subprocess.run([py, str(st)] + [str(c) for c in cmd], check=True)
        for img in ('slowphaseOS.bin', 'slowboot.bin'):
            res = slowsign.verify_files(out / img, pub)
            if not res or not all(ok for _, ok, _ in res):
                die(f'signature verification failed for {img}: {res}')
        s2 = slowsign.parse_sig2((out / 'slowphaseOS.bin.sig2').read_text())
        if (s2['type'], s2['target'], s2['protocol'], s2['version']) != ('slowphaseOS', 'cardputer-adv', '1', ver) \
                or int(s2['slot-min']) > ota0['size']:
            die('slowphaseOS format 2 signature fields unexpected')
        s2b = slowsign.parse_sig2((out / 'slowboot.bin.sig2').read_text())
        if (s2b['type'], s2b['version']) != ('slowboot', sbver) or int(s2b['slot-min']) > factory['size']:
            die('slowboot format 2 signature fields unexpected')

    # Full 8 MB image for a first installation: bootloader, slowboot partition table, slowboot,
    # slowphaseOS; everything else erased (0xFF), so NVS, the boot selection (otadata), the
    # LittleFS data partition and the core dump area start empty.
    full = bytearray(b'\xFF' * FLASH_SIZE)
    placed = [(BOOTLOADER_OFFSET, boot), (TABLE_OFFSET, table), (factory['offset'], sb), (ota0['offset'], app)]
    for off, d in placed:
        full[off:off + len(d)] = d
    ends = sorted((off, off + len(d)) for off, d in placed)
    for (a0, a1), (b0, _) in zip(ends, ends[1:]):
        if a1 > b0:
            die('full image pieces overlap')
    if any(b != 0xFF for b in full[part['otadata']['offset']:part['otadata']['offset'] + part['otadata']['size']]):
        die('otadata not blank in the full image')
    full_name = f'slowphaseOS-v{ver}-full-8MB.bin'
    (out / full_name).write_bytes(bytes(full))

    # SD card update package: unzip at the root of the SD card.
    upd = f'slowphaseOS-v{ver}-sd-update.zip'
    with zipfile.ZipFile(out / upd, 'w', zipfile.ZIP_DEFLATED) as z:
        for n in ['slowphaseOS.bin', 'slowphaseOS.bin.sha256'] + (['slowphaseOS.bin.sig', 'slowphaseOS.bin.sig2'] if signed else []):
            info = zipfile.ZipInfo(f'slowphase/firmware/incoming/{n}', date_time=(2026, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            z.writestr(info, (out / n).read_bytes())

    (out / 'flash-offsets.txt').write_text(
        f'slowphaseOS v{ver} with slowboot v{sbver}: flash offsets (ESP32-S3, 8 MB, Cardputer ADV)\n\n'
        f'Whole image (simplest, first installation): {full_name} at 0x0\n\n'
        'Or the separate images (same result once the flash has been erased):\n'
        f'  0x{BOOTLOADER_OFFSET:x}      bootloader.bin       (stock ESP-IDF bootloader from this build)\n'
        f'  0x{TABLE_OFFSET:x}   partition-table.bin  (slowboot layout, slowboot/slowboot_layout.csv)\n'
        f'  0x{factory["offset"]:x}  slowboot.bin         (factory app, recovery and installer)\n'
        f'  0x{ota0["offset"]:x}  slowphaseOS.bin      (ota_0 app)\n'
        f'  0x{part["otadata"]["offset"]:x}   erase 0x{part["otadata"]["size"]:x} bytes (boot selection: blank opens slowboot)\n\n'
        'Flash mode and size: keep (do not pass --flash-mode/--flash-freq/--flash-size), so the\n'
        'images stay byte-identical to the signed files.\n')

    sizes = dict(
        slowphaseOS=dict(version=ver, bytes=len(app), partition='slowph (ota_0)', partition_offset=hex(ota0['offset']),
                         partition_bytes=ota0['size'], headroom_bytes=ota0['size'] - len(app),
                         used_percent=round(100 * len(app) / ota0['size'], 1), sha256=sha(app), **elf_os),
        slowboot=dict(version=sbver, bytes=len(sb), partition='slowboot (factory)', partition_offset=hex(factory['offset']),
                      partition_bytes=factory['size'], headroom_bytes=factory['size'] - len(sb),
                      used_percent=round(100 * len(sb) / factory['size'], 1), sha256=sha(sb), static_ram_bytes=elf_sb['static_ram_bytes']),
        bootloader=dict(bytes=len(boot), sha256=sha(boot), header_flash_byte=hex(flash_byte)),
        partition_table=dict(bytes=len(table), sha256=sha(table), entries=[dict(name=r['name'], type=r['type'], subtype=r['subtype'],
                             offset=hex(r['offset']), size=hex(r['size'])) for r in rows]),
        release_key_id=kid, signed=signed,
    )
    try:
        sizes['source_commit'] = subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip()
        sizes['source_tree_clean'] = not subprocess.check_output(['git', 'status', '--porcelain'], cwd=ROOT, text=True).strip()
    except (OSError, subprocess.CalledProcessError):
        sizes['source_commit'] = None
    (out / 'build-info.json').write_text(json.dumps(sizes, indent=2) + '\n')
    (out / 'SHA256SUMS').write_text(''.join(f'{sha(p.read_bytes())}  {p.name}\n'
                                            for p in sorted(out.iterdir()) if p.is_file() and p.name != 'SHA256SUMS'))
    print(json.dumps(sizes, indent=2))
    print(f'\nPACKAGE OK: {out}')


if __name__ == '__main__':
    main()
