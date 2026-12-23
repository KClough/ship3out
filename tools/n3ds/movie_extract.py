#!/usr/bin/env python3
"""Extract the STR movies (raw 2352-byte sectors) from your own disc image: movie_extract.py disc.bin outdir"""
import os, struct, sys
SEC = 2352
f = open(sys.argv[1], 'rb'); out = sys.argv[2]
os.makedirs(out, exist_ok=True)
def data(lba):
    f.seek(lba * SEC); return f.read(SEC)[24:24 + 2048]
root = data(16)[156:190]
def walk(lba, size):
    for s in range((size + 2047) // 2048):
        d = data(lba + s); p = 0
        while p < 2048 and d[p]:
            n = d[p]; r = d[p:p + n]; p += n
            nl = r[32]; name = r[33:33 + nl]
            if name in (b'\0', b'\1'): continue
            l, sz = struct.unpack_from('<I', r, 2)[0], struct.unpack_from('<I', r, 10)[0]
            if r[25] & 2: yield from walk(l, sz)
            else: yield name.decode().split(';')[0], l, sz
for name, lba, size in walk(struct.unpack_from('<I', root, 2)[0], struct.unpack_from('<I', root, 10)[0]):
    if not name.endswith('.STR'): continue
    n = size // 2048; f.seek(lba * SEC); raw = f.read(n * SEC)
    frames = {}; dims = set(); audio = 0
    for i in range(n):
        s = raw[i * SEC:(i + 1) * SEC]
        if s[18] & 0x04: audio += 1
        elif struct.unpack_from('<I', s, 24)[0] == 0x80010160:
            c, cn, fr, sz, w, h = struct.unpack_from('<HHIIHH', s, 28)
            frames.setdefault(fr, i); dims.add((w, h))
    k = sorted(frames)
    if k: print(f"{name} lba {lba} sectors {n} {n/150:.1f}s frames {len(k)} ({k[0]}..{k[-1]}) dims {dims} fps {len(k)*150/n:.2f} audio {audio}")
    else: print(name, 'no video', n)
    open(os.path.join(out, name), 'wb').write(raw)
