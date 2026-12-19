"""Build a personal PAL disc from an existing Ship3out import."""
import hashlib
import struct
import subprocess
import sys
from pathlib import Path

program, files, iso = map(Path, sys.argv[1:])
original = (files / 'SCES_028.45').read_bytes()
# SDK entry points and absolute data pointers are specific to this pressing.
if hashlib.sha256(original).hexdigest() != '0213f5292fa1d995ebe61f42d5dbdb6614e481cb3840ac5f1521c2dfdccc0a4d':
    sys.exit('Expected the PAL Special Edition SCES_028.45 from your disc import')

base = 0x80010000
sdk = 0x8015c318 - base
payload = original[2048:]
code = program.read_bytes()
if len(code) > sdk:
    sys.exit('Native program exceeds the space before PSY-Q')
header = bytearray(2048)
header[:8] = b'PS-X EXE'
struct.pack_into('<4I', header, 0x10, base, 0, base, len(payload))
struct.pack_into('<I', header, 0x30, 0x801ffff0)
header[0x4c:0x80] = original[0x4c:0x80]
exe = iso.with_suffix('.exe')
with exe.open('wb') as out:
    out.write(header)
    out.write(code)
    # Leave the original game code out, including the assembly renderer
    # between the SDK constants and the initialized game data.
    for first, end in [(sdk, 0x8016f94c - base), (0x80173218 - base, len(payload))]:
        out.seek(2048 + first)
        out.write(payload[first:end])

startup = iso.with_name('startup.bin')
startup.write_bytes(payload[:0xc1000])  # startup banks through the last SPU sample
config = iso.with_name('system.cnf')
# Keep the PAL prefix for auto-detection, not the original game's serial
# (emulators use it to select patches and memory-card filenames).
boot = 'SCES_S3O.EXE'
config.write_bytes(f'BOOT = cdrom:\\{boot};1\r\nTCB = 5\r\nEVENT = 16\r\nSTACK = 801FFF00\r\n'.encode('ascii'))
# LIBCD reads only the first 2048 bytes of a directory. Omit the redundant
# TRACK prefix so both single- and multiplayer archives are visible.
archives = [f'WIPEOUT3/NFE.PB={files / "WIPEOUT3/NFE.PB"}']
for directory in ('WIPEOUT3', 'WIPEOUTC'):
    tracks = sorted((files / directory).glob('TRACK*.PBP'))
    if not tracks or 68 + 44 + 42 * len(tracks) > 2048:
        sys.exit(f'Unexpected archive count for {directory}: {len(tracks)}')
    archives.extend(f'{directory}/{track.name[5:]}={track}' for track in tracks)
subprocess.run(['mkisofs', '-quiet', '-iso-level', '1', '-V', 'SHIP3OUT', '-o', iso,
                '-graft-points', f'SYSTEM.CNF={config}', f'{boot}={exe}', f'STARTUP.BIN={startup}',
                *archives], check=True)
