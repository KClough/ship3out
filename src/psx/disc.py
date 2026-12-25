"""Build a personal PAL disc from an existing Ship3out import."""
import hashlib
import re
import struct
import subprocess
import sys
from pathlib import Path
from pack import compress
from movies import pack_movie
from boot_logo import boot_logo

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools'))
from language_packs import encode, languages, translations

program, files, iso, staging, font_tool = map(Path, sys.argv[1:])
original = (files / 'SCES_028.45').read_bytes()
# SDK entry points and absolute data pointers are specific to this pressing.
if hashlib.sha256(original).hexdigest() != '0213f5292fa1d995ebe61f42d5dbdb6614e481cb3840ac5f1521c2dfdccc0a4d':
    sys.exit('Expected the PAL Special Edition SCES_028.45 from your disc import')

base = 0x80010000
# The VLC decoder immediately precedes libgte. Its first 572 bytes
# overlap the course arena, which is only reused after the movies.
sdk = 0x8015bdc4 - base
payload = original[2048:]

# Use the same six width spans and TIM bank as startup_fonts. Only the
# packed images and ready-to-draw tables go on the disc.
widths = (0x80173c74, 0x80173cd8, 0x80173de8, 0x80173d30, 0x80173ea0, 0x80173f0c)
bank = payload[0x2c010:0x321d0]
header_size = 4 + 27 * 4
image_bytes = sum(struct.unpack_from('<27I', bank, 4))
names = b''.join(encode(tag, name) for tag, _, _, name, _ in languages)
generated = subprocess.run([font_tool, '--scripts', names], check=True, stdout=subprocess.PIPE,
                           input=b''.join(payload[w-base:w-base+200] for w in widths) + bank).stdout
layout_size, = struct.unpack_from('<I', generated)
layouts = generated[4:-image_bytes]
images = generated[-image_bytes:]
extra = program.with_suffix('.extra').read_bytes()
extra_base = 0x801708d0  # .race_extra in game.ld
if not extra or extra_base + len(extra) > 0x80173218:
    sys.exit('Invalid resident race code layout')
if not layouts or not layout_size or ((layout_size + 3) & ~3) > extra_base - 0x8016f94c or len(layouts) % layout_size:
    sys.exit('Invalid script font layout')
fonts = []
for script, offset in enumerate(range(0, len(layouts), layout_size)):
    path = iso.with_name(f'FONT{script}.BIN')
    path.write_bytes(layouts[offset:offset+layout_size])
    fonts.append(f'{path.name}={path}')
font_bank = bank[:header_size] + compress(images)
if len(font_bank) > 0x2484c:
    sys.exit('Font bank overlaps shadow pixels')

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
    out.seek(2048 + 0x8016f94c - base)  # psx_fonts in game.ld
    out.write(layouts[:layout_size])  # Latin at boot
    out.seek(2048 + extra_base - base)
    out.write(extra)

# Strip 20 sectors between the last bank and the first model. Keep retail
# addresses in the sample table: ship_executable_at translates the suffix.
startup = iso.with_name('startup.bin')
with startup.open('wb') as out:
    # The first live asset in this window is SHADOW_PIXELS. Put the
    # larger font bank in the unused prefix, keeping HUD offsets fixed.
    out.write(font_bank)
    out.seek(0x2484c)
    out.write(payload[0x2484c:0x2c010])
    out.seek(0x321d0)
    out.write(payload[0x321d0:0x80048004 - base])
    out.write(payload[0x80052004 - base:0xc1000])


def retail_messages(selector, address):
    # The first five tables terminate at semicolons or control bytes.
    # The raw alternate instead walks NULs into the following model data.
    stop = re.compile(rb'[;\x00-\x0d]' if selector < 5 else rb'\x00')
    pos = address - base
    result = []
    for _ in range(346):
        end = stop.search(payload, pos, 0x80053dc8 - base).start()
        result.append(payload[pos:end])
        pos = end + 1
        while payload[pos] < 14:
            pos += 1
    return result


def pack_language(messages):
    # A literal ends in NUL. A leading NUL instead introduces a 16-bit
    # offset into a literal, so aliases need no extra RAM or decoding buffer.
    packed = bytearray()
    ends = []
    aliases = []
    for i, text in enumerate(messages):
        # The first longest match is always stored literally. Short strings
        # are as cheap as a reference; an empty string needs the escape.
        owner = i
        if not text or len(text) > 2:
            owner = max((j for j, s in enumerate(messages) if s.endswith(text)),
                        key=lambda j: len(messages[j]))
        if owner == i and text:
            packed.extend(text)
            packed.append(0)
        else:
            aliases.append((len(packed), owner, len(text)))
            packed.extend(b'\0\0\0')
        ends.append(len(packed) - 1)
    for pos, owner, length in aliases:
        struct.pack_into('<H', packed, pos + 1, ends[owner] - length)
    return packed


language_files = []
tables = (0x8004d208, 0x8004b4f4, 0x80049bf0, 0x8004eeec, 0x80048004, 0x80050c30)
additional = translations()
english = retail_messages(2, tables[2])
for selector in range(len(tables) + len(additional)):
    if selector < len(tables):
        messages = english if selector == 2 else retail_messages(selector, tables[selector])
    else:
        messages = [fallback if text is None else text
                    for text, fallback in zip(additional[selector], english, strict=True)]
    packed = pack_language(messages)
    if selector >= 16 or len(packed) > 8384:
        sys.exit(f'Language {selector} exceeds PSX selector or message capacity')
    path = iso.with_name(f'LANG{selector:X}.BIN')
    path.write_bytes(packed)
    language_files.append(f'{path.name}={path}')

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
    for track in tracks:
        packed = staging / f'{directory}-{track.name}'
        archives.append(f'{directory}/{track.name[5:]}={packed}')
movies = []
for name in ('PSYG.STR', 'PSYGLEED.STR', 'WO3.STR'):
    packed = staging / name
    pack_movie(files / name, packed)
    movies.append(f'{name}={packed}')
subprocess.run(['mkisofs', '-quiet', '-iso-level', '1', '-V', 'SHIP3OUT', '-o', iso,
                '-graft-points', f'SYSTEM.CNF={config}', f'{boot}={exe}', f'STARTUP.BIN={startup}',
                f'BOOT.BIN={program.with_suffix(".boot")}', f'MENU.BIN={program.with_suffix(".menu")}',
                f'COURSE.BIN={program.with_suffix(".loader")}', *fonts, *language_files, *movies, *archives], check=True)

# The BIOS reads the PAL licence text and logo outside the ISO filesystem.
# Preserve the original sector 4 spacing, including the split in "Europe".
with iso.open('r+b') as image:
    image.seek(4 * 2048)
    image.write(b'          Licensed  by          Sony Computer Entertainment Euro pe   ')
    image.seek(5 * 2048)
    image.write(boot_logo())
