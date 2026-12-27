"""Repacketize the PAL startup STRs for a 2048-byte/sector data track."""
import struct
from pathlib import Path

# At 2x the drive supplies six sectors per 25 Hz frame. Pool eight frames
# so that a large picture can borrow space from smaller neighbours. Three
# XA sectors supply exactly eight frames of 18.9 kHz stereo sound.
FRAMES = 8
GROUP = FRAMES * 6 * 2048
CHANNEL = FRAMES * 27 * 16


def unpack(path):
    pictures = []
    channels = [bytearray(), bytearray()]
    picture = bytearray()
    with path.open('rb') as stream:
        while record := stream.read(2336):
            if len(record) != 2336 or record[:4] != record[4:8]:
                raise ValueError(f'{path}: expected imported Mode 2 sectors')
            if record[2] & 4:
                if record[3] != 5:
                    raise ValueError(f'{path}: expected 4-bit 18.9 kHz stereo XA')
                # XA and SPU share the predictor/shift byte and the same 28
                # signed nibbles per block. Deinterleave without transcoding.
                for base in range(8, 2312, 128):
                    for pair in range(4):
                        data = record[base + 16 + pair:base + 128:4]
                        for side, channel in enumerate(channels):
                            channel.extend((record[base + 4 + pair * 2 + side], 0))
                            shift = side * 4
                            channel.extend(((lo >> shift) & 15) | ((hi >> shift) << 4 & 240)
                                           for lo, hi in zip(data[::2], data[1::2]))
            elif record[2] & 8:
                magic, part, parts, frame, size, width, height, words = struct.unpack_from('<IHHIIHHH', record, 8)
                if (magic != 0x80010160 or part * 2016 != len(picture) or frame != len(pictures) + 1 or
                        width != 320 or height not in (155, 192) or words >= 0xf000 // 4):
                    raise ValueError(f'{path}: invalid STR frame {frame}')
                picture.extend(record[40:2056])
                if part + 1 == parts:
                    if not 8 <= size <= len(picture) or size % 4 or picture[:8] != record[28:36]:
                        raise ValueError(f'{path}: invalid VLC payload at frame {frame}')
                    pictures.append(picture[:size])
                    picture.clear()
    if picture or not pictures or len(channels[0]) < len(pictures) * 27 * 16:
        raise ValueError(f'{path}: incomplete movie')
    return pictures, channels


def pack_movie(source: Path, destination: Path):
    pictures, channels = unpack(source)
    with destination.open('wb') as out:
        for i in range(0, len(pictures), FRAMES):
            start = out.tell()
            # The player indexes VLC streams by word, not byte offset.
            offsets = [0] * FRAMES
            out.seek(start + 4 * (1 + FRAMES))
            for channel in channels:
                pos = i // FRAMES * CHANNEL
                audio = channel[pos:pos + CHANNEL]
                audio.extend(bytes(CHANNEL - len(audio)))
                # Two adjacent SPU buffers form a continuous loop. Rewrite
                # only the half which the hardware has finished reading.
                if i // FRAMES % 2:
                    audio[-15] = 3
                else:
                    audio[1] = 6
                out.write(audio)
            for j, picture in enumerate(pictures[i:i + FRAMES]):
                offsets[j] = (out.tell() - start) // 4
                out.write(picture)
            if out.tell() > start + GROUP:
                raise ValueError(f'{source}: frames starting at {i + 1} exceed the 2x CD budget')
            out.seek(start)
            out.write(struct.pack('<9I', len(pictures), *offsets))
            out.seek(start + GROUP)
        # The read head leads presentation by one and a half groups.
        out.truncate(out.tell() + GROUP * 3 // 2)
