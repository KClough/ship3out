#!/usr/bin/env python3
"""Horizontal disparity per band between a left and right eye PPM (P6) shot.
usage: disparity.py left.ppm right.ppm [band] [x0 x1]
Prints, per band of rows, the right-eye shift (px) that best matches the left eye (+: behind the screen)."""
import sys

def load(path):
    d = open(path, 'rb').read()
    parts, i = [], 0
    while len(parts) < 4:
        while d[i:i+1].isspace(): i += 1
        j = i
        while not d[j:j+1].isspace(): j += 1
        parts.append(d[i:j]); i = j
    i += 1
    w, h = int(parts[1]), int(parts[2])
    px = d[i:i + w * h * 3]
    return w, h, [[px[(y * w + x) * 3] + px[(y * w + x) * 3 + 1] + px[(y * w + x) * 3 + 2] for x in range(w)] for y in range(h)]

w, h, L = load(sys.argv[1]); _, _, R = load(sys.argv[2])
band = int(sys.argv[3]) if len(sys.argv) > 3 else 20
x0, x1 = (int(sys.argv[4]), int(sys.argv[5])) if len(sys.argv) > 5 else (60, 340)
for y0 in range(0, h, band):
    best, err0 = None, None
    for d in range(-16, 17):
        e = 0
        for y in range(y0, min(h, y0 + band)):
            l, r = L[y], R[y]
            e += sum(abs(l[x] - r[x + d]) for x in range(x0, x1))
        if d == 0: err0 = e
        if best is None or e < best[1]: best = (d, e)
    print(f"rows {y0:3d}-{min(h, y0 + band) - 1:3d}: shift {best[0]:+3d}  (err {best[1]}, at 0 {err0})")
