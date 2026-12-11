"""Exercise --import on tiny disc images, without requiring game assets."""
from pathlib import Path
import os
import struct
import subprocess
import sys
import tempfile
import wave
import zipfile


def fixtures(root):
    def archive(name, entries, method=zipfile.ZIP_DEFLATED):
        with zipfile.ZipFile(root / name, 'w', method) as z:
            for path, content in entries.items():
                z.writestr(path, content)

    def record(name, lba, size, flags):
        r = bytearray(33 + len(name) + (not len(name) % 2))
        r[0], r[25], r[32] = len(r), flags, len(name)
        struct.pack_into('<I', r, 2, lba)
        struct.pack_into('<I', r, 10, size)
        r[33:33 + len(name)] = name
        return r

    payload = b'ZIP import boundary fixture'
    image = bytearray(2048 * 24)
    image[16*2048:16*2048+7] = b'\x01CD001\x01'
    directory = record(b'\0', 20, 2048, 2)
    image[16*2048+156:16*2048+156+len(directory)] = directory
    exe = record(b'SCES_028.45;1', 23, len(payload), 0)
    image[20*2048:20*2048+len(exe)] = exe
    image[23*2048:23*2048+len(payload)] = payload
    cue = 'FILE "data.bin" BINARY\n TRACK 01 MODE1/2048\n INDEX 01 00:00:00\n'
    (root / 'data.bin').write_bytes(image)
    (root / 'disc.cue').write_text(cue)
    subprocess.run(['chdman', 'createcd', '-i', root/'disc.cue', '-o', root/'disc.chd'], check=True, stdout=subprocess.DEVNULL)
    archive('chd.zip', {'folder/image.CHD': (root/'disc.chd').read_bytes()}, zipfile.ZIP_STORED)
    archive('cue.zip', {'disc/Data.BIN': image, 'disc/game.cue': cue, 'cover.txt': 'ignore'})
    archive('missing.zip', {'disc.cue': cue})
    archive('wrong.zip', {'notes.txt': 'not a disc'})
    archive('multiple.zip', {'a.cue': cue, 'b.chd': b'other'})
    archive('foreign.zip', {'game.cue': cue, 'data.bin': bytes(image).replace(b'SCES_028.45', b'OTHER_00.00')})
    (root/'bad.zip').write_bytes(b'not an archive')
    with wave.open(str(root/'track.wav'), 'wb') as wav:
        wav.setparams((1, 2, 44100, 0, 'NONE', 'not compressed'))
        wav.writeframes(bytes(64))
    archive('music.zip', {'album/track.wav': (root/'track.wav').read_bytes(), 'cover.jpg': b'cover'})
    archive('unsafe.zip', {'../escape.wav': b'invalid path'})
    archive('crc.zip', {'track.wav': b'unique music payload', 'disc.chd': b'unique disc payload'}, zipfile.ZIP_STORED)
    path = root/'crc.zip'
    path.write_bytes(path.read_bytes().replace(b'unique', b'broken'))
    return payload


def verify(binary, root):
    payload = fixtures(root)
    assets = root/'assets'
    home = str(root/'home')
    env = dict(os.environ, HOME=home, XDG_CONFIG_HOME=home, XDG_DATA_HOME=home, XDG_RUNTIME_DIR=home)
    Path(home).mkdir(mode=0o700)
    for name, error in [('cue', None), ('chd', None), ('music', 'No disc image'), ('missing', 'data.bin'),
                        ('multiple', 'multiple disc images'), ('bad', 'invalid or truncated'),
                        ('crc', 'corrupted'), ('foreign', 'SCES_028.45')]:
        result = subprocess.run([Path(binary).resolve(), assets, '--import', root/(name+'.zip')],
                                cwd=root, env=env, capture_output=True, text=True)
        assert bool(result.returncode) == bool(error), (name, result.stderr)
        if error:
            assert error.lower() in result.stderr.lower(), (name, result.stderr)
        assert (assets/'files/SCES_028.45').read_bytes() == payload
        assert (assets/'disc-source').read_bytes() == b'2\n'
        assert not list(assets.glob('.disc-*')), name
    print('Disc ZIP: CUE/BIN, CHD, wrong contents, missing BIN, ambiguous image, corrupt ZIP, CRC, wrong disc; publication and cleanup passed')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as directory:
        verify(sys.argv[1], Path(directory))
