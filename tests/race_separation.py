#!/usr/bin/env python3
"""Compare Classic and standalone gameplay at every recorded race update."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import re
import subprocess
import sys
from tempfile import TemporaryDirectory

DEMOS = Path(__file__).resolve().with_name('demos')


def excerpt(name, frame):
    with (DEMOS / name).open() as source:
        lines = []
        for line in source:
            if line.startswith(f'check {frame} '):
                return ''.join(lines)
            if not line.startswith('check '):
                lines.append(line)
    raise ValueError(f'{name}: missing check {frame}')


def variants(root):
    # Stop at a published input request, not a rounded number of PAL updates.
    # Only change LINK_SETTINGS_SIM_MASK (session flags bits 17..20).
    native = excerpt('porta-kora-pal8x.dmo', 1940)
    session = re.search(r'^session (\d+) ', native, re.MULTILINE)
    if not session:
        raise ValueError('porta-kora-pal8x.dmo: missing session flags')
    flags = int(session[1]) & ~(0xf << 17)
    # At PAL cadence these inputs wreck the ship and cross a restart.
    for rate in range(9):
        path = root / f'native-{rate}x.dmo'
        path.write_text(native[:session.start(1)] + str(flags | (rate << 17)) + native[session.end(1):])
        yield path

    # Exercise both lag policies at every simulation-owned rate, including
    # fractional deadlines, the unified PAL path and legacy 1x input tapes.
    for rate in range(9):
        path = root / f'clock-{rate}x.dmo'
        header = native[:session.start(1)] + str(flags | (rate << 17)) + native[session.end(1):]
        path.write_text(re.sub(r'^session .+$', r'\g<0> 2', header, count=1, flags=re.MULTILINE))
        yield path
        # Original consumes field reports, Reduced also sees substep requests.
        original = root / f'clock-original-{rate}x.dmo'
        lag_flags = flags | (rate << 17) | (1 << 8)
        original.write_text(re.sub(r'^session \d+ ', f'session {lag_flags} ',
                                   path.read_text(), count=1, flags=re.MULTILINE))
        yield original

    # Stock input reaches the controller one field after the request.
    # Exercise both halves of a PAL update at EOF, including the grid.
    for field in (1164, 1261):
        path = root / f'grid-{field}.dmo'
        path.write_text(excerpt('race1.dmo', field))
        yield path

    # The recorded second start is idle. Pulse the pad just after the
    # restart to expose an extra word spent while parked at the line.
    restart = excerpt('race2.dmo', 5140)
    held = 'hold 0000 95 80808080 00000000'
    before, sep, after = restart.rpartition(held)
    if not sep:
        raise ValueError('race2.dmo: missing restart idle interval')
    path = root / 'restart-pulse.dmo'
    path.write_text(before + 'hold 0000 33 80808080 00000000\n'
                    'hold 4000 5 80808080 00000000\nhold 0000 57 80808080 00000000' + after)
    yield path

    # Run past the start signal. Keep menu choices and loading pad identical.
    drive = excerpt('race1.dmo', 2231)
    menu, marker, race = drive.partition('\nsync race ')
    coast = race.replace('\nhold 4000 ', '\nhold 0000 ')
    if not marker or coast == race:
        raise ValueError('race1.dmo: missing throttle holds after the race line')
    for name, text in [('drive', drive), ('coast', menu + marker + coast)]:
        path = root / f'{name}.dmo'
        path.write_text(text)
        yield path


def run(command, **env):
    result = subprocess.run(command, env={**os.environ, **env}, timeout=90,
                            capture_output=True, text=True, errors='replace')
    if result.returncode:
        details = (result.stdout + '\n' + result.stderr).strip()
        raise RuntimeError(f'{command[0].name} exited {result.returncode}: {details[-1500:]}')
    if 'SHIP3OUT_DRAW_AUDIT' in env and 'draw-audit: read-only stages enabled' not in result.stderr:
        raise RuntimeError('missing read-only draw audit')
    return result.stdout


def compare_direct(build, assets, tape):
    # Picture verification covers the whole host tape. The standalone
    # input contains one grid, including any in-race restarts.
    with TemporaryDirectory() as directory:
        host, sim = Path(directory) / 'host.bin', Path(directory) / 'sim.bin'
        source = ['--disc', assets] if assets.is_file() else [assets]
        run([build / 'ship3out', *source, '--isolated', '--headless', '--turbo',
             '--preset', 'classic', '--replay', tape, '--replay-settings', '--fps', 'pal'],
            SHIP3OUT_RACE_AUDIT=host)
        run([build / 'ship3out-sim', assets, tape.with_name('input.dmo')], SHIP3OUT_RACE_AUDIT=sim)
        return run([build / 'race-state-compare', host, sim, '--first-session'])


def compare(build, assets, tape):
    with TemporaryDirectory() as directory:
        root = Path(directory).resolve()
        start, host, sim = root / 'start', root / 'host.bin', root / 'sim.bin'
        source = ['--disc', assets] if assets.is_file() else [assets]
        run([build / 'ship3out', *source, '--isolated', '--headless', '--turbo', '--view', 'c',
             '--replay', tape, '--replay-settings', '--fps', 'pal', '--no-verify'],
            SHIP3OUT_RACE_SETUP=start, SHIP3OUT_RACE_AUDIT=host,
            SHIP3OUT_CLOCK_AUDIT='1',
            **({'SHIP3OUT_DRAW_AUDIT': '1'} if tape.name in ('native-1x.dmo', 'native-8x.dmo', 'clock-8x.dmo') else {}))
        summary = run([build / 'ship3out-sim', assets, tape, start], SHIP3OUT_RACE_AUDIT=sim)
        run([build / 'race-state-compare', host, sim])
        if tape.name in ('race1.dmo', 'porta-kora-pal8x.dmo'):
            for view, resolution in (('c', '--c-resolution'), ('r', '--resolution')):
                observed = root / f'director-{view}.bin'
                run([build / 'ship3out', *source, '--isolated', '--headless', '--turbo', '--view', view,
                     '--replay', tape, '--replay-settings', '--fps', 'pal', '--no-verify', '--director-camera', 'on', '--hud', 'off',
                     '--draw-distance', 'full', resolution, '2x'], SHIP3OUT_RACE_AUDIT=observed,
                    SHIP3OUT_DRAW_AUDIT='1')
                run([build / 'race-state-compare', observed, sim])
        if tape.name in ('race1.dmo', 'native-8x.dmo', 'clock-8x.dmo'):
            for view in ('c', 'r'):
                # Ten-update intervals, then irregular gaps and repeated draws.
                observed = root / f'scheduled-{view}.bin'
                output = run([build / 'ship3out', *source, '--isolated', '--headless', '--turbo', '--view', view,
                              '--replay', tape, '--replay-settings', '--fps', 'pal', '--no-verify'], SHIP3OUT_RACE_AUDIT=observed,
                             SHIP3OUT_PRESENT_PATTERN='100000000010000000003002011', SHIP3OUT_RETAIN_CHECK='1')
                if not re.search(r'Retained scene \d+ after \d+: 100 matching redraws', output):
                    raise RuntimeError(f'{view}: missing retained-scene check: {output[-500:]}')
                if not re.search(r'Presentation schedule: [1-9]\d* skipped, [1-9]\d* repeated, 1 recreated', output):
                    raise RuntimeError(f'{view}: incomplete presentation stress run: {output[-500:]}')
                run([build / 'race-state-compare', observed, sim])
        return summary


def outcome(summary):
    match = re.search(r'^updates=([1-9]\d*) .*\bposition=(-?\d+,-?\d+,-?\d+)\b', summary, re.MULTILINE)
    if not match:
        raise ValueError(f'missing standalone ship outcome: {summary.strip()}')
    return match.groups()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path, metavar='BUILD')
    default = Path(os.getenv('XDG_DATA_HOME', Path.home() / '.local/share')) / 'ship3out/assets'
    parser.add_argument('assets', type=Path, metavar='ASSETS_OR_CHD', nargs='?', default=default)
    parser.add_argument('--corpus', type=Path, help='check direct input.dmo/picture.dmo pairs instead')
    args = parser.parse_args()
    build, assets = args.build.resolve(), args.assets.resolve()
    if not assets.is_dir() and not assets.is_file():
        parser.error(f'not an asset directory or disc: {assets}')
    if args.corpus:
        tapes = sorted(args.corpus.resolve().glob('*/picture.dmo'))
        if not tapes:
            parser.error('no direct race fixtures found')
        with ThreadPoolExecutor(max_workers=5) as pool:
            jobs = [pool.submit(compare_direct, build, assets, tape) for tape in tapes]
            for i, (tape, job) in enumerate(zip(tapes, jobs), 1):
                print(f'{i}/{len(tapes)} {tape.parent.name}: {job.result().strip()}', flush=True)
        return 0

    with TemporaryDirectory() as directory:
        root = Path(directory).resolve()
        tapes = sorted(DEMOS.glob('*.dmo')) + list(variants(root))
        results = {}
        with ThreadPoolExecutor(max_workers=3) as pool:
            jobs = {tape: pool.submit(compare, build, assets, tape) for tape in tapes}
            for tape, job in jobs.items():
                try:
                    results[tape] = job.result()
                except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
                    print(f'FAIL {tape.name}: {error}', file=sys.stderr)
        if len(results) != len(tapes):
            return 1
        updates, driven = outcome(results[root / 'drive.dmo'])
        coast_updates, coasted = outcome(results[root / 'coast.dmo'])
        if updates != coast_updates or driven == coasted:
            raise ValueError(f'throttle control: drive {updates} updates at {driven}, '
                             f'coast {coast_updates} updates at {coasted}')
        print(f'PASS race separation: {len(tapes)} replays matched; coasting changed ship position')
        return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (OSError, ValueError) as error:
        sys.exit(f'FAIL race separation: {error}')
