"""Build immutable native UI strings in the same encoding as LANG2."""

import ast
from pathlib import Path
import re


KEYS = Path(__file__).resolve().parents[1] / 'src/game/languages/keys.inc'


def literal(data):
    return '"' + ''.join(f'\\{byte:03o}' for byte in data) + '"'


def generate_labels(languages, encode, output_dir):
    keys = re.findall(r'^PORT_(\w+)\((\w+)\)$', KEYS.read_text(encoding='utf-8'), re.M)
    translations = {}
    for tag, selector, name, source in languages:
        labels = {}
        for key, value in re.findall(r'^#define ' + tag + r'_(\w+) +(".*")$', source, re.M):
            labels[key] = encode(tag, ast.literal_eval(value))
        labels['LANGUAGE_NAME'] = encode(tag, name)
        if len(labels['LANGUAGE_NAME']) >= 0x32:
            raise ValueError(f'{tag}: language name exceeds the menu item field')
        translations[selector] = labels

    english = translations[2]
    with (output_dir / 'port_labels.inc').open('w', encoding='ascii') as out:
        # PSX uses the original English frontend except for the Language
        # option. Share one column across all five retail selectors.
        out.write('#ifdef SHIP_PSX\nstatic const char *const retail_language[] = {\n')
        for selector in range(5):
            out.write('    ' + literal(translations[selector]['LANGUAGE']) + ',\n')
        out.write('};\n#endif\n')
        out.write('static const char *const labels[][PORT_TEXT_COUNT] = {\n')
        for selector, labels in translations.items():
            if selector < 5 and selector != 2:
                out.write('#ifndef SHIP_PSX\n')
            out.write('    {\n')
            for shared in (True, False):
                if not shared:
                    out.write('#ifndef SHIP_PSX\n')
                for kind, key in keys:
                    if shared != (kind in ('SHARED', 'FIXED')):
                        continue
                    value = labels.get(key)
                    if kind in ('FIXED', 'DASHBOARD'):
                        if selector < 5 or value is None:
                            continue
                    elif value is None:
                        value = english[key]
                    out.write(f'        [PORT_{key}] = {literal(value)},\n')
                if not shared:
                    out.write('#endif\n')
            out.write('    },\n')
            if selector < 5 and selector != 2:
                out.write('#endif\n')
        out.write('};\n')
