#!/usr/bin/env python3
"""Pass a game binary to also exercise real branch playback and stale cases."""
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.director_lab import EXAMPLE, HZ, Sample, Tape, candidates, check_inputs, measure, pal_inputs, report

GAME = Path(sys.argv.pop(1)).resolve() if len(sys.argv) > 1 and Path(sys.argv[1]).is_file() else None


class DirectorLab(unittest.TestCase):
    @unittest.skipUnless(GAME, 'supply the launcher for the real race test')
    def test_verify_every_branch_and_reject_a_changed_witness(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            tape = root / 'input.dmo'
            # End within a second of the fork. Change controls on every
            # field so a one-word offset or a mid-step change is visible.
            tape.write_text(EXAMPLE.split('actions 0024')[0].replace('0020 850', '0020 390') +
                            ''.join(f'actions {0x24 if i < 18 else 0x28:04x} 1 {0x80808080 + i:08x} '
                                    f'80808080 3 {i * 0x01010101:08x}\n' for i in range(40)))
            command = [sys.executable, Path(__file__).resolve().parents[1] / 'tools/director_lab.py',
                       '--game', GAME, '--out', root, tape, '--fork', '390']
            subprocess.run(command, check=True, stdout=subprocess.PIPE, timeout=20)
            run = [GAME, '--isolated', '--headless', '--view', 'c', '--turbo', '--lab', root]
            result = subprocess.run(run, text=True, capture_output=True, timeout=12)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            for policy in ('Hold', 'Recorded'):
                for side in 'AB':
                    self.assertIn(f'{policy} {side} verified', result.stdout)
            fields = (root / 'cases.tsv').read_text().strip().split('\t')
            self.assertLess(int(fields[4]), 1000)
            for side in 'ab':
                held = (root / f'{fields[0]}-{side}.tsv').read_text().splitlines()
                driven = (root / f'{fields[9]}-{side}.tsv').read_text().splitlines()
                self.assertEqual(held[0], driven[0])
                self.assertNotEqual(held[-1].split()[3:7], driven[-1].split()[3:7])
            trace = root / f'{fields[9]}-b.tsv'
            rows = trace.read_text().splitlines()
            fields = rows[8].split()
            fields[2] = f'{int(fields[2], 16) ^ 1:x}'
            rows[8] = ' '.join(fields)
            trace.write_text('\n'.join(rows) + '\n')
            result = subprocess.run(run, text=True, capture_output=True, timeout=12)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn('Recorded B word 398:', result.stderr)

    @unittest.skipUnless(GAME, 'supply the launcher for the real race test')
    def test_native_clock_crosses_field_before_next_input_latch(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            tape = root / 'input.dmo'
            header = EXAMPLE.split('actions 0024')[0].replace('0020 850', '0020 391').replace('262\n', '262 2 1\n')
            changes = ''.join(f'actions 0024 1 {0x80808080 + i:08x} 00000000 1 {i:04x}\n' for i in range(20))
            for original in (False, True):
                with self.subTest(original=original):
                    flags = 2346760871 | (int(original) << 8)
                    tape.write_text(header.replace('2346760871', str(flags)) + changes)
                    subprocess.run([sys.executable, Path(__file__).resolve().parents[1] / 'tools/director_lab.py',
                                    '--game', GAME, '--out', root, tape, '--fork', '391', '--rate', '4'],
                                   check=True, stdout=subprocess.PIPE, timeout=20)
            result = subprocess.run([GAME, '--isolated', '--headless', '--view', 'c', '--turbo', '--music', 'off',
                                     '--lab', root], text=True, capture_output=True, timeout=15)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertEqual(result.stdout.count('Recorded B verified'), 2)
            self.assertEqual(result.stdout.count('Hold B verified'), 2)

    @unittest.skipUnless(GAME, 'supply the launcher for the real race test')
    def test_saved_event_replays_original_substep_corrections(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            event = root / 'event'
            event.mkdir()
            header = EXAMPLE.split('actions 0024')[0].replace('0020 850', '0020 2450')
            header = header.replace('2346760871', '2347809447').replace('262\n', '262 2 1\n')
            changes = ''.join(f'actions {0x24 if i < 25 else 0x28:04x} 1 {0x80808080 + i:08x} 00000000 1\n'
                              for i in range(70))
            (event / 'race.dmo').write_text(header + changes)
            (event / 'event.tsv').write_text('2500\twall bounce\n')
            subprocess.run([sys.executable, Path(__file__).resolve().parents[1] / 'tools/director_lab.py',
                            '--game', GAME, '--out', root, event], check=True, stdout=subprocess.PIPE, timeout=20)
            fields = (root / 'cases.tsv').read_text().strip().split('\t')
            self.assertEqual(fields[1], '8')
            self.assertLess(int(fields[2]), 2500)
            self.assertEqual(fields[3], fields[11])
            self.assertGreaterEqual(int(fields[11]), 200)
            self.assertIn('wall bounce', fields[14])
            original = Tape(header + changes)
            b = Tape((root / f'{fields[9]}-b.dmo').read_text())
            self.assertEqual(list(b.inputs(2450, 70)), list(original.inputs(2450, 70)))
            a = (root / f'{fields[9]}-a.dmo').read_text()
            self.assertTrue(a.startswith('session 2347809447 '))
            self.assertIn('\nport 2346760871 ', a)
            result = subprocess.run([GAME, '--isolated', '--headless', '--view', 'c', '--turbo', '--lab', root],
                                    text=True, capture_output=True, timeout=15)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            for policy in ('Recorded', 'Hold'):
                for side in 'AB':
                    self.assertIn(f'{policy} {side} verified', result.stdout)

    def test_pal_downsampling_observes_request_starts_not_results(self):
        start = Sample(1, 0, 1, 0, 1, 0, 1, 2, 3, 4, 5, 6, 10, 0, 25600)
        donor = [start._replace(word=i + 1, ticks=t) for i, t in enumerate((0, 5, 10, 15, 20, 25))]
        pal = [start, start._replace(ticks=12), start._replace(ticks=20), start._replace(ticks=40)]
        self.assertEqual(list(pal_inputs(pal, donor, 'abcde')), ['a', 'c', 'e'])
        for invalid in (0, 7):
            with self.assertRaisesRegex(ValueError, 'event word'):
                list(candidates(donor, None, 1, invalid))

    def test_detached_fork_clears_only_the_rate(self):
        for rate in (2, 4, 8):
            flags = 2346760871 | rate << 17
            tape = Tape(EXAMPLE.replace('2346760871', str(flags)))
            self.assertEqual(tape.rate, rate)
            prefix, change, _ = tape.fork(900, 0)
            self.assertTrue(prefix.startswith(f'session {flags} '))
            self.assertEqual(change, 'port 2346760871 2 2 1 0 0 0 6 0 2753547247 262\n')
            with self.assertRaisesRegex(ValueError, 'single rate'):
                Tape(prefix + change + 'actions 0020 10\n')

    def test_fork_mid_run_preserves_active_port_and_both_players(self):
        prefix = ('session 2346760871 2 2 1 0 0 0 0 6 0 2753547247 262\n'
                  'race single-race wipeout vector porto-kora feisar - grid 8 round 1 challenge 0 0 rules 0\n'
                  'seeds 00000123 00000124 00000125 00000126 00000127 page 0 pal 0\n'
                  'pads 2\nactions 0020 9\n')
        port = 'port 2346760871 2 2 1 0 0 0 6 0 2753547247 262 2 1\n'
        controls = 'actions 00240020 10 80808080 fefefefe 3 10203040\n'
        tape = Tape(prefix + port + controls + 'hold 0000 3\n')
        common, change, hold = tape.fork(11, 8)
        self.assertEqual(common, prefix + port + controls.replace(' 10 ', ' 2 '))
        self.assertEqual(change, port.replace('2346760871', '2347809447'))
        self.assertEqual(hold.format(10), controls)
        # On the last word before the port change, use session settings,
        # without copying the session-only card state into a port record.
        self.assertEqual(tape.fork(9, 8)[1], 'port 2347809447 2 2 1 0 0 0 6 0 2753547247 262\n')
        self.assertEqual(list(tape.inputs(18, 2)), [controls.replace(' 10 ', ' {} '), 'hold 0000 {}\n'])
        with self.assertRaisesRegex(ValueError, 'port at word 10'):
            list(tape.inputs(9, 1))

    def test_input_check_includes_substeps_and_both_pads(self):
        a = Sample(1, 0, 1, 0, 1, 0, 1, 2, 3, 4, 5, 6, 10, 0, 25600)
        update = a._replace(word=2, latch=1, pad1=9, pad2=7, brakes=5)
        for change in (dict(pad1=8), dict(pad2=8), dict(brakes=0)):
            with self.assertRaisesRegex(ValueError, 'detached word 3'):
                check_inputs([a, update], [a, update, update._replace(word=3, latch=2, **change)], HZ)

    def test_report_keeps_policy_reviews_separate(self):
        with tempfile.TemporaryDirectory() as tmp, redirect_stdout(StringIO()) as output:
            root = Path(tmp)
            (root / 'cases.tsv').write_text('held\t8\t42\t200\t1000\t72\tcontact\tHit\tNote\t'
                                            'driven\t14\t250\tshield\tLoss\tNote\n')
            (root / 'reviews.tsv').write_text('held\tconfirm\tyes\ndriven\treject\tno\n')
            report(root, None)
            self.assertIn('held\t8x\tHold\t72\tHit\tconfirm\tyes', output.getvalue())
            self.assertIn('driven\t8x\tRecorded\t14\tLoss\treject\tno', output.getvalue())

    def test_shared_timestamps_and_inclusive_endpoint(self):
        start = Sample(10, HZ, 2, 0, 1, 0xabc, 0, 0, 0, 200, 0, 0, 200, 0, 25600)
        end = start._replace(word=11, ticks=2 * HZ, x=100, contact=1, shield=25344)
        other = [start, end._replace(x=800), end._replace(word=12, x=125, shield=25600),
                 end._replace(word=13, ticks=2 * HZ + 1, x=500)]
        self.assertEqual(measure([start, end], other, None), (25, 1000, 'ship contact', 1.0))

    def test_import_clear_is_idempotent_and_preserves_history(self):
        with tempfile.TemporaryDirectory() as tmp, redirect_stdout(StringIO()) as output:
            root = Path(tmp)
            (root / 'cases.tsv').write_text('clip\t8\t42\t200\t1000\t72\tcontact\tHit\tNote\n')
            history = root / 'reviews.tsv'
            history.write_text('clip\tconfirm\tyes\n')
            incoming = root / 'remote.tsv'
            incoming.write_text('clip\tflag\todd\nclip\tclear\t\n')
            report(root, incoming)
            report(root, incoming)
            self.assertEqual(history.read_text(), 'clip\tconfirm\tyes\nclip\tclear\t\n')
            self.assertIn('Hit\tunreviewed\t\n', output.getvalue())


if __name__ == '__main__':
    unittest.main()
