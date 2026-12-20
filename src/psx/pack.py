"""Repack PAL track banks for the PSX loader, preserving the PBP format."""
import struct
from functools import lru_cache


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
def pack_points(data, size):
    wire = decompress(data, size)
    if any(reserved for reserved, in struct.iter_unpack('<12xI', wire)):
        raise ValueError('Unexpected nonzero fourth word in track points')
    xyz = b''.join(point for point, in struct.iter_unpack('<12s4x', wire))
    packed = compress(xyz)
    if len(packed) == len(xyz):
        raise ValueError('Compressed points indistinguishable from a stored entry')
    return len(xyz), packed


def pack_track(path):
    bank = bytearray(path.read_bytes())
    count, = struct.unpack_from('<I', bank, 0x50)
    # The loader walks backwards. Below points come faces, sections,
    # triangles and four speed-class tables. Only the higher slots vary.
    entry = struct.Struct('<III')
    toc = 0x58
    points = toc + 7 * entry.size
    offset, size, packed = entry.unpack_from(bank, points)
    end = offset + ((packed + 3) & ~3)
    if not size or size % 16 or entry.unpack_from(bank, points + entry.size)[0] != end:
        raise ValueError(f'Unexpected point entry in {path}')
    size, stream = pack_points(bytes(bank[offset:offset + packed]), size)
    entry.pack_into(bank, points, offset, size, len(stream))
    bank[offset:end] = stream + bytes(-len(stream) % 4)
    delta = offset + ((len(stream) + 3) & ~3) - end
    for pos in range(points + entry.size, toc + count * entry.size, entry.size):
        old, = struct.unpack_from('<I', bank, pos)
        struct.pack_into('<I', bank, pos, old + delta)
    return bank
