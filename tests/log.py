#!/usr/bin/env python3
"""Exercise terminal/plain stream boundaries and fragmented log messages."""
import errno
import os
from pathlib import Path
import pty
import re
import subprocess
import sys
import tempfile
import unittest

PROBE = sys.argv.pop(1)
ANSI = re.compile(rb"\x1b\[[0-9;]*m")


def capture(out_tty=False, err_tty=False, prefix=False, **settings):
    env = dict(os.environ, TERM="xterm-256color")
    env.pop("NO_COLOR", None)
    for name, value in settings.items():
        if value is None:
            env.pop(name, None)
        else:
            env[name] = value
    pairs = [pty.openpty() if enabled else None for enabled in (out_tty, err_tty)]
    try:
        with tempfile.TemporaryDirectory() as directory:
            report = Path(directory) / "report.txt"
            result = subprocess.run(
                [PROBE, "e" if prefix else "", str(report)],
                stdout=pairs[0][1] if pairs[0] else subprocess.PIPE,
                stderr=pairs[1][1] if pairs[1] else subprocess.PIPE,
                env=env, timeout=10, check=True,
            )
            if report.read_bytes() != b"file mismatch\n":
                raise AssertionError("a report file received terminal decoration")
        streams = [result.stdout, result.stderr]
        for i, pair in enumerate(pairs):
            if pair is None:
                continue
            os.close(pair[1])
            pairs[i] = (pair[0], None)
            chunks = []
            while True:
                try:
                    chunk = os.read(pair[0], 8192)
                except OSError as error:
                    if error.errno != errno.EIO:
                        raise
                    break
                if not chunk:
                    break
                chunks.append(chunk)
            streams[i] = b"".join(chunks).replace(b"\r\n", b"\n")
        return streams
    finally:
        for pair in pairs:
            if pair:
                for fd in pair:
                    if fd is not None:
                        os.close(fd)


class LogTests(unittest.TestCase):
    def test_terminal_colors_and_partial_resets(self):
        out, err = capture(True, True)
        self.assertIn(b"\x1b[31mmismatch\x1b[0m\n", err)
        self.assertIn(b"\x1b[32mmatch \x1b[0m", out)
        self.assertIn(b"\x1b[32mcontinued\x1b[0m\n", out)
        self.assertIn(b"\x1b[37mneutral mentions differs ", out)
        self.assertIn(b"\x1b[33mcoverage\x1b[0m\n", err)
        self.assertIn(b"\x1b[37mafter\x1b[0m\n", out)
        self.assertTrue(out.endswith(b"partial\x1b[0m"))
        self.assertIn(b"\x1b[31mstderr mismatch\x1b[0m\n", err)
        self.assertIn(b"\x1b[37mstderr neutral\x1b[0m\n", err)

    def test_redirecting_stdout_keeps_diagnostics(self):
        out, err = capture()
        self.assertNotIn(b"mismatch", out)
        self.assertNotIn(b"coverage", out)
        self.assertEqual(err.splitlines(), [b"mismatch", b"coverage", b"stderr mismatch", b"stderr neutral"])

    def test_plain_bytes_and_prefixes_survive_fragmentation(self):
        for prefix in (False, True):
            with self.subTest(prefix=prefix):
                plain = capture(prefix=prefix)
                colored = capture(True, True, prefix=prefix)
                self.assertEqual([ANSI.sub(b"", s) for s in colored], plain)
                for line in plain[0].splitlines():
                    if prefix and line:
                        self.assertTrue(line.startswith(b"[E] "))
                        self.assertEqual(line.count(b"[E] "), 1)
                    else:
                        self.assertNotIn(b"[E] ", line)
                self.assertNotIn(b"\x1b", b"".join(plain))

    def test_capability_and_opt_out(self):
        for settings in ({"TERM": "dumb"}, {"TERM": "unknown"}, {"TERM": ""},
                         {"TERM": None}, {"NO_COLOR": "1"}):
            with self.subTest(settings=settings):
                self.assertNotIn(b"\x1b", b"".join(capture(True, True, **settings)))
        self.assertIn(b"\x1b[32m", capture(True, NO_COLOR="")[0])

    def test_capability_is_per_stream(self):
        for out_tty, err_tty in ((True, False), (False, True)):
            streams = capture(out_tty, err_tty)
            self.assertEqual(b"\x1b[32m" in streams[0], out_tty)
            self.assertEqual(b"\x1b[31m" in streams[1], err_tty)


if __name__ == "__main__":
    unittest.main()
