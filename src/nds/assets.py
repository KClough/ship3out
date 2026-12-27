#!/usr/bin/env python3
"""Stage the desktop import for NitroFS, without movies or music."""
import argparse
import filecmp
from pathlib import Path
import shutil
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'psx'))
from pack import decompress


def circuit_map(bank):
    """112x112 plan and its world transform, shared by selection and race."""
    offset, size, packed = struct.unpack_from('<III', bank, 0x58 + 5 * 12)
    data = decompress(bank[offset:offset + packed], size)
    sections = list(struct.iter_unpack('<4xi4xIi4xi36x', data))
    xs = [s[2] for s in sections]
    zs = [s[3] for s in sections]
    cx = (min(xs) + max(xs)) // 2
    cz = (min(zs) + max(zs)) // 2
    span = max(max(xs) - min(xs), max(zs) - min(zs))
    scale = (104 << 20) // span
    points = [(56 + ((x - cx) * scale >> 20), 56 - ((z - cz) * scale >> 20))
              for _, _, x, z in sections]
    pixels = bytearray(112 * 14)
    for (x, y), (branch, following, _, _) in zip(points, sections):
        for dest in (following, branch):
            if dest == -1:
                continue
            u, v = points[dest]
            steps = max(abs(u - x), abs(v - y), 1)
            for i in range(steps + 1):
                a = x + ((u - x) * i + steps // 2) // steps
                b = y + ((v - y) * i + steps // 2) // steps
                pixels[b * 14 + a // 8] |= 1 << (a % 8)
    return struct.pack('<iii', cx, cz, scale) + pixels


parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('assets', type=Path, help='ship3out assets directory containing manifest.txt')
parser.add_argument('output', type=Path, help='dedicated NitroFS build directory')
parser.add_argument('tracks', type=Path, help='packed course banks from src/psx/pack.py')
args = parser.parse_args()
source = args.assets.resolve()
out = args.output.resolve()
if source == out or source in out.parents or out in source.parents:
    parser.error('assets and output must be separate directories')
if out.exists() and not (out / '.nitrofs').is_file() and any(out.iterdir()):
    parser.error('output is not a dedicated NitroFS directory')

# Retain stream extents for the sector lookup table. Only data files are opened.
manifest = []
files = {}
for line in (source / 'manifest.txt').read_text().splitlines():
    lba, sectors, size, kind, name = line.split(maxsplit=4)
    if kind == 'audio':
        continue
    if kind not in ('data', 'stream') or Path(name).is_absolute() or '..' in Path(name).parts:
        parser.error(f'invalid manifest entry: {line}')
    if kind == 'data':
        src = source / 'files' / name
        if not src.is_file() or src.stat().st_size != int(size):
            parser.error(f'missing or incorrect size: {src}')
        if src.match('WIPEOUT*/TRACK*.PBP'):
            src = args.tracks / f'{src.parent.name}-{src.name}'
            size = src.stat().st_size
            if size > int(sectors) * 2048:
                parser.error(f'packed course exceeds original disc extent: {name}')
            line = f'{lba} {sectors} {size} {kind} {name}'
        files[out / 'files' / name] = src
    manifest.append(line + '\n')
if not files:
    parser.error('no data files in manifest')

out.mkdir(parents=True, exist_ok=True)
stamp = out / '.nitrofs'
if not stamp.exists():
    stamp.touch()
previews = set()
for dst, src in files.items():
    changed = not dst.is_file() or not filecmp.cmp(src, dst, shallow=False)
    if changed:
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, dst)
        stamp.touch()
    if src.match('WIPEOUT*-TRACK*.PBP'):
        preview = out / (src.stem + '.map')
        previews.add(preview)
        if changed or not preview.exists() or preview.stat().st_mtime_ns < max(
                src.stat().st_mtime_ns, Path(__file__).stat().st_mtime_ns):
            preview.write_bytes(circuit_map(src.read_bytes()))
            stamp.touch()
for path in out.glob('WIPEOUT*-TRACK*.map'):
    if path not in previews:
        path.unlink()
        stamp.touch()
index = out / 'manifest.txt'
text = ''.join(manifest)
if not index.exists() or index.read_text() != text:
    index.write_text(text)
    stamp.touch()
for path in (out / 'files').rglob('*'):
    if path.is_file() and path not in files:
        path.unlink()
        stamp.touch()
