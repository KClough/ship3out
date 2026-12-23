#!/usr/bin/env python3
"""The game's STR movies as ETC1 textures, which the 3DS GPU reads as they are: movie_convert.py strdir outdir
From your own disc (movie_extract.py): do not share the result. Needs ffmpeg and devkitPro's tex3ds. File: "S3MV", u32 width, height, tile rows, frames,
bytes a frame, then each frame's 8x8 tiles, 40 a row (frame n of the STR headers is number n - 1 here)."""
import os, struct, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
src, out = Path(sys.argv[1]), Path(sys.argv[2])
only = sys.argv[3:]
TEX3DS = os.environ.get('TEX3DS') or os.environ.get('DEVKITPRO', '/opt/devkitpro') + '/tools/bin/tex3ds'
out.mkdir(parents=True, exist_ok=True)
for m in sorted(src.glob('*.STR')):
    if only and m.stem not in only: continue
    w, h = map(int, subprocess.check_output(['ffprobe', '-v', 'error', '-select_streams', 'v:0', '-show_entries',
               'stream=width,height', '-of', 'csv=p=0', str(m)], text=True).strip().strip(',').split(',')[:2])
    rows = (h + 7) // 8
    with tempfile.TemporaryDirectory() as t:
        t = Path(t)
        subprocess.check_call(['ffmpeg', '-v', 'error', '-i', str(m), '-an', '-fps_mode', 'passthrough', '-vf',
            'scale=sws_flags=accurate_rnd+full_chroma_int+full_chroma_inp+bilinear,format=rgb24,pad=512:256:0:0:black', '-compression_level', '1', str(t / '%05d.png')])
        pngs = sorted(t.glob('*.png'))
        def conv(p):  # (tex3ds runs a thread a core itself: two at a time are enough)
            o = p.with_suffix('.raw')
            subprocess.check_call([TEX3DS, '-f', 'etc1', '-q', 'high', '-z', 'none', '-r', '-o', str(o), str(p)])
            d = o.read_bytes(); o.unlink()
            d = d[-65536:]  # (after its 4-byte compression header)
            assert len(d) == 65536
            return b''.join(d[r * 64 * 32:r * 64 * 32 + w // 8 * 32] for r in range(rows))
        size = w // 8 * 32 * rows
        with ThreadPoolExecutor(2) as ex, open(out / (m.stem + '.etc'), 'wb') as f:
            f.write(struct.pack('<4s5I', b'S3MV', w, h, rows, len(pngs), size))
            for d in ex.map(conv, pngs): assert len(d) == size; f.write(d)
    print(m.stem, w, h, len(pngs), 'frames', (out / (m.stem + '.etc')).stat().st_size, flush=True)
