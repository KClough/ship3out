"""Repack PAL track banks for the PSX loader, preserving the PBP format."""
import struct
from collections import Counter
import sys
from pathlib import Path
from functools import lru_cache
from math import isqrt


# Same MSB-first stream as game/resource_lzss.c. The ring starts at 1;
# offset zero is the end marker, even after wrapping.
MASK = 0x1fff


def decompress(data, size):
    if len(data) == size:
        return data
    source = iter(data)
    bits = count = 0

    def read(n):
        nonlocal bits, count
        while count < n:
            bits = bits << 8 | next(source)
            count += 8
        count -= n
        result = bits >> count
        bits &= (1 << count) - 1
        return result

    out = bytearray()
    while True:
        if read(1):
            out.append(read(8))
        else:
            offset = read(13)
            if not offset:
                break
            distance = ((len(out) - offset) & MASK) + 1
            for _ in range(read(4) + 3):
                out.append(out[-distance])
    if len(out) != size:
        raise ValueError('Incorrect LZSS entry size')
    return out


def compress(data):
    out = bytearray()
    bits = count = 0

    def emit(value, n):
        nonlocal bits, count
        bits = bits << n | value
        count += n
        while count >= 8:
            count -= 8
            out.append(bits >> count)
            bits &= (1 << count) - 1

    # Chain positions with the same three-byte prefix, newest first.
    latest = {}
    previous = [-1] * len(data)
    pos = 0
    while pos < len(data):
        length = 1
        limit = min(18, len(data) - pos)
        if limit >= 3:
            start = latest.get(data[pos:pos + 3], -1)
            while start >= max(0, pos - MASK - 1):
                n = 3
                while n < limit and data[start + n] == data[pos + n]:
                    n += 1
                if n > length:
                    length, offset = n, (start + 1) & MASK
                    if n == limit:
                        break
                start = previous[start]
        if length == 1:
            emit(0x100 | data[pos], 9)
        else:
            emit(offset << 4 | (length - 3), 18)
        for i in range(pos, pos + length):
            if (i + 1) & MASK:
                key = data[i:i + 3]
                previous[i] = latest.get(key, -1)
                latest[key] = i
        pos += length
    emit(0, 14 + (-count - 14) % 8)
    return out


# Single/split and alternate banks often share the same point stream.
@lru_cache(maxsize=None)
def pack_points(data, size, sections):
    wire = decompress(data, size)
    xyz = bytearray(size // 2)
    # Eight wave steps per section. Even if every section shared the same
    # point for all three moving corners, raising it must not wrap Y.
    min_y = -0x800000 + sections * 8 * (250 + 200 + 200)
    for i, (x, y, z, reserved) in enumerate(struct.iter_unpack('<iiiI', wire)):
        if reserved:
            raise ValueError('Unexpected nonzero fourth word in track points')
        # The mirrored X coordinate must also fit.
        if not (-0x80000 < x < 0x80000 and -0x80000 <= z < 0x80000 and min_y <= y < 0x800000):
            raise ValueError(f'Track point {i} outside PSX range: {(x, y, z)}')
        struct.pack_into('<Q', xyz, 8 * i, (x & 0xfffff) | ((y & 0xffffff) << 20) | ((z & 0xfffff) << 44))
    packed = compress(bytes(xyz))
    if len(packed) == len(xyz):
        raise ValueError('Compressed points indistinguishable from a stored entry')
    return len(xyz), packed


def share_vertex_colors(stream, start, vertices, faces):
    """Only GT3/GT4 reverse both indices and colours when mirrored."""
    if len(faces) * 8 <= vertices * 2:
        return
    votes = [Counter() for _ in range(vertices)]
    for offset, ids in faces:
        for i, color in enumerate(ids):
            votes[stream[offset + 4 + i]][color] += 1
    table = [max(v, key=v.get) if v else 0 for v in votes]
    shared = [offset for offset, ids in faces
              if all(table[stream[offset + 4 + i]] == color for i, color in enumerate(ids))]
    if len(shared) * 8 <= vertices * 2:
        return
    # The loader consumes this byte before installing the native table pointer.
    stream[start + 24] = 1
    cursor = start + 52 + vertices * 6
    records = bytearray(struct.pack(f'<{vertices}H', *table))
    for offset in shared:
        stream[offset + 1] |= 0x80
        records.extend(stream[cursor:offset + 8])
        cursor = offset + 16
    records.extend(stream[cursor:])
    stream[start + 52 + vertices * 6:] = records


@lru_cache(maxsize=None)
def scenery(data, size):
    """Keep the native object header and paired XYZ layout. Share UVs and
    exact four-byte colours; indices stay inline for early clipping."""
    wire = decompress(data, size)
    materials, colors, owners = {}, {}, {}
    stream = bytearray()
    strides = (0, 12, 24, 12, 24, 20, 28, 24, 36)
    pos = 0
    while pos < size:
        owners[pos] = len(owners)
        header = wire[pos:pos + 52]
        vertices = (header[16] + 2) & ~1
        count, radius = struct.unpack_from('>hi', header, 18)
        if count <= 0 or any(header[32:36]):
            raise ValueError('Invalid bare scenery object')
        start = len(stream)
        faces = []
        stream.extend(header[:18])
        stream.extend(struct.pack('<hi16xiii', count, radius, *struct.unpack_from('>iii', header, 40)))
        pos += 52
        xyz = wire[pos:pos + 6 * vertices]
        coords = struct.unpack(f'>{3 * vertices}h', xyz)
        stream.extend(struct.pack(f'<{3 * vertices}h', *coords))
        # Each pair stores XYZ, ZXY. Include the padding vertex used by
        # whole-model rejection. Byte 17 is spare in static scenery only.
        squared = max(x*x + y*y + z*z for x, y, z in struct.iter_unpack('>hhh', xyz))
        units = 1 + isqrt(squared) // 128
        stream[start + 17] = units if units <= 255 else 0
        pos += len(xyz)
        for _ in range(count):
            kind, flags = wire[pos:pos + 2]
            if not 1 <= kind <= 8:
                raise ValueError('Unsupported scenery face')
            face = bytes(wire[pos:pos + strides[kind]])
            pos += len(face)
            quad = kind in (3, 4, 7, 8)
            ix = 4 if kind & 1 else 12 if kind == 6 else 16
            material = 0
            if not kind & 1:
                texture, = struct.unpack_from('>h', face, 10 if kind == 6 else 2)
                uv = 4 if kind == 6 else 8
                if flags & 0x1c:
                    flags = flags & 3 | 4
                key = struct.pack('<hBB8s', texture, flags & 4, 4 if quad else 3,
                                  face[uv:uv + (8 if quad else 6)])
                material = materials.setdefault(key, len(materials))
            if flags & 0x80:
                raise ValueError('Scenery flags conflict with shared colour marker')
            stream.extend(struct.pack('<BBH', kind, flags, material))
            stream.extend(face[ix:ix + 4])
            if kind < 5:
                stream.extend(face[ix + 4:])
            else:
                words = [face[i:i + 4] for i in range(ix + 4, len(face), 4)]
                # Winding reverses RGB, not the unused fourth byte.
                if kind in (6, 8) and len({word[3] for word in words}) != 1:
                    raise ValueError('Inconsistent scenery colour padding')
                ids = [colors.setdefault(word, len(colors)) for word in words]
                if kind in (6, 8):
                    faces.append((len(stream) - 8, ids))
                stream.extend(struct.pack('<4H', *(ids if quad else ids + [0])))
        share_vertex_colors(stream, start, vertices, faces)
    if pos != size:
        raise ValueError('Truncated scenery bank')
    raw = (struct.pack('<III', len(owners), len(materials), len(colors)) +
           b''.join(materials) + b''.join(colors) + stream)
    return len(raw), compress(raw), owners


@lru_cache(maxsize=None)
def triangles(data, size, sections, model_data, model_size):
    owners = scenery(model_data, model_size)[2]
    wire = decompress(data, size)
    table = bytearray(2 * (sections + 1))
    pos = 0
    for i in range(sections):
        struct.pack_into('<H', table, i * 2, len(table) // 2)
        span, count = wire[pos:pos + 2]
        end = pos + span
        pos += 2
        for _ in range(count):
            stride = (14, 24, 20, 30)[wire[pos + 10] >> 6]
            owner, = struct.unpack_from('<I', wire, pos + 6)
            table.extend(wire[pos:pos + stride])
            if owner != 0xffffffff:
                struct.pack_into('<I', table, len(table) - stride + 6, owners[owner])
            pos += stride
        if pos > end or end > size:
            raise ValueError('Truncated triangle group')
        pos = end
    struct.pack_into('<H', table, sections * 2, len(table) // 2)
    return len(table), compress(bytes(table))


def pack_track(path):
    bank = bytearray(path.read_bytes())
    count, = struct.unpack_from('<I', bank, 0x50)
    entry = struct.Struct('<III')
    toc = 0x58
    entries = list(entry.iter_unpack(bank[toc:toc + count * entry.size]))

    def source(index):
        offset, size, packed = entries[index]
        return bytes(bank[offset:offset + packed]), size

    # TOC slots below the animation bank are fixed across race variants.
    models = source(10)
    sections = entries[5][1] // 64
    changes = {10: scenery(*models)[:2], 7: pack_points(*source(7), sections),
               4: triangles(*source(4), sections, *models)}
    delta = 0
    for i, (offset, size, packed) in enumerate(entries):
        offset += delta
        if i in changes:
            size, data = changes[i]
            end = offset + ((packed + 3) & ~3)
            if entries[i + 1][0] + delta != end or size == len(data):
                raise ValueError(f'Unexpected archive layout in {path}, entry {i}')
            packed = len(data)
            bank[offset:end] = data + bytes(-packed % 4)
            delta += offset + ((packed + 3) & ~3) - end
        entry.pack_into(bank, toc + i * entry.size, offset, size, packed)
    return bank


if __name__ == '__main__':
    output = Path(sys.argv[1])
    output.mkdir(parents=True, exist_ok=True)
    for track in map(Path, sys.argv[2:]):
        (output / f'{track.parent.name}-{track.name}').write_bytes(pack_track(track))
