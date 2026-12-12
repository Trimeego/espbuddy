"""Replay a sheet's G-code files in order on a stock height-map and report every rapid (G0) that touches foam.

    .venv/bin/python gcheck.py build/insert/kerf-out      # every sheet in the folder

A file's header gives the stock thickness ("stock 38.50 mm") and the bit ("T5 ... 6.350 mm"); ball bits are named
"ball". X0 Y0 is the stock's lower-left corner, Z0 the bed.
"""
import math
import pathlib
import re
import sys
from collections import defaultdict

import numpy as np

PX = 0.5
STEP = 0.25
TOL = 0.15                      # a rapid may pass this close to material (path sampling and the grid)
SW, SL = 201.0, 252.0
WORD = re.compile(r"([GXYZIJF])\s*(-?\d*\.?\d+)")


def tool(r, ball):
    """The cells round the bit (offsets from the cell under its centre), wide enough for any position in that cell."""
    k = int(math.ceil(r / PX)) + 1
    dy, dx = np.mgrid[-k:k + 1, -k:k + 1]
    return dy.ravel(), dx.ravel(), r, ball


def moves(path):
    """(kind, points) per move: points every STEP mm along it, arcs included."""
    x = y = 0.0
    z = 60.0
    g = 0
    for line in open(path):
        line = line.split("(")[0].strip()
        if not line:
            continue
        w = dict((a, float(b)) for a, b in WORD.findall(line) if a != "G")
        for gc in re.findall(r"G(\d+)", line):
            if gc in ("0", "1", "2", "3"):
                g = int(gc)
        if not any(a in w for a in "XYZ"):
            continue
        nx, ny, nz = w.get("X", x), w.get("Y", y), w.get("Z", z)
        if g in (2, 3):
            cx, cy = x + w.get("I", 0), y + w.get("J", 0)
            r = math.hypot(x - cx, y - cy)
            a0, a1 = math.atan2(y - cy, x - cx), math.atan2(ny - cy, nx - cx)
            if g == 2:
                while a1 >= a0 - 1e-9:
                    a1 -= 2 * math.pi
            else:
                while a1 <= a0 + 1e-9:
                    a1 += 2 * math.pi
            n = max(2, int(abs(a1 - a0) * r / STEP) + 1)
            t = np.linspace(0, 1, n)
            pts = np.c_[cx + r * np.cos(a0 + (a1 - a0) * t), cy + r * np.sin(a0 + (a1 - a0) * t), z + (nz - z) * t]
        else:
            n = max(2, int(math.dist((x, y, z), (nx, ny, nz)) / STEP) + 1)
            t = np.linspace(0, 1, n)[:, None]
            pts = np.array([x, y, z]) + (np.array([nx, ny, nz]) - np.array([x, y, z])) * t
        yield (0 if g == 0 else 1), line, pts
        x, y, z = nx, ny, nz


def sheet(files):
    head = open(files[0]).read(400)
    top = float(re.search(r"stock (\d+\.?\d*) mm", head).group(1))
    W, H = int(SW / PX), int(SL / PX)
    stock = np.full((H, W), top)
    hits = []
    for f in files:
        h = open(f).read(400)
        dia = float(re.search(r"T\d+ [^,)]*?, (\d+\.\d+) mm\)", h).group(1))
        dy, dx, r, ball = tool(dia / 2, "ball" in h)
        for kind, line, pts in moves(f):
            for px, py, pz in pts:
                i = int(px // PX) + dx
                j = int(py // PX) + dy
                d2 = ((i + 0.5) * PX - px) ** 2 + ((j + 0.5) * PX - py) ** 2
                # cutting: every cell whose centre the bit covers; a rapid: only cells clearly inside it
                reach = r if kind else r - TOL
                ok = (i >= 0) & (i < W) & (j >= 0) & (j < H) & (d2 <= reach * reach)
                if not ok.any():
                    continue
                lift = (r - np.sqrt(np.maximum(r * r - d2[ok], 0))) if ball else 0.0
                ii, jj, surf = i[ok], j[ok], pz + lift
                under = stock[jj, ii]
                if kind == 0:
                    d = (under - surf).max()
                    if d > 0.05:
                        hits.append((pathlib.Path(f).name, line, round(px, 1), round(py, 1), round(d, 2)))
                else:
                    stock[jj, ii] = np.minimum(under, surf)
    return hits


def main():
    out = pathlib.Path(sys.argv[1])
    groups = defaultdict(list)
    for f in sorted(out.glob("*.gcode")):
        groups[re.sub(r"-\d+-T\d+\.gcode$", "", f.name)].append(str(f))
    bad = 0
    for name, files in groups.items():
        hits = sheet(files)
        worst = {}
        for fn, line, x, y, d in hits:                       # one line per G0 move: its deepest point
            if d > worst.get((fn, line), (0,))[0]:
                worst[(fn, line)] = (d, x, y)
        print(f"{name}: {len(worst)} rapid moves through foam")
        for (fn, line), (d, x, y) in sorted(worst.items(), key=lambda kv: -kv[1][0])[:10]:
            print(f"    {fn}: '{line}' {d} mm deep at ({x}, {y})")
        bad += len(worst)
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
