#!/usr/bin/env python3
"""Draws the app icon and writes it in every format the packages need (standard library only):

    res/algoviz.png      256 x 256  Linux desktop file / AppImage
    res/algoviz-128.png  128 x 128  window icon (embedded into the program on Linux and macOS)
    res/algoviz.ico      16-256     Windows: the .exe and the window
    res/algoviz.icns     16-1024    macOS app bundle

Run it again after changing the drawing:  python3 res/make_icons.py
"""

import pathlib
import struct
import zlib

HERE = pathlib.Path(__file__).resolve().parent

# Colours of the app's theme (src/gui/theme.hpp)
BACKGROUND_TOP = (46, 51, 66)
BACKGROUND_BOTTOM = (26, 28, 36)
BORDER = (78, 86, 110)
SORTED = (90, 190, 120)
COMPARE = (240, 200, 70)
BAR = (110, 130, 170)

# Five bars, nearly sorted: three in their final place, two being compared. (x0, x1, top) in [0, 1]
BASELINE = 0.80
BARS = [
    (0.195, 0.290, 0.56, SORTED),
    (0.320, 0.415, 0.46, SORTED),
    (0.445, 0.540, 0.36, SORTED),
    (0.570, 0.665, 0.18, COMPARE),
    (0.695, 0.790, 0.28, COMPARE),
]


def inside_rounded(x, y, x0, y0, x1, y1, r):
    if x < x0 or x > x1 or y < y0 or y > y1:
        return False
    cx = min(max(x, x0 + r), x1 - r)
    cy = min(max(y, y0 + r), y1 - r)
    return (x - cx) ** 2 + (y - cy) ** 2 <= r * r


def colour_at(x, y):
    """RGBA of the drawing at (x, y) in [0, 1] x [0, 1]."""
    if not inside_rounded(x, y, 0.06, 0.06, 0.94, 0.94, 0.2):
        return (0, 0, 0, 0)
    for x0, x1, top, colour in BARS:
        if inside_rounded(x, y, x0, top, x1, BASELINE + 0.03, 0.025) and y <= BASELINE:
            return colour + (255,)
    if 0.17 <= x <= 0.83 and BASELINE + 0.035 <= y <= BASELINE + 0.06:
        return BAR + (255,)  # the floor the bars stand on
    if not inside_rounded(x, y, 0.075, 0.075, 0.925, 0.925, 0.185):
        return BORDER + (255,)
    t = (y - 0.06) / 0.88
    return tuple(round(a + (b - a) * t) for a, b in zip(BACKGROUND_TOP, BACKGROUND_BOTTOM)) + (255,)


def render(size):
    """RGBA rows, anti-aliased by averaging several samples per pixel."""
    samples = 8 if size <= 64 else 4 if size <= 256 else 2
    rows = []
    for py in range(size):
        row = bytearray()
        for px in range(size):
            r = g = b = a = 0
            for sy in range(samples):
                for sx in range(samples):
                    x = (px + (sx + 0.5) / samples) / size
                    y = (py + (sy + 0.5) / samples) / size
                    cr, cg, cb, ca = colour_at(x, y)
                    r += cr * ca
                    g += cg * ca
                    b += cb * ca
                    a += ca
            if a == 0:
                row += bytes(4)
            else:
                row += bytes((round(r / a), round(g / a), round(b / a), round(a / samples**2)))
        rows.append(bytes(row))
    return rows


def png(rows):
    size = len(rows)

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    raw = b"".join(b"\x00" + row for row in rows)
    header = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")


def ico(images):
    """Windows icon with PNG-compressed entries (supported since Windows Vista)."""
    header = struct.pack("<HHH", 0, 1, len(images))
    offset = 6 + 16 * len(images)
    directory, data = b"", b""
    for size, image in images:
        side = 0 if size >= 256 else size  # 0 means 256
        directory += struct.pack("<BBBBHHII", side, side, 0, 0, 1, 32, len(image), offset + len(data))
        data += image
    return header + directory + data


def icns(images):
    types = {16: b"icp4", 32: b"icp5", 64: b"icp6", 128: b"ic07", 256: b"ic08", 512: b"ic09", 1024: b"ic10"}
    body = b"".join(types[size] + struct.pack(">I", 8 + len(image)) + image for size, image in images)
    return b"icns" + struct.pack(">I", 8 + len(body)) + body


def main():
    sizes = [16, 20, 24, 32, 40, 48, 64, 128, 256, 512, 1024]
    images = {}
    for size in sizes:
        images[size] = png(render(size))
        print(f"rendered {size} x {size}")
    (HERE / "algoviz.png").write_bytes(images[256])
    (HERE / "algoviz-128.png").write_bytes(images[128])
    (HERE / "algoviz.ico").write_bytes(ico([(s, images[s]) for s in (16, 20, 24, 32, 40, 48, 64, 256)]))
    (HERE / "algoviz.icns").write_bytes(icns([(s, images[s]) for s in (16, 32, 64, 128, 256, 512, 1024)]))
    print("wrote algoviz.png, algoviz-128.png, algoviz.ico, algoviz.icns")


if __name__ == "__main__":
    main()
