#!/usr/bin/env python3
"""Opt-in desktop replay gate against a frozen ship3out + machine binaries.

Run from the checkout, with a GPU for C/R and ~3 GiB free in BUILD:
  python3 tests/replay_ratchet.py build build/detach/ref-382706d018/desktop \
      --disc DISC --core CORE --bios BIOS --logs build/detach/parity

Context, not allowances: build/detach/b27-*.log had clean race1, but race2
had 132 paired picture differences (23 episodes), 315 independent (34),
10 paired required failures and 1 paired / 3 independent bad G checkpoints.
The original 8x C/R runs stopped on effect.ship_trail[].clock at updates
2426 and 3470 respectively. They are strict, separate from the 1x controls.
"""
import argparse
from dataclasses import dataclass
import os
from pathlib import Path
import re
import subprocess
import sys
from tempfile import TemporaryDirectory

DEMOS = Path(__file__).resolve().with_name('demos')
NATIVE = ('porta-kora-pal8x', 'sampa-run-pal8x')
CASES = ('race1', 'race2', 'native-1x', 'native-8x')


def one(pattern, text):
    matches = re.findall(pattern, text, re.MULTILINE)
    if len(matches) != 1:
        raise ValueError(f'expected one {pattern!r}, found {len(matches)}')
    return matches[0]


def control(tape, root):
    # Only LINK_SETTINGS_SIM_MASK changes. Preserve every input request,
    # checkpoint and line ending, including the tail after the last check.
    data = tape.read_bytes()
    flags = one(rb'^session (\d+) ', data)
    if (int(flags) >> 17) & 15 != 8:
        raise ValueError(f'{tape}: expected an 8x session')
    path = root / f'{tape.stem}-1x.dmo'
    path.write_bytes(data.replace(b'session ' + flags + b' ',
                                  b'session %d ' % (int(flags) - (7 << 17)), 1))
    return path


class Runner:
    def __init__(self, args, root):
        self.root = root
        self.logs = args.logs
        self.build = args.build
        self.runtime = ['--isolated', '--headless', '--turbo', '--fps', 'pal',
                        '--disc', args.disc, '--core', args.core, '--bios', args.bios]

    def run(self, name, command, audit=None):
        env = os.environ.copy()
        for key in ('SHIP3OUT_RACE_AUDIT', 'SHIP3OUT_PRESENT_PATTERN', 'SHIP3OUT_SPARSE_REPLAY'):
            env.pop(key, None)
        if audit:
            env['SHIP3OUT_RACE_AUDIT'] = str(audit)
        result = subprocess.run(command, env=env, timeout=300, capture_output=True,
                                text=True, errors='replace')
        # log_printf routes failures to stderr. Keep the streams separate
        # during capture so buffered report rows cannot be split in half.
        text = result.stdout + '\n' + result.stderr
        if self.logs:
            (self.logs / f'{name}.log').write_text(text)
        return result.returncode, text

    def replay(self, name, build, tape, view, audit=None, verify=True):
        command = [build / 'ship3out', *self.runtime, '--view', view, '--replay', tape,
                   '--desync-dir', self.root / f'{name}-desync']
        # E has no draw-distance setting; C/R retains its distinct policies.
        if view in ('e,c', 'c'):
            command += ['--draw-distance', 'original']
        if not verify:
            command.append('--no-verify')
        code, text = self.run(name, command, audit)
        if code not in (0, 1):
            raise RuntimeError(f'{name}: unexpected exit {code}: {text.strip()[-1500:]}')
        return code, text


def status(name, code, text, differences=False):
    if code != int(differences):
        raise RuntimeError(f'{name}: unexpected exit {code}: {text.strip()[-1500:]}')


def checkpoints(text, tag):
    if re.search(r'demo: (?:incomplete playback|went off the rails|race \d+ was not entered)', text):
        raise ValueError('changed input playback or race start')
    bad, checked, menu = one(rf'^\[{tag}\] demo: (?:(\d+) of )?([1-9]\d*) checkpoints'
                             r'(?:, all matching| do not match) the recording \((\d+) under a race menu\)$', text)
    return int(bad or 0), (int(checked), int(menu))


@dataclass
class Report:
    paired: tuple
    required: int
    failures: dict


def semantic(text):
    registry, result = one(r'^semantic E-G \(registry (\d+)\), [Ee] vs [Gg]: (passed|FAILED)$', text)
    paired = one(r'^  paired: ([1-9]\d*) session entries, ([1-9]\d*) starts, '
                 r'([1-9]\d*) updates, (\d+) session exits$', text)
    required, failed = one(r'^  ([1-9]\d*) required, (\d+) failed, \d+ not exercised ', text)
    if re.search(r'stream is malformed|unmatched samples|the run did not finish', text):
        raise ValueError('broken semantic stream')
    failures = {}
    for field, row in re.findall(r'^  (\S+) +required +DIFFERS: (.*)$', text, re.MULTILINE):
        if 'missing/unavailable/invalid' in row or 'not rendered' in row:
            raise ValueError(f'{field}: {row}')
        count, episodes, recovered = map(int, one(r'; (\d+)(?: samples)? differ in (\d+) episodes '
                                                 r'\((\d+) recovered\)', row))
        length = re.search(r'; (\d+) race parts differ in length', row)
        failures[field] = (count, episodes, episodes - recovered, int(length[1]) if length else 0)
    # INCOMPLETE, NOT RENDERED, unmatched keys or unknown failure formats
    # are not a budget for accepting an unrelated nonzero process exit.
    if len(failures) != int(failed) or (result == 'FAILED') != bool(failures):
        raise ValueError(f'unaccounted semantic failure: {result}, {failed} failed, {failures}')
    return Report((registry, *paired), int(required), failures)


def paired_pictures(text):
    frames, bad, last = one(r'^e vs g: ([1-9]\d*) race frames compared, '
                            r'(?:identical throughout|([1-9]\d*) different, the last at race frame (\d+))$', text)
    # main.c reports end_k - start_k, not the number of comparisons.
    # Lockstep can compare a held race frame more than once. Keep the
    # affected frame IDs separate from the semantic comparison counts.
    mismatches = set()
    episodes = 0
    previous_end = -1
    for end, number, span in re.findall(
            r'^g and e have the same picture again at race frame (\d+); desync (\d+) spanned (\d+) frames$',
            text, re.MULTILINE):
        episodes += 1
        start = int(end) - int(span)
        if int(number) != episodes or start <= previous_end or int(span) > int(bad or 0):
            raise ValueError(f'inconsistent paired picture episode {number}')
        previous_end = int(end)
        mismatches.update(range(start, max(start + 1, previous_end)))
    if bad:
        summary = one(r'^  video\.picture +required +DIFFERS: (\d+) race frames compared, emitted (\d+) and (\d+); '
                      r'(\d+) differ in (\d+) episodes \((\d+) recovered\), '
                      r'first in race part \d+ at (\d+), last in race part \d+ at (\d+)$', text)
        if (not mismatches or len(mismatches) > int(bad) or int(bad) > int(frames) or
                summary != (frames, frames, frames, bad, str(episodes), str(episodes), str(min(mismatches)), last)
                or max(mismatches) != int(last)):
            raise ValueError('unrecovered or unaccounted paired picture differences')
    elif episodes or re.search(r'^  video\.picture +required +DIFFERS:', text, re.MULTILINE):
        raise ValueError('paired picture differences despite identical summary')
    return int(frames), mismatches


def independent(text):
    pictures = {}
    for part, frame, loading, halt, width, height, digest in re.findall(
            r'^race-picture (\d+) (\d+) (\d+) (\d+) (\d+) (\d+) ([0-9a-f]{16})$', text, re.MULTILINE):
        key = int(part), int(frame)
        if key in pictures or (key[1] != 1 and (key[0], key[1] - 1) not in pictures):
            raise ValueError(f'duplicate or skipped independent picture {key}')
        pictures[key] = (loading, halt, width, height, digest)
    if not pictures:
        raise ValueError('missing independent pictures')
    return pictures


@dataclass
class Stock:
    reports: dict
    completion: dict
    bad_checks: dict
    paired: set
    pictures: dict
    differences: set
    episodes: int
    game: Path


def stock(runner, build, tape, label):
    name = f'{tape.stem}-{label}'
    code, text = runner.replay(name + '-ec', build, tape, 'e,c')
    reports = {'paired': semantic(text)}
    frames, paired = paired_pictures(text)
    completion = {'paired pictures': frames}
    bad_checks = {}
    for tag in 'EG':
        bad_checks[tag], completion[tag] = checkpoints(text, tag)
    status(name + '-ec', code, text, bool(reports['paired'].failures or any(bad_checks.values())))

    pictures, audits = {}, {}
    for view, tag in [('e', 'E'), ('c', 'G')]:
        key = 'solo-' + tag
        audits[tag] = runner.root / f'{name}-{view}.bin'
        code, text = runner.replay(name + '-' + view, build, tape, view, audits[tag])
        bad_checks[key], completion[key] = checkpoints(text, tag)
        status(name + '-' + view, code, text, bool(bad_checks[key]))
        pictures[tag] = independent(text)
    code, text = runner.run(name + '-audit', [runner.build / 'race-audit', audits['E'], audits['G']])
    reports['independent'] = semantic(text)
    status(name + '-audit', code, text, bool(reports['independent'].failures))
    audits['E'].unlink()

    e, g = pictures['E'], pictures['G']
    if e.keys() != g.keys():
        raise ValueError(f'{name}: unpaired independent pictures: {min(e.keys() ^ g.keys())}')
    # Match the live picture policy: neither loading screens nor a halted
    # race are compared. Keep both flags so a changed exclusion cannot pass.
    differences = set()
    episodes = 0
    for key, picture in e.items():
        if picture[:2] == g[key][:2] == ('0', '0') and picture != g[key]:
            episodes += (key[0], key[1] - 1) not in differences
            differences.add(key)
    paired_count = reports['paired'].failures.get('video.picture', (0,))[0]
    print(f'{name}: paired {paired_count}/{frames} different at {len(paired)} distinct race frames; '
          f'independent {len(differences)} different '
          f'in {episodes} episodes; bad checkpoints {bad_checks}', flush=True)
    for mode, report in reports.items():
        if report.failures:
            print(f'  {mode} required (differences, episodes, open, length): {report.failures}', flush=True)
    if tape.stem == 'race1' and (paired or differences or any(bad_checks.values()) or
                                any(report.failures for report in reports.values())):
        raise ValueError(f'{name}: strict parity failed')
    return Stock(reports, completion, bad_checks, paired, pictures, differences, episodes, audits['G'])


def ratchet(runner, oracle, tape):
    before = stock(runner, oracle, tape, 'reference')
    after = stock(runner, runner.build, tape, 'candidate')
    code, text = runner.run(tape.stem + '-state', [runner.build / 'race-state-compare', before.game, after.game])
    status('race-state-compare', code, text)
    print(text.strip(), flush=True)
    if before.completion != after.completion:
        raise ValueError(f'changed input or picture coverage: {before.completion} -> {after.completion}')
    for key, bad in after.bad_checks.items():
        if bad > before.bad_checks[key]:
            raise ValueError(f'{key}: bad checkpoints {before.bad_checks[key]} -> {bad}')
    for mode, new in after.reports.items():
        old = before.reports[mode]
        if new.paired != old.paired or new.required < old.required:
            raise ValueError(f'{mode}: changed semantic boundaries or lost required coverage')
        for field, counts in new.failures.items():
            prior = old.failures.get(field)
            if prior is None or any(a > b for a, b in zip(counts, prior)):
                raise ValueError(f'{mode} {field}: {prior} -> {counts}')
    if not after.paired <= before.paired:
        raise ValueError(f'new paired picture mismatch at {min(after.paired - before.paired)}')
    old_count = before.reports['paired'].failures.get('video.picture', (0,))[0]
    new_count = after.reports['paired'].failures.get('video.picture', (0,))[0]
    if new_count - len(after.paired) > old_count - len(before.paired):
        raise ValueError('increased repeated paired picture mismatches')
    if before.pictures['E'].keys() != after.pictures['E'].keys():
        raise ValueError('changed independent frame coverage')
    for key in after.pictures['E']:
        for tag in 'EG':
            old, new = before.pictures[tag][key], after.pictures[tag][key]
            if old[:2] != new[:2]:
                raise ValueError(f'{tag} changed loading/menu state at {key}')
            if key in after.differences and (key not in before.differences or old != new):
                raise ValueError(f'new independent picture mismatch at {key}: {tag} {old} -> {new}')
    if after.episodes > before.episodes:
        raise ValueError(f'independent episodes {before.episodes} -> {after.episodes}')


def mirror(runner, tape):
    # race2 checkpoints are tested above, independently and in lockstep.
    # Native recordings have no E path. Check the original 8x mirror even
    # when its input-identical 1x control passes (and vice versa).
    verify = tape.stem == 'race1'
    code, text = runner.replay(tape.stem + '-cr', runner.build, tape, 'c,r', verify=verify)
    status(tape.stem + '-cr', code, text)
    summary = one(r'^C vs R: [1-9]\d* semantic starts and [1-9]\d* gameplay updates compared, identical throughout$', text)
    if verify:
        if checkpoints(text, 'G')[0]:
            raise ValueError('C/R checkpoint differences')
    elif '[G] demo: completed input playback (picture verification disabled)' not in text:
        raise ValueError('C/R incomplete input')
    print(f'{tape.stem}: {summary}', flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('build', type=Path)
    parser.add_argument('oracle', type=Path, help='frozen desktop binary directory')
    for flag in ('--disc', '--core', '--bios'):
        parser.add_argument(flag, type=Path, required=True)
    parser.add_argument('--logs', type=Path, help='save comparison logs, not multi-gigabyte temporary audits')
    parser.add_argument('--case', action='append', choices=CASES, help='repeat to select cases (default: all)')
    args = parser.parse_args()
    args.build, args.oracle = args.build.resolve(), args.oracle.resolve()
    if args.build.samefile(args.oracle):
        parser.error('oracle must be a separate frozen desktop build')
    if args.logs:
        args.logs.mkdir(parents=True, exist_ok=True)
    failed = False
    for case in args.case or CASES:
        native = case.startswith('native-')
        for name in NATIVE if native else (case,):
            tape = DEMOS / f'{name}.dmo'
            with TemporaryDirectory(dir=args.build) as directory:
                runner = Runner(args, Path(directory))
                try:
                    if not native:
                        ratchet(runner, args.oracle, tape)
                    if case == 'native-1x':
                        tape = control(tape, runner.root)
                    mirror(runner, tape)
                    print(f'PASS {case}: {name}', flush=True)
                except (OSError, RuntimeError, ValueError, subprocess.TimeoutExpired) as error:
                    print(f'FAIL {case}: {name}: {error}', file=sys.stderr)
                    failed = True
    return int(failed)


if __name__ == '__main__':
    try:
        sys.exit(main())
    except OSError as error:
        sys.exit(f'FAIL replay ratchet: {error}')
