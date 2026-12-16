#!/usr/bin/env python3
"""Compare a citro3d shot (400x240 PPM) with its software picture (<name>_sw.ppm, the scanout).
usage: hwdiff.py name.ppm name_sw.ppm out.ppm  -> side by side: hw | sw on the screen's layout | diff x4
Prints the mean difference and the worst 40x40 blocks."""
import sys

def load(path):
    d = open(path, 'rb').read(); parts, i = [], 0
    while len(parts) < 4:
        while d[i:i+1].isspace(): i += 1
        j = i
        while not d[j:j+1].isspace(): j += 1
        parts.append(d[i:j]); i = j
    i += 1; w, h = int(parts[1]), int(parts[2])
    return w, h, d[i:i + w * h * 3]

hw_w, hw_h, hw = load(sys.argv[1]); sw_w, sw_h, sw = load(sys.argv[2])
out = bytearray(hw_w * 3 * hw_h * 3)
blocks = {}
total = 0
for y in range(hw_h):
    sy = min(sw_h - 1, y * sw_h // 240)
    for x in range(hw_w):
        a = hw[(y * hw_w + x) * 3:(y * hw_w + x) * 3 + 3]
        if 40 <= x < 360:
            sx = min(sw_w - 1, (x - 40) * sw_w // 320)
            b = sw[(sy * sw_w + sx) * 3:(sy * sw_w + sx) * 3 + 3]
        else:
            b = bytes(3)
        d = sum(abs(a[k] - b[k]) for k in range(3)) // 3
        total += d
        key = (x // 40, y // 40)
        blocks[key] = blocks.get(key, 0) + d
        o = (y * hw_w * 3 + x) * 3
        out[o:o + 3] = a
        out[o + hw_w * 3:o + hw_w * 3 + 3] = b
        v = min(255, d * 4)
        out[o + hw_w * 6:o + hw_w * 6 + 3] = bytes((v, v, v))
open(sys.argv[3], 'wb').write(b'P6\n%d %d\n255\n' % (hw_w * 3, hw_h) + bytes(out))
print(f"mean diff {total / (hw_w * hw_h):.1f}")
for (bx, by), s in sorted(blocks.items(), key=lambda kv: -kv[1])[:5]:
    print(f"  block x{bx * 40}-{bx * 40 + 39} y{by * 40}-{by * 40 + 39}: {s / 1600:.1f}")
