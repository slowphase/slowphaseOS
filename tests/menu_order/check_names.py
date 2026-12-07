#!/usr/bin/env python3
"""Every app on the home screen must be in slowphase_menu::NAMES, or Config > Menu Order drops it
(v0.0.34: Vitals and Power could not be moved)."""
import re, sys
from pathlib import Path
src = Path(__file__).resolve().parents[2] / 'slowphaseOS/src/core'
header = (src / 'main_menu.h').read_text()
members = dict(re.findall(r'^\s*(\w+Menu)\s+(\w+);', header, re.M))          # class -> member
items = re.findall(r'&(\w+),', (src / 'main_menu.cpp').read_text().split('_totalItems')[0])
order = (src / 'menu_order.h').read_text()
listed = re.findall(r'"([^"]+)"', order[order.index('NAMES[]'):order.index('append only')])
names = {}
for f in (src / 'menu_items').glob('*.h'):
    for cls, name in re.findall(r'(\w+)\(\)\s*:\s*MenuItemInterface\("([^"]+)"\)', f.read_text()):
        names[cls] = name
missing = []
for member in items:
    cls = next((c for c, m in members.items() if m == member), None)
    if not cls or cls not in names:
        missing.append(f'{member} (name not found)')
    elif names[cls] not in listed:
        missing.append(names[cls])
assert len(items) >= 15, f'parsed only {len(items)} home-screen items'
if missing:
    print('FAIL: not reorderable in Menu Order:', ', '.join(missing)); sys.exit(1)
print(f'PASS: all {len(items)} home-screen apps can be moved in Menu Order')
