#!/usr/bin/env python3
"""Build and review paired native race tapes for the live replay director.

    python3 tools/director_lab.py --out lab --example
    python3 tools/director_lab.py --out lab race.dmo --limit 5
    python3 tools/director_lab.py --out lab events/my-event
    python3 tools/director_lab.py --out lab --import-reviews other/reviews.tsv
    python3 tools/director_lab.py --out lab --report

Each case tests two input policies at both rates: hold the fork input,
or follow the recorded driver. The original rate replays the recording
exactly. Stock PAL samples a faster recording at PAL request times.
"""
import argparse
import csv
import hashlib
import math
from itertools import groupby
from pathlib import Path
import subprocess
import sys
import tempfile
from typing import NamedTuple


HZ = 33868800
RATE_SHIFT = 17
DURATION_MS = 1000
LEAD_MS = 200
VERDICTS = ('confirm', 'reject', 'flag', 'clear')
EXAMPLE = '''session 2346760871 2 2 1 0 0 0 0 6 0 2753547247 262
race single-race wipeout vector porto-kora feisar - grid 8 round 1 challenge 0 0 rules 0
seeds 00000123 00000124 00000125 00000126 00000127 page 0 pal 0
pads 2
actions 0020 850 80808080 00000000 1
actions 0024 60 80808080 00000000 1
actions 0020 180 80808080 00000000 1
actions 0028 70 80808080 00000000 1
actions 0020 240 80808080 00000000 1
'''


class Sample(NamedTuple):
    word: int
    ticks: int
    field: int
    sample: int
    physics: int
    witness: int
    x: int
    y: int
    z: int
    vx: int
    vy: int
    vz: int
    speed: int
    contact: int
    shield: int
    latch: int = 0
    polls: int = 0
    pad1: int = 0
    pad2: int = 0
    brakes: int = 0


def trace(game, tape, words):
    path = tape.with_suffix('.csv')
    result = subprocess.run([game, '--isolated', '--view', 'c', '--headless', '--turbo', '--music', 'off',
                             '--no-verify', '--replay', tape, '--replay-settings', '--lab-trace', path],
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace')
    if result.returncode or not path.exists():
        raise ValueError(f'{tape.name}: replay failed (exit {result.returncode})\n{result.stdout[-1200:]}')
    rows = []
    with path.open(newline='') as f:
        reader = csv.reader(f)
        if next(reader, None) != list(Sample._fields):
            raise ValueError(f'{path.name}: unexpected trace header')
        for i, fields in enumerate(reader, 1):
            if len(fields) != len(Sample._fields):
                raise ValueError(f'{path.name}: incomplete sample at word {i}')
            fields[5] = int(fields[5], 16)
            row = Sample(*map(int, fields))
            if row.word != i or (rows and row.ticks < rows[-1].ticks):
                raise ValueError(f'{path.name}: discontinuous trace at word {i}')
            rows.append(row)
    if len(rows) != words:
        raise ValueError(f'{tape.name}: expected {words} words, traced {len(rows)}')
    return rows


class Tape:
    def __init__(self, text):
        self.lines = text.splitlines(keepends=True)
        self.track = None
        self.words = 0
        self.rate = None
        self.runs = []
        port = None
        self.boundaries = {}
        missed = None
        for i, line in enumerate(self.lines):
            parts = line.split()
            if not parts:
                continue
            key = parts[0]
            if self.words and key in ('resume', 'port', 'dev', 'text'):
                self.boundaries[self.words] = key
            if key in ('session', 'port'):
                # Only session includes a card state, following the seven base settings.
                port = parts[1:8] + parts[9:] if key == 'session' else parts[1:]
                if len(port) < 7:
                    raise ValueError(f'Incomplete settings on line {i + 1}')
                rate = (int(port[0]) >> RATE_SHIFT) & 15
                if rate not in (0, 2, 4, 8) or (self.words and self.rate != rate):
                    raise ValueError('Expected a single rate throughout: Stock PAL, 2x, 4x or 8x')
                self.rate = rate
            elif key == 'race' and len(parts) >= 7:
                self.track = parts[4]
            elif key == 'miss' and len(parts) == 2:
                missed = parts[1]
            elif key in ('actions', 'hold'):
                if not port or not self.track or len(parts) < 3 or int(parts[2]) < 1:
                    raise ValueError(f'Expected a native race tape (line {i + 1})')
                self.runs.append((self.words, i, port, missed))
                self.words += int(parts[2])
                missed = None
        if not self.words:
            raise ValueError('Expected a native race tape, not a session or legacy demo')

    def fork(self, word, rate):
        start, index, port, missed = next(run for run in reversed(self.runs) if run[0] < word)
        line = self.lines[index]
        parts = line.split()
        count = word - start
        if count < int(parts[2]):
            parts[2] = str(count)
            line = ' '.join(parts) + '\n'
        prefix = ''.join(self.lines[:index]) + line.rstrip('\r\n') + '\n'
        if missed is not None and count == 1:
            parts = ['hold', missed, '1']
        # Keep both players' axes, rumble and airbrakes. Never repeat a one-shot
        # command (e.g. resume), or any picture checks from beyond the fork.
        parts[2] = '{}'
        hold = ' '.join(parts) + '\n'
        flags = (int(port[0]) & ~(15 << RATE_SHIFT)) | (rate << RATE_SHIFT)
        change = f'port {flags} ' + ' '.join(port[1:]) + '\n'
        return prefix, change, hold

    def inputs(self, word, count):
        """Complete pad requests after the fork, without commands or checks."""
        for start, index, _, missed in self.runs:
            if start >= word + count:
                break
            parts = self.lines[index].split()
            end = start + int(parts[2])
            if end <= word:
                continue
            if start >= word and start in self.boundaries:
                raise ValueError(f'{self.boundaries[start]} at word {start + 1} interrupts the input window')
            parts[2] = '{}'
            sample = ' '.join(parts) + '\n'
            for n in range(max(word, start), min(end, word + count)):
                yield f'hold {missed} {{}}\n' if missed is not None and n == start else sample


def events(rows):
    it = iter(rows)
    previous = next(it)
    for row in it:
        contact = row.contact & ~previous.contact
        damage = max(0, previous.shield - row.shield)
        before = math.hypot(previous.vx, previous.vz)
        loss = max(0, before - math.hypot(row.vx, row.vz))
        if contact or damage or (before and loss >= before * 0.05):
            category = 'ship contact' if contact else 'shield loss' if damage else 'speed loss'
            yield (bool(contact), damage, loss), row, category
        previous = row


def candidates(rows, fork, limit, marked=None):
    if fork is not None:
        if not 1 <= fork <= len(rows):
            raise ValueError(f'--fork must be in 1..{len(rows)}')
        yield rows[fork - 1], None
        return
    chosen = []
    if marked is not None:
        if not 1 <= marked <= len(rows):
            raise ValueError(f'event word must be in 1..{len(rows)}')
        targets = (rows[marked - 1],)
    else:
        targets = (event for _, event, _ in sorted(events(rows), reverse=True))
    for event in targets:
        if any(abs(event.ticks - t) < DURATION_MS * HZ // 1000 for t in chosen):
            continue
        start = max(0, event.word - 2)
        while start > 0 and event.ticks - rows[start].ticks < LEAD_MS * HZ // 1000:
            start -= 1
        if event.ticks == rows[start].ticks:
            if marked is not None:
                raise ValueError('event has no preceding simulation time')
            continue
        chosen.append(event.ticks)
        yield rows[start], event
        # Bound replays of long recordings. Rerank the shortlist by actual
        # separation, rather than assuming the hardest PAL hit diverges most.
        if len(chosen) >= 2 * limit:
            break


def measure(a, b, target, duration=DURATION_MS):
    # At each PAL result, use the most recent result at the same elapsed
    # simulation time, including all requests with an identical timestamp.
    end = a[0].ticks + duration * HZ // 1000
    j = 0
    peak = (0, 0)
    shield = 0
    for i, row in enumerate(a):
        if row.ticks > end:
            break
        while j + 1 < len(b) and b[j + 1].ticks <= row.ticks:
            j += 1
        other = b[j]
        gap = math.hypot(row.x - other.x, row.z - other.z)
        if gap > peak[0]:
            peak = gap, i
        shield = max(shield, abs(row.shield - other.shield))
    hits = [hit for hit in events(a) if hit[1].ticks <= end]
    if hits:
        if target is None:
            _, mark, category = max(hits)
        else:
            _, mark, category = min(hits, key=lambda hit: abs(hit[1].ticks - target.ticks))
    else:
        mark, category = a[peak[1]], 'position gap'
    event_ms = round((mark.ticks - a[0].ticks) * 1000 / HZ)
    return round(peak[0]), event_ms, category, shield / 256


def update_inputs(pal, controls, direct):
    for i, row in enumerate(pal[1:]):
        if row.latch != 1:
            continue
        sample = controls[i]
        if direct:
            # Older PAL tapes settle stick changes before the game sees
            # them. Reduced substeps bypass that filter: feed the actual
            # latched axes, not the raw values that went into the filter.
            parts = sample.split()
            for axis, pad in enumerate((row.pad1, row.pad2), 3):
                if axis < len(parts) and (pad >> 8) & 255 == 0x73 and int(parts[axis], 16) != pad >> 32:
                    parts[axis] = f'{pad >> 32:08x}'
                    sample = ' '.join(parts) + '\n'
        yield sample


def detached_inputs(pal, controls, schedule, rate):
    # A detached host request can be a VBlank OR a substep. Use the observed
    # end of each update, not a fixed number of repeats or result timestamps.
    direct = any(row.latch == 2 for row in schedule)
    samples = update_inputs(pal, controls, direct)
    sample = next(samples, None)
    if sample is None:
        raise ValueError('no PAL update in input window')
    for row in schedule[1:]:
        yield sample
        # Original latches only once, from the latest field. Queue the
        # next report immediately: the next deadline can precede its field
        # by one tick. Reduced must keep the report through the last step.
        if (row.sample == rate if direct else row.latch == 1):
            sample = next(samples, sample)


def pal_inputs(schedule, donor, controls):
    # A request supplies input at its START (the previous trace result).
    # A mid-update fork still finishes the in-flight detached steps on A.
    # After that, only VBlank requests remain. Do not anticipate a correction
    # made between two PAL requests, even if the next latch sees it on B.
    j = 0
    for i in range(len(schedule) - 1):
        previous = schedule[i]
        while j + 1 < len(controls) and donor[j + 1].ticks <= previous.ticks:
            j += 1
        yield controls[j]


def check_inputs(pal, other, end):
    updates = iter(row for row in pal[1:] if row.latch == 1)
    current = None
    for row in other[1:]:
        if row.ticks > end or not row.latch:
            continue
        if row.latch == 1:
            current = next(updates, None)
        # Polls count elapsed VBlanks, not user input. The detached clock
        # can straddle a field (1 then 3 instead of 2 then 2). Only the
        # exact PAL repeat must reproduce the donor's poll counts.
        if current is None or (row.pad1, row.pad2, row.brakes) != (current.pad1, current.pad2, current.brakes):
            raise ValueError(f'decoded controls differ at detached word {row.word}')


def encode(inputs):
    return ''.join(sample.format(sum(1 for _ in group)) for sample, group in groupby(inputs))


def make_case(game, work, tape, source, fork, event, rate, mark_note=None):
    prefix, change, hold = tape.fork(fork.word, 0 if tape.rate else rate)
    duration = min(DURATION_MS, (source[-1].ticks - fork.ticks) * 1000 // HZ)
    if not duration:
        raise ValueError('no recorded input after the fork')
    end = fork.ticks + duration * HZ // 1000
    # Extra requests let the player finish the final visible sample.
    words = min(tape.words - fork.word, math.ceil(duration * 2 / 40) + 6)
    words_b = math.ceil(duration * (2 + rate) / 40) + 6
    if tape.rate:
        # A may still publish the remainder of the current update. B must
        # stop at the actual end of the source, including short captures.
        words = math.ceil(duration * 2 / 40) + rate + 6
        words_b = min(words_b, tape.words - fork.word)
    controls = list(tape.inputs(fork.word, words_b if tape.rate else words))
    recorded = encode(controls)
    seed = prefix + change
    if duration != DURATION_MS:
        seed += str(duration)
    if mark_note is not None:
        seed += f'event {event.word}'
    digest = hashlib.blake2s(seed.encode(), digest_size=6)
    name = f'w{fork.word}-{rate}x-{digest.hexdigest()}'
    digest.update(recorded.encode())
    replay = f'r{fork.word}-{rate}x-{digest.hexdigest()}'

    def branch(case, side, suffix, count):
        path = work / f'{case}-{side}.dmo'
        changed = side == ('a' if tape.rate else 'b')
        path.write_text(prefix + (change if changed else '') + suffix)
        rows = trace(game, path, fork.word + count)[fork.word - 1:]
        if rows[0] != fork:
            raise ValueError(f'{side}: fork no longer matches the scanned state')
        if rows[-1].ticks < end:
            raise ValueError(f'{side}: replay ended before {duration} ms')
        # The rate is latched at the next update, not the fork. Exclude
        # the shared update's remaining substeps from the rate check.
        first = 0
        if tape.rate and side == 'a':
            first = next((i for i, row in enumerate(rows) if i and row.latch == 1), None)
            if first is None:
                raise ValueError('no PAL update after the fork')
        highest = max((row.sample for i, row in enumerate(rows) if i >= first and row.ticks <= end), default=0)
        if (side == 'b' and highest != rate) or (side == 'a' and highest > 1):
            raise ValueError(f'{side}: unexpected simulation rate')
        with path.with_suffix('.tsv').open('w') as f:
            for r in rows:
                f.write(f'{r.word} {r.ticks - fork.ticks} {r.witness:x} {r.x} {r.z} '
                        f'{r.vx} {r.vz} {r.speed} {r.shield} {r.contact}\n')
        return rows

    def metrics(a, b, policy):
        if not tape.rate:
            check_inputs(a, b, end)
        score, ms, category, shield = measure(a, b, event, duration)
        if mark_note is not None or (tape.rate and event is not None and policy == 'Recorded'):
            ms = min(duration, round((event.ticks - fork.ticks) * 1000 / HZ))
            if mark_note is not None:
                category = 'marked event'
            else:
                category = next(kind for _, hit, kind in events(b) if hit.word == event.word)
        title = f'{tape.track} / {category} / word {fork.word}'[:48]
        note = f'{policy} input. Peak XZ gap {score} units; peak shield gap {shield:.2f}.'
        if mark_note is not None:
            note = f'Word {event.word}: {mark_note or note}'[:95]
        return score, ms, category, title, note

    a = branch(name, 'a', hold.format(words), words)
    b = branch(name, 'b', hold.format(words_b), words_b)
    if tape.rate:
        rb = branch(replay, 'b', recorded, words_b)
        if rb != source[fork.word - 1:fork.word + words_b]:
            raise ValueError('recorded B control run differs from donor')
        mapped = encode(pal_inputs(a, rb, controls))
        ra = branch(replay, 'a', mapped, words)
        if mapped != encode(pal_inputs(ra, rb, controls)):
            raise ValueError('PAL request times changed during input mapping')
    else:
        held = encode(detached_inputs(a, [hold] * words, b, rate))
        if held != hold.format(words_b):
            (work / f'{name}-b.csv').unlink()
            b = branch(name, 'b', held, words_b)
        ra = branch(replay, 'a', recorded, words)
        if ra != source[fork.word - 1:fork.word + words]:
            raise ValueError('recorded PAL control run differs from donor')
        rb = branch(replay, 'b', encode(detached_inputs(ra, controls, b, rate)), words_b)
    score, ms, category, title, note = metrics(a, b, 'Hold')
    return (name, rate, fork.word, ms, duration, score, category, title, note,
            replay, *metrics(ra, rb, 'Recorded'))


def rank(case):
    return max(int(case[5]), int(case[10])) if len(case) == 15 else int(case[5])


def catalogue(path):
    cases = {}
    for row in path.read_text(encoding='ascii').splitlines():
        fields = row.split('\t')
        key = fields[9] if len(fields) == 15 else fields[0]
        if len(fields) not in (9, 15) or key in cases:
            raise ValueError(f'{path}: invalid or duplicate case')
        cases[key] = fields
    return cases


def generate(args, work):
    source = work / 'source.dmo'
    demo = args.demo
    marked = note = None
    if demo and demo.is_dir():
        if args.fork is not None:
            raise ValueError('Use race.dmo instead of an event directory to override the fork')
        marker = demo / 'event.tsv'
        lines = marker.read_text().splitlines()
        if len(lines) != 1 or not lines[0].partition('\t')[0].isdecimal():
            raise ValueError(f'{marker}: expected a 1-based word and optional tab-separated note')
        word, _, note = lines[0].partition('\t')
        marked = int(word)
        note = ' '.join(note.split()).encode('ascii', 'replace').decode()
        demo = demo / 'race.dmo'
    text = EXAMPLE if args.example else demo.read_text()
    tape = Tape(text)
    if tape.rate and args.rate not in (None, tape.rate):
        raise ValueError(f'--rate must match the {tape.rate}x recording')
    rate = tape.rate or args.rate or 8
    source.write_text(text)
    rows = trace(args.game, source, tape.words)
    cases = []
    for start, event in candidates(rows, args.fork, args.limit, marked):
        try:
            cases.append(make_case(args.game, work, tape, rows, start, event, rate, note))
        except ValueError as error:
            print(f'Skipping word {start.word}: {error}', file=sys.stderr)
    if not cases:
        raise ValueError('No verified cases. Choose an active driving section with --fork WORD.')
    cases.sort(key=rank, reverse=True)
    index = args.out / 'cases.tsv'
    existing = catalogue(index) if index.exists() else {}
    for case in cases[:args.limit]:
        for name in (case[0], case[9]):
            for side in 'ab':
                for suffix in ('dmo', 'tsv'):
                    path = work / f'{name}-{side}.{suffix}'
                    path.replace(args.out / path.name)
        existing.pop(case[0], None)  # Upgrade a Hold-only case without losing its reviews.
        existing[case[9]] = case
        print(case[0], case[7], case[8], case[13], case[14])
    manifest = work / 'cases.tsv'
    with manifest.open('w', encoding='ascii') as f:
        for case in sorted(existing.values(), key=rank, reverse=True):
            print(*case, sep='\t', file=f)
    manifest.replace(index)


def reviews(path):
    latest = {}
    with path.open() as f:
        for i, line in enumerate(f, 1):
            parts = line.rstrip('\r\n').split('\t')
            if len(parts) != 3 or parts[1] not in VERDICTS:
                raise ValueError(f'{path}:{i}: expected ID, verdict and comment separated by tabs')
            latest[parts[0]] = tuple(parts[1:])
    return latest


def report(out, incoming):
    cases = {}
    for case in catalogue(out / 'cases.tsv').values():
        cases[case[0]] = (case[1], 'Hold', case[5], case[7])
        if len(case) == 15:
            cases[case[9]] = (case[1], 'Recorded', case[10], case[13])
    path = out / 'reviews.tsv'
    latest = reviews(path) if path.exists() else {}
    if incoming:
        changes = reviews(incoming)
        unknown = changes.keys() - cases.keys()
        if unknown:
            raise ValueError('Unknown case IDs: ' + ', '.join(sorted(unknown)))
        with path.open('a') as f:
            for name, review in changes.items():
                if review != latest.get(name):
                    print(name, *review, sep='\t', file=f)
        latest.update(changes)
    print('id\trate\tpolicy\tscore\ttitle\tverdict\tcomment')
    for name, (rate, policy, score, title) in cases.items():
        verdict, comment = latest.get(name, ('clear', ''))
        print(name, f'{rate}x', policy, score, title, 'unreviewed' if verdict == 'clear' else verdict, comment, sep='\t')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument('demo', nargs='?', type=Path, help='native race .dmo or saved event directory')
    source.add_argument('--example', action='store_true', help='drive a synthetic Porto Kora race')
    source.add_argument('--report', action='store_true', help='report the latest verdict for each case')
    source.add_argument('--import-reviews', type=Path, metavar='FILE', help='merge latest verdicts and report')
    parser.add_argument('--game', type=Path, default=Path('build/ship3out-lab'))
    parser.add_argument('--out', type=Path, required=True, metavar='DIR')
    parser.add_argument('--limit', type=int, default=3, help='forks to add or refresh, worst first (default: 3)')
    parser.add_argument('--fork', type=int, metavar='WORD', help='use one explicit 1-based fork instead of scanning events')
    parser.add_argument('--rate', type=int, choices=(2, 4, 8),
                        help='comparison rate (default: source rate, or 8 for Stock PAL)')
    args = parser.parse_args()
    if args.limit < 1:
        parser.error('--limit must be positive')
    try:
        if args.report or args.import_reviews:
            report(args.out, args.import_reviews)
        else:
            args.game = args.game.resolve(strict=True)
            args.out.mkdir(parents=True, exist_ok=True)
            with tempfile.TemporaryDirectory(dir=args.out) as tmp:
                generate(args, Path(tmp))
    except (OSError, ValueError) as error:
        parser.exit(1, f'{parser.prog}: {error}\n')


if __name__ == '__main__':
    main()
