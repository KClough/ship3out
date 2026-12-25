"""Compile translation sources to the game's single-byte wire format."""
import ast
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1] / 'src/game/languages'
COUNT = 346


def catalog():
    rows = []
    for line in (ROOT / 'catalog.inc').read_text(encoding='utf8').splitlines():
        if not line.startswith('SHIP_LANGUAGE('):
            continue
        tag, file, number, script, name = map(str.strip, line[14:-1].split(',', 4))
        selector = int(number)
        if selector != len(rows) + (len(rows) >= 5) or tag != file.upper():
            raise ValueError(f'Invalid catalog entry: {line}')
        rows.append((tag, selector, script, ast.literal_eval(name),
                     (ROOT / f'{file}.h').read_text(encoding='utf8')))
    return rows


# The original side font stores ö at 0xf5. The remaining high bytes
# are available to the active script without changing NFE record sizes.
western = {chr(i): i for i in range(128, 256)}
western['ö'] = 0xf5
scripts = {'LATIN': western, 'CYRILLIC': {}}
for upper, lower, a, b in re.findall(r'LETTER\((.), (.), (0x\w+), (0x\w+),',
                                    (ROOT / 'cyrillic.inc').read_text(encoding='utf8')):
    scripts['CYRILLIC'].update({upper: int(a, 16), lower: int(b, 16)})

languages = catalog()
codecs = {tag: scripts[script] for tag, _, script, _, _ in languages}


def encode(tag, text):
    try:
        return bytes(ord(c) if ord(c) < 128 else codecs[tag][c] for c in text)
    except KeyError as exc:
        raise ValueError(f'{tag}: unsupported character {exc} in {text!r}') from exc


def translations():
    result = {}
    for tag, selector, _, _, source in languages:
        if selector < 6:
            continue
        messages = [None] * COUNT
        for line in source.splitlines():
            if not line.lstrip().startswith('['):
                continue
            match = re.fullmatch(r'\s*\[(\d+)\]\s*=\s*(".*")\s*,?\s*', line)
            if not match:
                raise ValueError(f'{tag}: malformed message: {line}')
            index = int(match[1])
            data = encode(tag, ast.literal_eval(match[2]))
            if index >= COUNT or messages[index] is not None or not data or b'\0' in data:
                raise ValueError(f'{tag}: invalid or duplicate message {index}')
            messages[index] = data
        result[selector] = messages
    return result


if __name__ == '__main__':
    from language_labels import generate_labels
    dest = Path(sys.argv[1])
    dest.mkdir(parents=True, exist_ok=True)
    generate_labels([(tag, selector, name, source) for tag, selector, _, name, source in languages], encode, dest)
    with (dest / 'language_messages.inc').open('w', encoding='ascii') as out:
        for selector, messages in translations().items():
            print(f'[{selector} - 6] = {{', file=out)
            for i, data in enumerate(messages):
                if data is not None:
                    literal = ''.join(f'\\x{byte:02x}' for byte in data)
                    print(f'    [{i}] = "{literal}",', file=out)
            print('},', file=out)
