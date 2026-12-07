#!/usr/bin/env python3
"""slowboot guards (docs/SLOWBOOT.md, sections 8 and 10), Stage 5.

1. Source: slowboot writes flash in exactly two places: boot selection (sb_bootsel.cpp) and
   the installer (sb_install.cpp: esp_ota_begin/write/end into ota_0, the transaction record).
   No raw partition/flash erase or write, NVS erase, format or LittleFS anywhere, and no SD
   store writes (staging, saving, discarding, garbage collection) at all.
2. Layout: slowboot_layout.csv is contiguous, ends exactly at 8 MB, keeps nvs and otadata
   where they are today, and has exactly one factory and one ota_0 app partition.
3. Binary (when an ELF/bin are given): no esp_ota_begin/write/end/set_boot_partition, the
   identity marker is present, and the image is at most 85% of the slowboot partition.
"""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SB = ROOT / 'slowboot'
ok = True


def fail(msg):
    global ok
    ok = False
    print('FAIL:', msg)


BOOTSEL = 'sb_bootsel.cpp'  # boot selection + restart
INSTALL = 'sb_install.cpp'  # Stage 5 installer
bootsel_only = [r'esp_ota_set_boot_partition', r'esp_restart']
install_only = [r'esp_ota_begin', r'esp_ota_write', r'esp_ota_end', r'esp_ota_abort', r'\bwriteTx\s*\(']
banned = [r'esp_ota_mark_app', r'esp_partition_write', r'esp_partition_erase', r'esp_flash_write',
          r'esp_flash_erase', r'nvs_flash_erase', r'nvs_set_', r'nvs_commit', r'LittleFS', r'SPIFFS',
          r'\bf_mkfs\b', r'\.format\s*\(']
main_only = [r'stageIncoming', r'saveRunningAsKnownGood', r'discardStaged', r'collectGarbage',
             r'FILE_WRITE', r'SD\.remove', r'SD\.rename', r'SD\.mkdir']
for f in sorted((SB / 'src').glob('*')):
    text = re.sub(r'//[^\n]*', '', f.read_text())  # comments may mention these words
    text = re.sub(r'"(?:[^"\\\n]|\\.)*"', '""', text)  # so may on-screen text
    for pat in banned:
        if re.search(pat, text):
            fail(f'{f.name} uses {pat}')
    if f.name not in (BOOTSEL, INSTALL):
        for pat in bootsel_only:
            if re.search(pat, text):
                fail(f'{f.name} uses {pat} (only {BOOTSEL} and {INSTALL} may)')
    if f.name != INSTALL:
        for pat in install_only:
            if re.search(pat, text):
                fail(f'{f.name} uses {pat} (only {INSTALL} may)')
    if True:
        for pat in main_only:
            if re.search(pat, text):
                fail(f'{f.name} writes the SD store ({pat})')

rows = []
for line in (SB / 'slowboot_layout.csv').read_text().splitlines():
    if line.strip() and not line.startswith('#'):
        name, typ, sub, off, size = [x.strip() for x in line.split(',')]
        rows.append((name, typ, sub, int(off, 16), int(size, 16)))
for a, b in zip(rows, rows[1:]):
    if a[3] + a[4] != b[3]:
        fail(f'layout gap or overlap between {a[0]} and {b[0]}')
if rows[-1][3] + rows[-1][4] != 0x800000:
    fail('layout does not end exactly at 8 MB')
if (rows[0][0], rows[0][3], rows[0][4]) != ('nvs', 0x9000, 0x5000) or (rows[1][0], rows[1][3], rows[1][4]) != ('otadata', 0xE000, 0x2000):
    fail('nvs or otadata moved')
apps = [r for r in rows if r[1] == 'app']
if [r[2] for r in apps] != ['factory', 'ota_0'] or apps[0][3] != 0x10000:
    fail('expected exactly factory at 0x10000 then ota_0')
factory_size = apps[0][4]

if len(sys.argv) == 3:
    elf, binf = Path(sys.argv[1]), Path(sys.argv[2])
    import os
    core = Path(os.environ.get('PLATFORMIO_CORE_DIR', Path.home() / '.platformio'))
    nm = next((p for p in [Path(os.environ['XTENSA_BIN']) if os.environ.get('XTENSA_BIN') else None,
                           core / 'packages/toolchain-xtensa-esp-elf/bin']
               if p and p.exists()), None)
    tool = next(nm.glob('xtensa-esp*-elf-nm')) if nm else None
    syms = subprocess.check_output([str(tool), str(elf)], text=True) if tool else ''
    if not tool:
        fail('nm not found')
    for s in ('esp_ota_begin', 'esp_ota_write', 'esp_ota_end'):  # Stage 5: the installer must be linked in
        if not re.search(rf' [TtW] {s}$', syms, re.M):
            fail(f'binary is missing {s} (installer not linked)')
    data = binf.read_bytes()
    if b'SLOWPHASE_ID:1:slowboot:' not in data:
        fail('identity marker missing')
    pct = 100 * len(data) / factory_size
    print(f'slowboot image {len(data):,} bytes = {pct:.1f}% of its {factory_size // 1024} KB partition')
    if len(data) > 0.85 * factory_size:
        fail('image exceeds 85% of the slowboot partition')

print('PASS: slowboot writes flash only in sb_bootsel.cpp (boot selection) and sb_install.cpp (installer); no raw erase, NVS, LittleFS or SD-store writes; layout contiguous to 8 MB with nvs/otadata unchanged'
      + ('; binary within 85% with the installer linked' if len(sys.argv) == 3 else '') if ok else 'GUARDS FAILED')
sys.exit(0 if ok else 1)
