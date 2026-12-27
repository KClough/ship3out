"""Run the real desktop process worker. Save at a PAL field, never an estimated race time."""
import csv
import hashlib
import json
import math
import os
from pathlib import Path
import shutil
import signal
import subprocess
import tempfile

from PIL import Image

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
BUILD = ROOT / 'build' / 'rate-review'
LIBRARY = BUILD / 'clips'
RATES = (2, 4, 8)


def build():
    subprocess.run(['make', '-s', '-j8', '-f', 'Makefile', '-f', 'tools/rate_review/lab.mk',
                    'BUILD=build/rate-review', 'SHIP_LAB=1',
                    'AUTO_UPDATE=0', 'MUSIC_CODECS=0', 'rate-review'], cwd=ROOT, check=True)
    LIBRARY.mkdir(exist_ok=True)


def require(ok, message):
    if not ok:
        raise ValueError(message)


def run(work, tape, script=None):
    cmd = [BUILD / 'ship3out', '--g-process', '--isolated', '--headless', '--turbo', '--music', 'off',
           '--view', 'r', '--fps', 'pal', '--resolution', '2x' if script else '1x', '--r-aspect', '16:9',
           '--draw-distance', 'original', '--hud', 'off', '--no-verify', '--replay', tape, '--replay-settings']
    if script:
        (work / 'commands').write_text('\n'.join(script) + '\n')
        cmd += ['--dev', work / 'fifo']
    env = dict(os.environ, BRANCH_DIR=str(work), BRANCH_SCRIPT=str(work / 'commands'))
    # G rewinds seekable file offsets on load. Keep diagnostics from every branch.
    with (work / 'log').open('a') as out:
        with subprocess.Popen(cmd, cwd=ROOT, env=env, start_new_session=True,
                              stdout=out, stderr=subprocess.STDOUT) as child:
            try:
                status = child.wait(timeout=180)
            except BaseException:
                os.killpg(child.pid, signal.SIGKILL)
                raise
    log = (work / 'log').read_text(errors='replace')
    if status or not (work / 'steps.csv').exists():
        if 'requires a single-player Stock PAL' in log:
            raise ValueError('Choose a single-player Stock PAL recording, not a detached or split-screen demo.')
        raise ValueError('Replay failed or never reached a race. ' + log[-650:])
    with (work / 'steps.csv').open() as f:
        rows = [{k: int(v) for k, v in row.items()} for row in csv.DictReader(f)]
    return rows, log


class Recording:
    def __init__(self, path):
        self.path = path.resolve(strict=True)
        self.name = path.name
        self.rows = []
        self.events = []

    def scan(self):
        if self.rows:
            return
        with tempfile.TemporaryDirectory() as tmp:
            rows, _ = run(Path(tmp), self.path)
        require(any(r['calls'] == 1 for r in rows), 'No player-controlled race in this recording.')
        # Use a monotonically increasing ordinal across race restarts. Never
        # assume that the first race started at a particular boot field.
        for t, r in enumerate(rows, 1):
            if r['calls'] != 1 or not r['wall']:
                continue
            if t > 1 and rows[t-2]['wall'] and bool(rows[t-2]['loss']) == bool(r['loss']):
                continue
            self.events.append({'tick': t, 'label': f'#{t} · ' + ('Hit −%.2f' % (r['loss']/256) if r['loss'] else 'Slide')})
        self.rows = rows

    def describe(self):
        self.scan()
        return dict(name=self.name, ticks=len(self.rows), events=self.events,
                    first=next(i for i, r in enumerate(self.rows, 1) if r['calls'] == 1))

    def capture(self, save, key, length, rate=8, lead=12, title='', note=''):
        self.scan()
        require(rate in RATES, 'Choose 2×, 4× or 8×.')
        require(1 <= length <= 125 and 0 <= lead <= 50, 'Use 1–125 replay ticks and 0–50 approach ticks.')
        require(save < key <= save + length, 'Place the key moment after the snapshot and within the clip.')
        require(save > lead and save + length + 4 <= len(self.rows), 'Clip exceeds the recording. Shorten the approach or replay.')
        first = save - lead
        window = self.rows[first-1:save+length+1]
        for i, r in enumerate(window):
            require(r['calls'] == 1 and r['field'] == window[0]['field'] + 2*i and r['tick'] == window[0]['tick'] + i,
                    f'#{first+i} is outside continuous player control. Avoid countdowns, pauses and restarts.')
        # G yields during the flip after physics. Legacy and native recordings
        # can differ by one queued PAL picture. Match the published scene IDs.
        base = window[lead]['field'] + 1
        with tempfile.TemporaryDirectory() as tmp:
            work = Path(tmp)
            for name in ('pal', 'other', 'control'):
                (work / name).mkdir()
            script = [f'until frame {base + 2 - 2*lead}' if lead else f'until frame {base}']
            for i in range(lead):
                if i:
                    script.append('step 2')
                script.append(f'shot {work}/pal')
            script += ['save point'] + ['step 2', f'shot {work}/pal'] * (length+2)
            script += ['load point', f'rate {rate}'] + [f'step {rate+2}', f'shot {work}/other'] * length
            # Let the unmodified PAL replay consume the rest of the file so
            # demo completion checks remain meaningful even for short clips.
            script += ['load point', 'rate 0', f'step {2*length+2}', f'shot {work}/control',
                       'step 2', f'shot {work}/control', 'finish', 'quit']
            rows, log = run(work, self.path, script)
            replies = (work / 'fifo.out').read_text()
            require(replies.count(f'loaded point: frame {base}') == 2, 'Snapshot did not restore twice.')
            witness = (work / 'state0').read_bytes()
            require(witness and all((work / f'state{i}').read_bytes() == witness for i in (1, 2)),
                    'Game, clock or fleet records changed at restore.')
            groups = []
            for row in rows:
                if not groups or row['pid'] != groups[-1][0]['pid']:
                    groups.append([])
                groups[-1].append(row)
            require(len(groups) == 3, 'Expected three distinct game worker runs.')
            original, other, control = groups
            pal = original[first-1:save+length]
            require(len(pal) == lead+length+1 and len(other) == rate*length and len(control) >= length,
                    f'Incomplete comparison: {len(pal)} PAL, {len(other)} detached, {len(control)} repeat rows.')
            for i, row in enumerate(pal):
                require(all(row[k] == window[i][k] for k in ('tick','field','flags','x','y','z','vx','vy','vz','loss')),
                        f'Recording no longer matches scan at #{first+i}.')
            for i, row in enumerate(pal[lead+1:]):
                require(all(row[k] == control[i][k] for k in row if k != 'pid'), f'PAL repeat differs at #{save+i+1}.')
                for phase in range(rate):
                    step = other[rate*i+phase]
                    require(step['steps'] == rate and step['phase'] == phase and
                            all(step[k] == row[k] for k in ('tick','flags','kind','steer','pitch','throttle','calls')),
                            f'Input or phase mismatch at #{save+i+1}, substep {phase+1}.')
            shots = [line.split() for line in log.splitlines() if line.startswith('picture ')]
            require(len(shots) == len(pal)+length+3 and replies.count('dev: wrote ') == len(shots), 'Incomplete picture sequence.')
            detached = shots[len(pal)+1:-2]
            offset = int(detached[0][1]) - int(shots[0][1]) - lead - 1
            require(offset in (0, 1), f'Unexpected PAL display latency: {offset}.')
            reference = shots[offset:offset+len(pal)]
            for j, (_, serial, phase, count, file) in enumerate(reference):
                require(int(serial) == int(reference[0][1])+j and file == f'r-{base+2+2*(j+offset-lead)}.png',
                        f'PAL scene not aligned at #{first+j}.')
            for j, (_, serial, phase, count, file) in enumerate(detached, 1):
                require(serial == reference[lead+j][1] and int(phase) == rate-1 and int(count) == rate
                        and file == f'r-{base+2*j}.png', f'Wrong detached endpoint at #{save+j}: {serial}/{phase}/{count}/{file}.')
            end = reference[-1][-1]
            require((work/'pal'/end).read_bytes() == (work/'control'/end).read_bytes(), 'PAL picture repeat differs.')
            result = dict(track=title or f'{self.path.stem} · #{key}', donor=self.name, start=first, save=lead,
                          mark=key-first, rate=rate, note=note, witness=hashlib.sha256(witness).hexdigest()[:12],
                          inputs=[r['flags'] for r in pal], steer=[r['steer'] for r in pal], gap=[])
            for side in ('pal', 'other'):
                result[side] = dict(speed=[], state=[], phase=[], loss=[])
                loss = 0
                for j, r in enumerate(pal):
                    steps = [r] if side == 'pal' or j <= lead else other[(j-lead-1)*rate:(j-lead)*rate]
                    last = steps[-1]
                    damage = sum(s['loss'] for s in steps)
                    if j > lead:
                        loss += damage
                    m = result[side]
                    m['speed'].append(round(math.hypot(last['vx'],last['vy'],last['vz'])))
                    m['loss'].append(round(loss / 256, 2))
                    m['phase'].append(next((p for p, s in enumerate(steps, 1) if s['loss']), 0))
                    m['state'].append(2 if damage else int(any(s['wall'] for s in steps)))
                    if side == 'other':
                        result['gap'].append(round(math.hypot(r['x']-last['x'], r['z']-last['z'])))
            if not note:
                k = result['mark']
                labels = ['clear', 'slide', 'hit']
                result['note'] = f"#{key} · PAL: {labels[result['pal']['state'][k]]}. {rate}×: {labels[result['other']['state'][k]]}. Horizontal gap: {result['gap'][k]} units."
            with tempfile.TemporaryDirectory(dir=LIBRARY) as staging:
                out = Path(staging)
                for j, (_, _, _, _, file) in enumerate(reference + detached):
                    side = 'pal' if j < len(pal) else 'other'
                    index = j if side == 'pal' else j-length
                    with Image.open(work/side/file) as im:
                        im.convert('RGB').resize((960,540), Image.Resampling.LANCZOS).save(out/f'{side}-{index}.jpg', quality=90)
                for name in ('steps.csv', 'input.bin'):
                    shutil.copyfile(work/name, out/name)
                # Publish a complete clip only. Never retain raw process memory.
                dest = LIBRARY / ('clip-' + out.name)
                result['id'] = dest.name
                (out/'clip.json').write_text(json.dumps(result))
                out.rename(dest)
            return result
