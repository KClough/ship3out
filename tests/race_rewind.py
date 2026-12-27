#!/usr/bin/env python3
"""Run the real threaded game against a disposable, native race tape."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest

GAME = Path(sys.argv.pop(1)).resolve()


class RaceRewind(unittest.TestCase):
    def setUp(self):
        root = tempfile.TemporaryDirectory()
        self.addCleanup(root.cleanup)
        self.root = Path(root.name)
        self.demo = self.root / 'drive.dmo'

    def drive(self, rate, timing=0, phase=0):
        flags = (2346760871 & ~(15 << 17)) | rate << 17
        self.demo.write_text(
            f'session {flags} 2 2 1 0 0 0 0 6 0 2753547247 262' + (f' {timing}' if timing else '') + '\n'
            'race single-race wipeout vector porto-kora feisar - grid 8 round 1 challenge 0 0 rules 0\n'
            f'seeds 00000123 00000124 00000125 00000126 00000127 page 0 pal {phase}\n'
            'pads 2\n'
            f'actions 0020 {420 + 210 * rate} 80808080 00000000 1\n')

    def run_game(self, commands):
        script = self.root / 'commands'
        script.write_text('until phase 1\n' + commands + 'quit\n')
        result = subprocess.run([GAME, '--isolated', '--data-dir', self.root, '--headless', '--turbo',
                                 '--skip-movies', 'on', '--rewind', 'on', '--view', 'c', '--dev', script],
                                text=True, capture_output=True, timeout=12)
        output = result.stdout + result.stderr
        self.assertEqual(result.returncode, 0, output)
        self.assertNotIn('mismatch', output, output)
        self.assertNotIn('Incompatible', output, output)
        points = re.findall(r'timeline \d+\.\.(\d+) clock (\d+) phase (\d+) state (\w+)', output)
        self.assertTrue(points and all(int(p[0]) for p in points), output)
        return points, output

    def test_clock_handoff(self):
        # End away from phase zero: the next field and a step can differ by
        # one bus tick. Compare the entire fleet, pickups, weapons and RNG.
        for rate in (0, 3, 8):
            with self.subTest(rate=rate):
                snapshots = []
                for timing in (1, 2):
                    self.drive(rate, timing, 709378)
                    points, output = self.run_game(f'practice {self.demo}\ntimeline\n'
                                                   'pad 4080 40\nstep 31\ntimeline\n')
                    self.assertEqual(len(points), 2, output)
                    snapshots.append(points)
                self.assertEqual(*snapshots)

    def test_replay_and_fork(self):
        for rate in (0, 1, 2, 4, 8):
            with self.subTest(rate=rate):
                self.drive(rate)
                points, output = self.run_game(
                    f'practice {self.demo}\ntimeline\nquick-save\npad 4000 60\nstep 20\ntimeline\n'
                    'back 1\ntimeline\nquick-load\ntimeline\npad 4000 60\nstep 20\ntimeline\n'
                    'quick-load\npad 4080 60\nstep 20\ntimeline\n')
                self.assertEqual(len(points), 6, output)
                original, before, back, restored, repeated, branch = points
                self.assertLess(int(back[0]), int(before[0]), output)
                self.assertEqual(original, restored, output)
                self.assertEqual(before, repeated, output)
                self.assertNotEqual(before[3], branch[3], output)
                self.assertEqual(output.count('rewound to'), 3, output)

    def test_review_keeps_recorded_future(self):
        self.drive(8)
        start = f'practice {self.demo}\npad 4000 80\nstep 40\ntimeline\n'
        end = 'pad 4080 60\nstep 31\ntimeline\n'
        control, _ = self.run_game(start + end)
        points, output = self.run_game(start + 'review\nback 20\ntimeline\nbookmark\nreview\ntimeline\n' + end)
        self.assertEqual(len(points), 4, output)
        self.assertLess(int(points[1][0]), int(points[0][0]))
        self.assertEqual(points[0], points[2])
        self.assertEqual(points[2:], control, output)
        marker, = self.root.rglob('event.tsv')
        selected, original = re.search(r'review word (\d+)/(\d+)', output).groups()
        self.assertEqual(marker.read_text().split('\t')[0], selected)
        self.assertLess(int(selected), int(original))
        self.assertTrue(marker.with_name('race.dmo').is_file())

    def test_director_seek(self):
        # Revisit the middle of a run, cross its boundary, then return from
        # before the first usable checkpoint. The tape must remain read-only.
        for rate in (0, 8):
            with self.subTest(rate=rate):
                self.drive(rate)
                with self.demo.open('a') as f:
                    f.write('actions 0024 50\nactions 0028 130\n')
                original = self.demo.read_bytes()
                middle = 420 + 210 * rate - 20
                script = self.root / 'commands'
                script.write_text(
                    f'until phase 2\nseek {middle}\ntimeline\nbookmark\nstep 40\ntimeline\n'
                    f'seek {middle - 200}\nstep 200\ntimeline\nstep 40\ntimeline\nback 1\ntimeline\n'
                    f'seek {middle - 150}\nseek {middle}\ntimeline\n'
                    f'seek 1\nseek {middle}\ntimeline\nstep 40\ntimeline\nstep 160\nquit\n')
                result = subprocess.run([GAME, '--isolated', '--headless', '--turbo', '--view', 'c',
                                         '--data-dir', self.root,
                                         '--replay', self.demo, '--replay-settings', '--dev', script],
                                        text=True, capture_output=True, timeout=12)
                output = result.stdout + result.stderr
                self.assertEqual(result.returncode, 0, output)
                points = re.findall(r'timeline \d+\.\.(\d+) clock (\d+) phase (\d+) state (\w+)', output)
                self.assertEqual(len(points), 8, output)
                self.assertEqual(points[0:2], points[2:4], output)
                self.assertEqual(points[0], points[5], output)
                self.assertEqual(points[0:2], points[6:8], output)
                self.assertLess(int(points[4][0]), int(points[3][0]), output)
                self.assertEqual(self.demo.read_bytes(), original)
                marker, = self.root.rglob('event.tsv')
                self.assertEqual(int(marker.read_text().split('\t')[0]), middle)
                exported = marker.with_name('race.dmo')
                replay = subprocess.run([GAME, '--isolated', '--headless', '--turbo', '--view', 'c',
                                         '--replay', exported, '--replay-settings', '--no-verify'],
                                        capture_output=True, text=True, timeout=12)
                self.assertEqual(replay.returncode, 0, replay.stderr)
                marker.unlink()

    def test_results_replay(self):
        # With saves off, replay the live inputs and return without the
        # previous confirm or Start press immediately reopening the player.
        cross = 'pad 4000 4\nstep 24\n'
        script = self.root / 'commands'
        script.write_text('until phase 1\nstep 24\n' + cross * 6 +
                          'until phase 2 200\nstep 100\ntimeline\nautopilot on\nwarp 12\n'
                          'pad 4000 2000\nuntil finish 1600\nautopilot off\npad 0 1\nstep 120\n' +
                          cross * 3 + 'pad 10 4\nstep 24\n' + cross +
                          'seek 101\ntimeline\nseek 300\nseek 1\nseek 101\ntimeline\n'
                          'pad 8 1\nstep 40\nstatus\nquit\n')
        result = subprocess.run([GAME, '--isolated', '--headless', '--turbo', '--view', 'c',
                                 '--preset', 'classic', '--language', 'en', '--recording', 'off',
                                 '--skip-movies', 'on', '--dev', script],
                                text=True, capture_output=True, timeout=20)
        output = result.stdout + result.stderr
        self.assertEqual(result.returncode, 0, output)
        points = re.findall(r'timeline \d+\.\.(\d+) clock (\d+) phase (\d+) state (\w+)', output)
        self.assertEqual(len(points), 3, output)
        self.assertEqual(points[0][0], '0', output)  # No live history by default.
        self.assertEqual(points[1], points[2], output)
        self.assertNotEqual(points[1][0], '0', output)
        finish = re.search(r'finish 1600: met at frame (\d+)', output)
        self.assertIsNotNone(finish, output)
        self.assertGreater(int(re.findall(r'\[G\] frame (\d+) phase 2', output)[-1]), int(finish[1]), output)

    def test_restart_and_rate_change(self):
        self.drive(8, timing=2)
        points, output = self.run_game(f'practice {self.demo}\nquick-save\ntimeline\nstate-rate\nstep 40\n'
                                       'state-slot\nquick-save\ntimeline\n')
        self.assertIn('Stock PAL', output)
        cold, output = self.run_game('quick-load\ntimeline\nstate-slot\nquick-load\ntimeline\n')
        self.assertEqual([p[1:] for p in cold], [p[1:] for p in points], output)
        self.assertEqual(cold[-1][2], '0')


if __name__ == '__main__':
    unittest.main()
