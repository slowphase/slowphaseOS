#!/usr/bin/env python3
"""Convert raw RGB565 frames from the renderer into PNG files (Python standard library only).

Each .rgb565 file holds 240 x 135 little-endian RGB565 pixels exactly as the panel
would show them. Colours are expanded to 8 bits per channel the same way for every
frame, and --scale enlarges with nearest-neighbour sampling only, so pixels stay sharp.

Usage:  python3 tools/screenshots/to_png.py SRC_DIR DEST_DIR [--scale N]
        python3 tools/screenshots/to_png.py --check SRC_DIR REFERENCE_DIR

--check compares new frames with reference PNGs written by this script at scale 1
(visual regression) and lists every screen that differs, is new or is missing.
"""
import struct
import sys
import zlib
from pathlib import Path

W, H = 240, 135


def rgb565_to_rows(data, scale):
    px = struct.unpack(f"<{W * H}H", data)
    lut5 = [(v * 527 + 23) >> 6 for v in range(32)]   # 5-bit to 8-bit, rounded
    lut6 = [(v * 259 + 33) >> 6 for v in range(64)]   # 6-bit to 8-bit, rounded
    rows = []
    for y in range(H):
        line = bytearray()
        for x in range(W):
            c = px[y * W + x]
            rgb = bytes((lut5[c >> 11], lut6[(c >> 5) & 63], lut5[c & 31]))
            line += rgb * scale
        for _ in range(scale):
            rows.append(b"\x00" + bytes(line))
    return rows


def write_png(path, rows, w, h):
    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    idat = zlib.compress(b"".join(rows), 9)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", idat) + chunk(b"IEND", b""))


def read_png_rows(path):
    """Decode a PNG written by write_png (8-bit RGB, filter type 0 on every row)."""
    data = path.read_bytes()
    pos, idat, w, h = 8, b"", 0, 0
    while pos < len(data):
        n, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + n]
        if kind == b"IHDR":
            w, h = struct.unpack(">II", body[:8])
        elif kind == b"IDAT":
            idat += body
        pos += 12 + n
    raw = zlib.decompress(idat)
    stride = w * 3 + 1
    rows = [raw[i * stride:(i + 1) * stride] for i in range(h)]
    if any(r[0] != 0 for r in rows):
        raise ValueError(f"{path}: not written by to_png.py")
    return w, h, rows


def check(src, ref):
    new = {f.stem: f for f in src.glob("*.rgb565")}
    old = {f.stem: f for f in ref.glob("*.png")}
    problems = 0
    for name in sorted(set(new) | set(old)):
        if name not in old:
            print(f"new screen (no reference): {name}")
            problems += 1
        elif name not in new:
            print(f"missing screen: {name}")
            problems += 1
        else:
            w, h, rows = read_png_rows(old[name])
            if (w, h) != (W, H) or rows != rgb565_to_rows(new[name].read_bytes(), 1):
                print(f"changed: {name}")
                problems += 1
    print(f"{len(new)} screens rendered, {problems} difference(s)")
    return problems


def main():
    if sys.argv[1:2] == ["--check"]:
        if len(sys.argv) != 4:
            sys.exit(__doc__)
        sys.exit(1 if check(Path(sys.argv[2]), Path(sys.argv[3])) else 0)
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    scale = 1
    if "--scale" in sys.argv:
        scale = int(sys.argv[sys.argv.index("--scale") + 1])
        args = [a for a in args if a != str(scale)]
    if len(args) != 2 or scale < 1:
        sys.exit(__doc__)
    src, dst = Path(args[0]), Path(args[1])
    dst.mkdir(parents=True, exist_ok=True)
    for f in sorted(src.glob("*.rgb565")):
        data = f.read_bytes()
        if len(data) != W * H * 2:
            sys.exit(f"{f}: unexpected size {len(data)}")
        out = dst / (f.stem + ".png")
        write_png(out, rgb565_to_rows(data, scale), W * scale, H * scale)
        print(out)


if __name__ == "__main__":
    main()
