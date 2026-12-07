#!/usr/bin/env python3
"""slowboot header: every screen title must fit beside the version text without overlapping it
(the 0.3.0 private build drew long titles over the version). Mirrors header() in
slowboot/src/sb_main.cpp: 240 px wide, 6 px padding, 6 px per character at text size 1; the
version is "slowboot X.Y.Z" when it fits, otherwise "vX.Y.Z"; a title longer than the space
left is cut with "..". This check requires that no known title needs cutting."""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / 'slowboot/src'
ver = re.search(r'#define SLOWBOOT_VERSION "([^"]+)"', (SRC / 'sb_version.h').read_text()).group(1)
W, PAD, CH = 240, 6, 6
cols = (W - 2 * PAD) // CH
long_v, short_v = f'slowboot {ver}', f'v{ver}'

main = (SRC / 'sb_main.cpp').read_text()
core = (SRC / 'sb_core.cpp').read_text()
titles = set(re.findall(r'\b(?:header|page|confirmScreen|dryRun|runInstall)\(\s*"([^"]+)"', main))
titles |= set(re.findall(r'case Situation::\w+: return "([^"]+)";', core))
if len(titles) < 10:
    sys.exit(f'FAIL: found only {len(titles)} titles; the pattern no longer matches the source')
bad = []
for t in sorted(titles):
    fits_long = len(t) + 1 + len(long_v) <= cols
    fits_short = len(t) + 1 + len(short_v) <= cols
    if not (fits_long or fits_short):
        bad.append(t)
    print(f'{"ok " if t not in bad else "CUT"} {t!r:40} version shown as {long_v if fits_long else short_v!r}')
if bad:
    sys.exit(f'FAIL: titles that would be cut: {bad}')
print(f'PASS: all {len(titles)} slowboot screen titles fit beside the version text ({long_v!r} or {short_v!r})')
