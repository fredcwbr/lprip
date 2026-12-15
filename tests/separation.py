#!/usr/bin/env python3
"""Offline orchestration of the real C collector; not a substitute decoder.

Scope: ordered cuts, exact captured-wire preservation and concurrent LP isolation.
ASSUMED, NOT TESTED: spooler filename-collision handling and crash recovery.
No SIM990 execution, configuration change, native driver or crash injection.
Project: Frederico Carlos Wilhelms. Assistance: Academia Co-scientist /
Academia.edu, GPT-6.1 Sol, remote headless Linux.
"""
import concurrent.futures
import hashlib
import json
import os
from pathlib import Path
import select
import socket
import subprocess
import sys
import tempfile
import time
import unittest

BINARY = str(Path(sys.argv.pop(1)).resolve())
END = b'\x0c' * 6 + b'\n'

class Separation(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='lprip-')
        self.root = Path(self.temp.name)
        self.env = {k: v for k, v in os.environ.items() if not k.startswith('LPRIP_')}
        self.env['LPRIP_FILENAME'] = '{printer}-NNNNNN-AAAA-XXXXXX'
        self.process = subprocess.Popen(
            [BINARY, 'serve', '--root', str(self.root), '--printers', 'LP01,LP02'],
            env=self.env, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        self.wait(lambda: all((self.root / '.run' / f'{lp}.sock').exists()
                             for lp in ('LP01', 'LP02')))

    def tearDown(self):
        self.process.terminate()  # orderly supervisor shutdown, NOT a crash test
        _, error = self.process.communicate(timeout=8)
        try:
            self.assertEqual(self.process.returncode, 0, error.decode(errors='replace'))
        finally:
            self.temp.cleanup()

    def wait(self, predicate):
        until = time.monotonic() + 8
        while time.monotonic() < until:
            if predicate():
                return
            if self.process.poll() is not None:
                raise AssertionError('collector exited before expected observation')
            select.select([], [], [], 0.01)
        raise AssertionError('timed out waiting for collector observation')

    def command(self, lp, value='STATUS'):
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as client:
            client.settimeout(3)
            client.connect(str(self.root / '.run' / f'{lp}.sock'))
            client.sendall(value.encode() + b'\n')
            client.shutdown(socket.SHUT_WR)
            response = bytearray()
            while chunk := client.recv(8192):
                response.extend(chunk)
        return json.loads(response)

    def send(self, lp, wire, chunk_size=65536):
        fd = os.open(self.root / '.run' / f'{lp}.fifo', os.O_WRONLY | os.O_NONBLOCK)
        try:
            offset = 0
            while offset < len(wire):
                try:
                    written = os.write(fd, wire[offset:offset + chunk_size])
                    offset += written
                except BlockingIOError:
                    select.select([], [fd], [], 1)
        finally:
            os.close(fd)

    def captured(self, lp, n):
        self.wait(lambda: self.command(lp)['captured'] == n)

    def published(self, lp, n):
        self.wait(lambda: self.command(lp)['published'] == n)

    def reports(self, lp):
        base = self.root / 'reports' / lp
        result = []
        if base.exists():
            for manifest in base.rglob('*.json'):
                entry = json.loads(manifest.read_text())
                entry['_base'] = Path(str(manifest)[:-5])
                result.append(entry)
        return sorted(result, key=lambda item: item['wire_start'])

    def verify(self, report, wire, body, lp):
        p = report['_base']
        self.assertEqual(report['printer'], lp)
        self.assertEqual(p.read_bytes(), wire)  # default requested output = raw
        self.assertEqual(Path(str(p) + '.wire').read_bytes(), wire)
        self.assertEqual(Path(str(p) + '.body').read_bytes(), body)
        self.assertEqual(report['wire_sha256'], hashlib.sha256(wire).hexdigest())
        self.assertEqual(report['body_sha256'], hashlib.sha256(body).hexdigest())
        self.assertEqual(report['wire_bytes'], len(wire))
        self.assertEqual(report['body_bytes'], len(body))
        self.assertEqual(Path(str(p) + '.READY').read_text().strip(), report['transaction'])
        header = Path(str(p) + '.header.txt').read_text()
        trailer = Path(str(p) + '.trailer.txt').read_text()
        self.assertIn(lp, header)
        self.assertIn(report['transaction'], header)
        self.assertIn(report['transaction'], trailer)
        self.assertIsNone(report['application_exit'])

    def test_ordered_cuts_in_one_write_and_split_marker(self):
        first = b' first\x00\xff\n\x0bsecond page\n' + END
        second = b' literal RIP stays text\n ' + b'\x0c' * 6 + b'\n' + END
        self.send('LP01', first + second)
        self.published('LP01', len(first + second))
        entries = self.reports('LP01')
        self.assertEqual(len(entries), 2)
        self.verify(entries[0], first, b'first\x00\xff\n\x0csecond page\n', 'LP01')
        self.verify(entries[1], second, b'literal RIP stays text\n' + b'\x0c' * 6 + b'\n', 'LP01')
        self.assertEqual(entries[0]['wire_end'], entries[1]['wire_start'])
        pending = b' delayed report\n' + END[:5]
        self.send('LP02', pending, chunk_size=1)
        self.captured('LP02', len(pending))
        self.assertEqual(self.command('LP02')['published'], 0)
        self.assertEqual(self.command('LP02')['partial_record_bytes'], 5)
        self.send('LP02', END[5:], chunk_size=1)
        self.published('LP02', len(pending) + 2)
        self.verify(self.reports('LP02')[0], pending + END[5:], b'delayed report\n', 'LP02')

    def test_all_256_values_preserved_in_wire_journal(self):
        wire = b''.join(b' ' + bytes([value]) + b'\n'
                        for value in range(256) if value != 10) + END
        body = b''.join(bytes([value]) + b'\n'
                        for value in range(256) if value != 10)
        self.assertEqual(set(wire), set(range(256)))
        self.send('LP01', wire, chunk_size=1)
        self.published('LP01', len(wire))
        self.verify(self.reports('LP01')[0], wire, body, 'LP01')
        journal = self.root / '.spool' / 'LP01' / 'journal.bin'
        self.assertEqual(journal.read_bytes(), wire)

    def test_concurrent_printer_state_and_pending_record_isolation(self):
        # LP01 remains in the middle of a marker while LP02 completes a report.
        prefix = b' LP01 only\n' + END[:3]
        self.send('LP01', prefix)
        self.captured('LP01', len(prefix))
        wire2 = b''.join(b' LP02 record %03d\n' % i for i in range(120)) + END
        self.send('LP02', wire2, chunk_size=17)
        self.published('LP02', len(wire2))
        self.assertEqual(self.command('LP01')['published'], 0)
        self.send('LP01', END[3:], chunk_size=1)
        self.published('LP01', len(prefix) + len(END[3:]))
        self.verify(self.reports('LP01')[0], prefix + END[3:], b'LP01 only\n', 'LP01')
        # Two writers now progress concurrently through separate FIFO endpoints.
        more = {lp: b''.join(b' ' + lp.encode() + b' concurrent %03d\n' % i
                            for i in range(160)) + END for lp in ('LP01', 'LP02')}
        with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
            list(pool.map(lambda lp: self.send(lp, more[lp], chunk_size=13), more))
        self.published('LP01', len(prefix) + len(END[3:]) + len(more['LP01']))
        self.published('LP02', len(wire2) + len(more['LP02']))
        for lp in ('LP01', 'LP02'):
            reports = self.reports(lp)
            self.assertEqual(len(reports), 2)
            self.assertEqual([r['sequence'] for r in reports], [1, 2])
            combined = b''.join(Path(str(r['_base']) + '.wire').read_bytes() for r in reports)
            self.assertEqual(combined, (self.root / '.spool' / lp / 'journal.bin').read_bytes())
            self.assertIn(lp.encode(), Path(str(reports[1]['_base']) + '.body').read_bytes())

    def test_no_eof_cut_then_explicit_named_rip(self):
        wire = b' operator snapshot\n'
        self.send('LP01', wire)
        self.captured('LP01', len(wire))
        self.assertEqual(self.command('LP01')['published'], 0)  # writer closed, not a report end
        reply = subprocess.check_output([
            BINARY, 'rip', '--root', str(self.root), '--printer', 'LP01',
            'manual-NNNNNN.rpt', 'exceptions'], env=self.env, text=True)
        receipt = json.loads(reply)
        self.assertEqual(receipt['status'], 'PUBLISHED')
        self.assertEqual(receipt['boundary'], 'operator_snapshot')
        output = Path(receipt['path'])
        self.assertEqual(output.name, 'manual-000001.rpt')
        self.assertEqual(output.read_bytes(), wire)
        self.assertEqual(Path(str(output) + '.body').read_bytes(), b'operator snapshot\n')
        self.assertEqual(self.command('LP01', 'RIP')['status'], 'NO_DATA')

if __name__ == '__main__':
    print('ASSUMED / NOT TESTED: filename-collision handling; crash recovery.', flush=True)
    unittest.main(verbosity=2)
