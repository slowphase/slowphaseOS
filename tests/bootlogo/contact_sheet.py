#!/usr/bin/env python3
"""Draws frames dumped by model_test into a contact sheet PNG (approximation of the device:
4-bit palette, GLCD 6x8 font at 2x replaced by PIL's default bitmap font)."""
import sys
from PIL import Image, ImageDraw, ImageFont

W, H, S = 240, 135, 2
VIOLET, GRID, BG = (0xB2, 0x66, 0xFF), (0x22, 0x16, 0x3A), (0, 0, 0)
frames = [l.split() for l in open(sys.argv[1]) if l.strip()]
sheet = Image.new('RGB', (2 * (W * S + 20) + 20, ((len(frames) + 1) // 2) * (H * S + 40) + 20), (40, 40, 40))
font = ImageFont.load_default()
for n, fr in enumerate(frames):
    t, level, jit, gy = float(fr[0]), int(fr[1]), int(fr[2]), int(fr[3])
    pts = [tuple(map(int, p.split(','))) for p in fr[4:]]
    im = Image.new('RGB', (W, H), BG)
    d = ImageDraw.Draw(im)
    cy = H // 2
    for x in range(0, W + 1, 24):
        d.line([(x, 0), (x, H)], fill=GRID)
    for y in range(cy % 27, H + 1, 27):
        d.line([(0, y), (W, y)], fill=GRID)
    if gy >= 0:
        d.line([(0, gy), (W, gy)], fill=(0x2C, 0x1A, 0x40))
    d.line(pts, fill=VIOLET)
    d.line([(x, y + 1) for x, y in pts], fill=VIOLET)
    txt = Image.new('L', (W, H), 0)
    td = ImageDraw.Draw(txt)
    w = td.textlength('slowphaseOS', font=font)
    td.text((W / 4 - w / 2 + jit / 2, cy / 2 - 5), 'slowphaseOS', fill=255, font=font)
    td.text((W / 4 - w / 2 + jit / 2 + 0.5, cy / 2 - 5), 'slowphaseOS', fill=255, font=font)
    txt = txt.crop((0, 0, W // 2, H // 2)).resize((W, H), Image.NEAREST)
    im.paste((level, level, level), mask=txt.point(lambda v: 255 if v > 100 else 0))
    big = im.resize((W * S, H * S), Image.NEAREST)
    x0, y0 = 20 + (n % 2) * (W * S + 20), 20 + (n // 2) * (H * S + 40)
    sheet.paste(big, (x0, y0 + 18))
    ImageDraw.Draw(sheet).text((x0, y0), f't = {t:.2f} s', fill=(220, 220, 220), font=font)
sheet.save(sys.argv[2])
