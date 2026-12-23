"""Tests for experimental Option A (--native-mode framed-eoj, lp01-framed-eoj/1).
Covers P9 (literal 6xFF & DLE in DATA), P10 (bytewise/split delivery),
P12 (back-to-back jobs with zero idle gap), P22 (missing CLOSE / CLOSE without EOJ / EOF).
"""
import json
import os
import signal
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

LPRIP = sys.argv[1]
LPNATIVE = sys.argv[2]


def run_cli(*args):
    r = subprocess.run([LPRIP, *args], capture_output=True, text=True, timeout=10)
    return r.returncode, r.stdout, r.stderr


def wait_for(pred, timeout=6.0):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        v = pred()
        if v:
            return v
        time.sleep(0.05)
    return pred()


def dle_escape(b: bytes) -> bytes:
    return b.replace(b'\x10', b'\x10\x10')


def make_job(data: bytes, with_eoj=True, with_close=True) -> bytes:
    out = bytearray(b'\x10O\r\r')
    out.extend(dle_escape(data))
    if with_eoj:
        out.extend(b'\x10E')
    if with_close:
        out.extend(b'\x10C\r\r\x10Z')
    return bytes(out)


class FramedEojTests(unittest.TestCase):
    def start_service(self, tmp: Path, src: Path):
        root = tmp / 'root'
        root.mkdir(mode=0o700)
        p = subprocess.Popen(
            [LPRIP, 'serve', '--root', str(root), '--printers', 'LP01',
             '--native-source', str(src), '--native-from', 'beginning',
             '--native-mode', 'framed-eoj'],
            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
        )
        ok = wait_for(lambda: run_cli('status', '--root', str(root), '--printer', 'LP01')[0] == 0)
        self.assertTrue(ok, f'service failed to start: {p.stderr.read() if p.poll() is not None else "running"}')
        return root, p

    def stop_service(self, p):
        p.send_signal(signal.SIGTERM)
        p.wait(timeout=8)

    def test_p9_p12_literal_six_ff_dle_crcr_and_back_to_back_jobs(self):
        with tempfile.TemporaryDirectory(prefix='framed-eoj-') as td:
            tmp = Path(td)
            src = tmp / 'lp01.out'
            src.write_bytes(b'')
            root, proc = self.start_service(tmp, src)
            try:
                # Job 1: literal 6xFF line, literal DLE 'E', literal DLE 'C', CR CR in DATA
                d1 = b'\r\nHEADER\r\r\x0cNEXT PAGE\n' + b'\x0c'*6 + b'\n\x10E\x10C\x10O\x10Z\nLAST LINE'
                # Job 2: back-to-back in the exact same write with zero idle gap!
                d2 = b'\r\x0cJOB TWO PAGE 1\nJOB TWO LAST\n'
                with src.open('ab') as f:
                    f.write(make_job(d1) + make_job(d2))
                    f.flush()

                def two_ready():
                    return sorted(root.rglob('*.READY'))
                ready = wait_for(lambda: two_ready() if len(two_ready()) == 2 else None)
                self.assertIsNotNone(ready, f'Expected 2 published reports, got {two_ready()}')

                # Verify protocol, no leftover CR CR, exact bodies, no 3rd phantom job
                time.sleep(0.3)
                self.assertEqual(len(two_ready()), 2)
                for idx, rfile in enumerate(ready):
                    stem = rfile.with_suffix('')
                    manifest = json.loads(Path(str(stem) + '.json').read_text())
                    self.assertEqual(manifest['wire_protocol'], 'lp01-framed-eoj/1')
                    self.assertEqual(manifest['host_state'], 'SEALED')
                    self.assertIsNone(manifest['application_exit'])
                    body = Path(str(stem) + '.body').read_bytes()
                    if idx == 0:
                        self.assertIn(b'\x0c'*6, body)
                        self.assertIn(b'\x10E\x10C\x10O\x10Z', body)
                        self.assertIn(b'LAST LINE', body)
                    else:
                        self.assertIn(b'JOB TWO PAGE 1', body)
                        self.assertIn(b'JOB TWO LAST', body)
                        self.assertFalse(body.startswith(b'\r\r'))

                rc, out, _ = run_cli('status', '--root', str(root), '--printer', 'LP01')
                self.assertEqual(rc, 0)
                st = json.loads(out)
                self.assertEqual(st['wire_protocol'], 'lp01-framed-eoj/1')
                self.assertEqual(st['reports_this_session'], 2)
                self.assertEqual(st['unresolved_wire_bytes'], 0)
            finally:
                self.stop_service(proc)

    def test_p10_p22_bytewise_and_deferred_close_and_no_eoj_close(self):
        with tempfile.TemporaryDirectory(prefix='framed-eoj-') as td:
            tmp = Path(td)
            src = tmp / 'lp01.out'
            src.write_bytes(b'')
            root, proc = self.start_service(tmp, src)
            try:
                # 1. CLOSE without EOJ -> must NOT cut!
                with src.open('ab') as f:
                    f.write(make_job(b'\r\nNO EOJ JOB\n', with_eoj=False, with_close=True))
                    f.flush()
                time.sleep(0.4)
                self.assertEqual(len(list(root.rglob('*.READY'))), 0)

                # 2. EOJ without CLOSE -> must stay pending, NOT cut!
                with src.open('ab') as f:
                    f.write(make_job(b'\r\nPENDING CLOSE\n', with_eoj=True, with_close=False))
                    f.flush()
                time.sleep(0.4)
                self.assertEqual(len(list(root.rglob('*.READY'))), 0)

                # 3. Deliver CLOSE envelope byte-by-byte: cut ONLY on final 'Z'!
                close_env = b'\x10C\r\r\x10Z'
                for i, byte in enumerate(close_env):
                    with src.open('ab') as f:
                        f.write(bytes([byte]))
                        f.flush()
                    if i < len(close_env) - 1:
                        time.sleep(0.15)
                        self.assertEqual(len(list(root.rglob('*.READY'))), 0)
                ready = wait_for(lambda: list(root.rglob('*.READY')) or None)
                self.assertEqual(len(ready), 1)
            finally:
                self.stop_service(proc)


if __name__ == '__main__':
    unittest.main(argv=[sys.argv[0]], verbosity=2)
