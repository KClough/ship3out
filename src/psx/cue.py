"""Combine the rebuilt data track and the lossless CD-DA tracks from an import."""
from pathlib import Path
import subprocess
import sys
import tempfile
import wave

SECTOR = 2352


def msf(sectors):
    seconds, frame = divmod(sectors, 75)
    return f'{seconds // 60:02}:{seconds % 60:02}:{frame:02}'


def soundtrack(manifest):
    tracks = []
    for line in manifest.read_text().splitlines():
        lba, sectors, _, kind, name = line.split(maxsplit=4)
        if kind == 'audio':
            tracks.append((int(lba), int(sectors), manifest.parent / name))
    tracks.sort()
    if len(tracks) != 13:
        sys.exit(f'{manifest}: expected tracks 02–14; import the complete PAL CUE or CHD with CD audio')
    for number, (_, count, path) in enumerate(tracks, 2):
        if not path.name.startswith(f'{number:02} ') or count <= 0 or not path.is_file():
            sys.exit(f'{manifest}: missing or invalid CD track {number:02}: {path}')
    return tracks


def append_track(out, path, sectors):
    start = out.tell()
    if path.suffix == '.flac':
        subprocess.run(['flac', '-dcs', '--force-raw-format', '--endian=little', '--sign=signed', path],
                       stdout=out, check=True)
    elif path.suffix == '.wav':
        with wave.open(str(path)) as wav:
            if (wav.getnchannels(), wav.getsampwidth(), wav.getframerate()) != (2, 2, 44100):
                sys.exit(f'{path}: expected 16-bit stereo PCM at 44100 Hz')
            while pcm := wav.readframes(65536):
                out.write(pcm)
    else:
        sys.exit(f'{path}: expected an imported FLAC or WAV track')
    if out.tell() - start != sectors * SECTOR:
        sys.exit(f'{path}: decoded length does not match the import manifest ({sectors} sectors)')


def write_pair(iso, encoder, tracks, cue):
    image = cue.with_suffix('.bin')
    lines = [f'FILE "{image.name}" BINARY', '  TRACK 01 MODE2/2352', '    INDEX 01 00:00:00']
    with iso.open('rb') as data, image.open('wb') as out:
        subprocess.run([encoder], stdin=data, stdout=out, check=True)
        # Rebase track 2 after the rebuilt data and a two-second pregap.
        # Preserve the imported spacing between subsequent audio tracks.
        previous_end = tracks[0][0] - 150
        for number, (lba, count, path) in enumerate(tracks, 2):
            lines.append(f'  TRACK {number:02} AUDIO')
            gap = lba - previous_end
            if gap < 0 or out.tell() // SECTOR + gap + count >= 100 * 4500:
                sys.exit(f'Invalid audio extent for track {number:02}: {path}')
            if gap:
                lines.append(f'    INDEX 00 {msf(out.tell() // SECTOR)}')
                out.seek(gap * SECTOR, 1)
            lines.append(f'    INDEX 01 {msf(out.tell() // SECTOR)}')
            append_track(out, path, count)
            previous_end = lba + count
    cue.write_text('\n'.join(lines) + '\n', encoding='ascii')


def build(iso, manifest, encoder, output):
    tracks = soundtrack(manifest)
    inputs = [iso, manifest, encoder, Path(__file__), *(track[2] for track in tracks)]
    newest = max(path.stat().st_mtime_ns for path in inputs)
    cue = output.with_suffix('.cue')
    pair = (cue, output.with_suffix('.bin'))
    ready = all(path.is_file() and path.stat().st_mtime_ns >= newest for path in pair)
    if output == cue and ready:
        return
    if output.suffix == '.chd' and output.is_file() and output.stat().st_mtime_ns >= newest:
        return
    with tempfile.TemporaryDirectory(dir=output.parent) as directory:
        tmp = Path(directory)
        if not ready:
            cue = tmp / cue.name
            write_pair(iso, encoder, tracks, cue)
        if output.suffix == '.cue':
            cue.with_suffix('.bin').replace(output.with_suffix('.bin'))
            cue.replace(output)
            return
        compressed = tmp / output.name
        subprocess.run(['chdman', 'createcd', '-i', cue, '-o', compressed], check=True)
        compressed.replace(output)


if __name__ == '__main__':
    build(*map(Path, sys.argv[1:]))
