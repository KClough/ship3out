#!/usr/bin/env python3
"""Round-trip native fixtures through the launcher with installed game assets."""
from pathlib import Path
import os
import struct
import subprocess
import sys
import tempfile
import unittest

GAME = Path(sys.argv.pop(1)).resolve()
DEMOS = Path(__file__).with_name('demos')


class DemoRoundtrip(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)

    def record(self, source, dest, *options, status=0, circuit=None):
        env = None
        if circuit is not None:
            setup = self.root / f'{source.stem}.start'
            env = dict(os.environ, SHIP3OUT_RACE_SETUP=str(setup))
        result = subprocess.run([GAME, '--isolated', '--headless', '--turbo', '--fps', 'pal',
                                 '--replay', source, '--record', dest, *options],
                                capture_output=True, text=True, timeout=90, env=env)
        if circuit is not None:
            # ShipSimStart starts with LinkRaceSetup: mode, league, speed, track.
            # Check the actual grid even if someone refreshed the wrong pictures.
            self.assertTrue(setup.exists(), result.stdout + result.stderr)
            _, league, _, track = struct.unpack_from('=4I', setup.read_bytes())
            self.assertEqual((league, track), (1, circuit), source.name)
        self.assertEqual(result.returncode, status, result.stdout + result.stderr)

    def test_native_sessions(self):
        for track, circuit, preset in [('porta-kora', 1, 'classic'), ('sampa-run', 2, 'improved')]:
            with self.subTest(track=track):
                source = DEMOS / f'{track}-pal8x.dmo'
                dest = self.root / source.name
                self.record(source, dest, '--preset', preset, '--replay-settings', circuit=circuit)
                self.assertEqual(dest.read_bytes(), source.read_bytes())

    def test_replay_profile(self):
        source = self.root / 'profile.dmo'
        source.write_text('session 2347809447 2 2 1 0 0 0 0 6 0 2753547247 262\n'
                          'race single-race wipeout vector porto-kora feisar - grid 8 round 1 challenge 0 0 rules 0\n'
                          'seeds 00000123 00000124 00000125 00000126 00000127 page 0 pal 0\n'
                          'pads 2\nactions 0020 201 80808080 00000000 1\n')
        for args, rate in [((), 0), (('--sim-rate', '3x'), 3), (('--replay-settings',), 8)]:
            with self.subTest(args=args):
                dest = self.root / f'profile-{rate}.dmo'
                self.record(source, dest, '--preset', 'classic', *args)
                header = next(s for s in dest.read_text().splitlines() if s.startswith('session '))
                self.assertEqual((int(header.split()[1]) >> 17) & 15, rate)
                self.record(dest, self.root / 'again.dmo', '--preset', 'classic', '--replay-settings')

    def test_saved_race(self):
        source = self.root / 'race.dmo'
        source.write_text(
            'session 2347809447 2 2 1 0 0 0 0 6 0 2753547247 262\n'
            'race single-race wipeout vector porto-kora feisar - grid 8 round 1 challenge 0 0 rules 0\n'
            'seeds 00000123 00000124 00000125 00000126 00000127 page 0 pal 0\n'
            'pads 2\n'
            'actions 0020 201 80808080 00000000 1\n')
        checked = self.root / 'checked.dmo'
        self.record(source, checked, '--preset', 'classic')
        # Loading must not consume input or shift the checkpoint cadence.
        lines = checked.read_text().splitlines()
        self.assertEqual([int(s.split()[1]) for s in lines if s.startswith('check ')], [97, 194])
        self.assertEqual(sum(int(s.split()[2]) for s in lines if s.startswith('actions ')), 201)
        again = self.root / 'again.dmo'
        self.record(checked, again, '--preset', 'classic')
        self.assertEqual(again.read_bytes(), checked.read_bytes())

    def test_refresh_in_place(self):
        # End the excerpt on the first checkpoint so a stale final picture
        # distinguishes a real rerecording from copying the input verbatim.
        original = (DEMOS / 'porta-kora-pal8x.dmo').read_bytes()
        end = original.index(b'\n', original.index(b'\ncheck ') + 1) + 1
        excerpt = original[:end]
        stale = excerpt.rsplit(b' ', 1)[0] + b' 0000000000000000\n'
        path = self.root / 'refresh.dmo'
        path.write_bytes(stale)
        self.record(path, path, '--preset', 'classic', '--replay-settings', status=1)
        self.assertEqual(path.read_bytes(), stale)
        self.record(path, path, '--preset', 'classic', '--replay-settings', '--no-verify', '--frames', '10', status=1)
        self.assertEqual(path.read_bytes(), stale)
        self.record(path, path, '--preset', 'classic', '--replay-settings', '--no-verify')
        self.assertEqual(path.read_bytes(), excerpt)


if __name__ == '__main__':
    unittest.main()
