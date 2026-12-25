#!/usr/bin/env python3
"""sim_record.py LOG OUT.c: convert a DRV_RECORD_RACE log for src-sim/simdrv.c."""
from pathlib import Path
import sys

# The DS wire layout: ShipSimStart, LinkSettings and RecUpdate.
# The final word was a snapshot flag (0/1), now the race timing policy.
SIZES = {'SIMSTART': (164,), 'SIMSETTINGS': (44, 48), 'SIMIN': (32,)}


def recording(path):
    start = settings = None
    updates = bytearray()
    with path.open() as log:
        for number, line in enumerate(log, 1):
            parts = line.split()
            if not parts or parts[0] not in SIZES:
                continue
            tag = parts[0]
            expected = 'SIMSTART' if start is None else 'SIMSETTINGS' if settings is None else 'SIMIN'
            if tag != expected:
                raise ValueError(f'{path}:{number}: expected {expected}, got {tag}')
            if len(parts) != 2 or len(parts[1]) // 2 not in SIZES[tag]:
                sizes = ' or '.join(map(str, SIZES[tag]))
                raise ValueError(f'{path}:{number}: expected {sizes} bytes for {tag}')
            try:
                data = bytes.fromhex(parts[1])
            except ValueError:
                raise ValueError(f'{path}:{number}: invalid hex in {tag}') from None
            if tag == 'SIMSTART':
                start = data
            elif tag == 'SIMSETTINGS':
                settings = data
            else:
                if data[6] > 1 or data[15] > 4:
                    raise ValueError(f'{path}:{number}: invalid SIMIN pad flag or clock count')
                updates.extend(data)
    if not updates:
        raise ValueError(f'{path}: expected SIMSTART, SIMSETTINGS and at least one SIMIN')
    return start, settings, updates


def array(name, data):
    return (f'const uint8_t {name}_bytes[] = {{{",".join(map(str, data))}}};\n'
            f'const unsigned {name}_size = sizeof {name}_bytes;\n')


if __name__ == '__main__':
    if len(sys.argv) != 3:
        sys.exit('usage: sim_record.py LOG OUT.c')
    try:
        start, settings, updates = recording(Path(sys.argv[1]))
        output = Path(sys.argv[2])
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text('#include <stdint.h>\n' + array('sim_start', start) +
                                    array('sim_settings', settings) + array('sim_updates', updates))
    except (OSError, ValueError) as error:
        sys.exit(str(error))
