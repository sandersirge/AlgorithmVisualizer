#!/usr/bin/env python3
"""GUI smoke test: starts the app once per tab with --screenshot and checks that each picture shows
something (not a blank or single-colour window). Needs a display; on Linux CI run it under xvfb-run:

    xvfb-run -a python3 tests/gui_smoke.py build/bin/algoviz [output folder]

Only the Python standard library is used (the PNG is decoded with zlib).
"""

import collections
import os
import struct
import subprocess
import sys
import tempfile
import zlib

# (name, extra arguments)
CASES = [
    ("sorting", ["--mode", "0", "--algorithm", "merge", "--step", "40"]),
    ("sorting-hidden-panels", ["--mode", "0", "--hide", "both", "--step", "10"]),
    ("grid", ["--mode", "1", "--algorithm", "astar", "--step", "150"]),
    ("grid-maze", ["--mode", "1", "--preset", "0", "--algorithm", "bfs", "--step", "300"]),
    ("graph", ["--mode", "2", "--algorithm", "dijkstra", "--step", "12"]),
    ("graph-matrix", ["--mode", "2", "--preset", "3", "--algorithm", "floyd_warshall", "--step", "60"]),
    ("graph-scaled", ["--mode", "2", "--algorithm", "prim", "--step", "20", "--scale", "1.5"]),
    ("benchmark", ["--mode", "0", "--view", "benchmark", "--algorithm", "merge"]),
    ("race", ["--mode", "0", "--view", "race", "--step", "150"]),
    ("grid-race", ["--mode", "1", "--view", "race", "--step", "120"]),
    ("call-stack-tarjan", ["--mode", "2", "--algorithm", "tarjan", "--step", "25"]),
    ("call-stack-idastar", ["--mode", "1", "--algorithm", "idastar", "--step", "400"]),
    ("graph-path-query", ["--mode", "2", "--preset", "3", "--algorithm", "floyd_warshall", "--option", "query=E,J", "--step", "200"]),
]

MIN_COLOURS = 64          # anti-aliased text and shapes give hundreds
MAX_DOMINANT_SHARE = 0.9  # the most common colour (the background) may not cover almost everything


def read_png(path):
    """Returns (width, height, rows of (r, g, b) tuples) for 8-bit RGB or RGBA PNGs."""
    with open(path, "rb") as f:
        data = f.read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG file")
    pos, idat, header = 8, b"", None
    while pos < len(data):
        length, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if kind == b"IHDR":
            header = struct.unpack(">IIBBBBB", body)
        elif kind == b"IDAT":
            idat += body
    width, height, depth, colour, _, _, interlace = header
    if depth != 8 or colour not in (2, 6) or interlace:
        raise ValueError(f"unsupported PNG: depth {depth}, colour type {colour}, interlace {interlace}")
    channels = 4 if colour == 6 else 3
    raw = zlib.decompress(idat)
    stride = width * channels
    rows, previous = [], bytearray(stride)
    for y in range(height):
        start = y * (stride + 1)
        kind, line = raw[start], bytearray(raw[start + 1:start + 1 + stride])
        for i in range(stride):
            left = line[i - channels] if i >= channels else 0
            up = previous[i]
            up_left = previous[i - channels] if i >= channels else 0
            if kind == 1:
                line[i] = (line[i] + left) & 0xFF
            elif kind == 2:
                line[i] = (line[i] + up) & 0xFF
            elif kind == 3:
                line[i] = (line[i] + (left + up) // 2) & 0xFF
            elif kind == 4:
                p = left + up - up_left
                pa, pb, pc = abs(p - left), abs(p - up), abs(p - up_left)
                predictor = left if pa <= pb and pa <= pc else up if pb <= pc else up_left
                line[i] = (line[i] + predictor) & 0xFF
        rows.append([tuple(line[x:x + 3]) for x in range(0, stride, channels)])
        previous = line
    return width, height, rows


def check_picture(path):
    """Returns a list of problems (empty when the picture looks fine)."""
    width, height, rows = read_png(path)
    counts = collections.Counter(pixel for row in rows for pixel in row)
    problems = []
    if width < 1000 or height < 650:
        problems.append(f"window is only {width} x {height}")
    if len(counts) < MIN_COLOURS:
        problems.append(f"only {len(counts)} colours (want at least {MIN_COLOURS})")
    share = counts.most_common(1)[0][1] / (width * height)
    if share > MAX_DOMINANT_SHARE:
        problems.append(f"{share:.0%} of the pixels have the same colour")
    return problems


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    app = sys.argv[1]
    folder = sys.argv[2] if len(sys.argv) > 2 else tempfile.mkdtemp(prefix="algoviz-smoke-")
    os.makedirs(folder, exist_ok=True)
    failed = 0

    version = subprocess.run([app, "--version"], capture_output=True, text=True, timeout=60)
    if version.returncode != 0:
        print(f"FAILED --version: exit code {version.returncode}")
        failed += 1

    for name, arguments in CASES:
        picture = os.path.join(folder, name + ".png")
        if os.path.exists(picture):
            os.remove(picture)
        result = subprocess.run([app, "--screenshot", picture, *arguments], capture_output=True, text=True,
                                timeout=120)
        if result.returncode != 0 or not os.path.exists(picture):
            print(f"FAILED {name}: exit code {result.returncode}\n{result.stdout}{result.stderr}")
            failed += 1
            continue
        problems = check_picture(picture)
        if problems:
            print(f"FAILED {name}: " + "; ".join(problems))
            failed += 1
        else:
            print(f"ok     {name}  ({picture})")
    print(f"gui_smoke: {len(CASES) + 1 - failed} / {len(CASES) + 1} passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
