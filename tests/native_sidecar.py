#!/usr/bin/env python3
"""Real C sidecar + collector, synthetic regular sources only.
No SIM990 run, accepted-file access, report collision/crash/recovery/replay test.
"""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

CORE = str(Path(sys.argv.pop(1)).resolve())
NATIVE = str(Path(sys.argv.pop(1)).resolve())
sys.argv.insert(1, CORE)
import separation as helper


class NativeSidecar(unittest.TestCase):
    def setUp(self):
        self.collector = helper.Separation(methodName='runTest')
        self.collector.setUp()
        self.addCleanup(self.collector.tearDown)
        self.input_temp = tempfile.TemporaryDirectory(prefix='native-source-')
        self.addCleanup(self.input_temp.cleanup)
        self.source = Path(self.input_temp.name) / 'printer.raw'
        self.source.write_bytes(b'')
        self.process = None
        self.addCleanup(self.stop)

    def start(self, data=b'', start='beginning', quiet=False):
        self.source.write_bytes(data)
        command = [NATIVE, 'run', '--root', str(self.collector.root),
                   '--source', str(self.source), '--from', start]
        if quiet: command.append('--quiet')
        self.process = subprocess.Popen(command, env=self.collector.env,
                                        stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        self.collector.wait(lambda: (self.collector.root/'.run/native-LP01.sock').exists())
        self.captured(len(data))

    def call(self, command, *args, good=True):
        result = subprocess.run([NATIVE, command, '--root', str(self.collector.root), *args],
                                capture_output=True, text=True, timeout=25, env=self.collector.env)
        if good: self.assertEqual(result.returncode, 0, result.stderr+result.stdout)
        return result

    def status(self):
        result = self.call('status', good=False)
        self.assertIn(result.returncode, (0, 1), result.stderr)
        return json.loads(result.stdout)

    def captured(self, end):
        self.collector.wait(lambda: self.status()['native_captured_through'] == end)

    def append(self, data):
        with self.source.open('ab', buffering=0) as stream: stream.write(data)

    def cut(self, *args):
        result = json.loads(self.call('finish', '--quiet', *args).stdout)
        self.assertEqual(result['status'], 'PUBLISHED', result)
        self.assertEqual(result['collector_receipt']['boundary'], 'operator_snapshot')
        self.assertFalse(result['guest_status_changed'])
        self.assertIsNone(result['application_exit'])
        return result

    def stop(self):
        if self.process is not None:
            if self.process.poll() is None:
                self.call('stop')
            out, err = self.process.communicate(timeout=8)
            self.assertIn(self.process.returncode, (0, 1), (out, err))
            self.process = None

    def test_crlf_pages_partial_snapshot_and_exact_native_archive(self):
        native = b'alpha\r\nbeta\r\fpage 2\nlast'
        self.start(native)
        before = self.source.stat()
        state = self.status()
        self.assertEqual(self.collector.command('LP01')['published'], 0)
        receipt = self.cut('native-snapshot.rpt')
        output = Path(receipt['collector_receipt']['path'])
        self.assertEqual(output.name, 'native-snapshot.rpt')
        self.assertEqual(output.read_bytes(), b' alpha\n beta\n\x0bpage 2\n last\n')
        self.assertEqual(Path(str(output)+'.body').read_bytes(), b'alpha\nbeta\n\fpage 2\nlast\n')
        archive = Path(state['archive'])
        self.assertEqual((archive/'native.bin').read_bytes(), native)
        self.assertEqual(receipt['native_prefix_sha256'], hashlib.sha256(native).hexdigest())
        after = self.source.stat()
        self.assertEqual((before.st_ino,before.st_size,before.st_mtime_ns),
                         (after.st_ino,after.st_size,after.st_mtime_ns))
        self.assertEqual(self.source.read_bytes(), native)
        events = [json.loads(line) for line in (archive/'events.jsonl').read_text().splitlines()]
        self.assertEqual(events[-1]['status'], 'PUBLISHED')

    def test_all_native_bytes_and_six_ff_never_cut_automatically(self):
        native = bytes(range(256)) + b'\f'*6 + b'\n'
        self.start(native)
        self.assertEqual(self.collector.command('LP01')['published'], 0)
        state = self.status()
        self.assertEqual(state['pages'], 7)
        self.assertEqual((Path(state['archive'])/'native.bin').read_bytes(), native)
        self.cut()
        self.assertEqual(len(self.collector.reports('LP01')), 1)

    def test_live_append_split_crlf_and_no_eof_boundary(self):
        self.start()
        self.append(b'one\r'); self.captured(4)
        self.assertTrue(self.status()['pending_cr'])
        self.assertEqual(self.collector.command('LP01')['captured'], 0)
        self.append(b'\ntwo'); self.captured(8)
        self.assertEqual(self.collector.command('LP01')['published'], 0)
        receipt = self.cut()
        self.assertEqual(Path(receipt['collector_receipt']['path']+'.body').read_bytes(), b'one\ntwo\n')

    def test_explicit_end_start_skips_old_prefix(self):
        old = b'old\n'
        self.start(old, start='end', quiet=True)
        self.append(b'new\n'); self.captured(8)
        receipt = self.cut()
        self.assertEqual(receipt['native_capture_start'], 4)
        self.assertEqual((Path(receipt['archive'])/'native.bin').read_bytes(), b'new\n')
        self.assertEqual(Path(receipt['collector_receipt']['path']+'.body').read_bytes(), b'new\n')
        self.assertEqual(self.source.read_bytes(), b'old\nnew\n')

    def test_two_operator_cuts_have_ordered_source_ranges(self):
        self.start(b'first\n')
        first = self.cut()
        self.append(b'second\n'); self.captured(13)
        second = self.cut()
        self.assertEqual((first['report_source_start'],first['native_captured_through']), (0,6))
        self.assertEqual((second['report_source_start'],second['native_captured_through']), (6,13))
        self.assertEqual(len(self.collector.reports('LP01')), 2)
        self.assertEqual(json.loads(self.call('finish','--quiet').stdout)['status'], 'NO_DATA')

    def test_source_replacement_is_faulted_not_followed(self):
        self.start(b'keep\n')
        original = self.status()
        self.source.unlink(); self.source.write_bytes(b'replacement\n')
        self.collector.wait(lambda: self.status()['status'] == 'FAULT')
        self.assertEqual(self.status()['fault'], 'SOURCE_IDENTITY_CHANGED_NO_FOLLOW')
        self.assertEqual((Path(original['archive'])/'native.bin').read_bytes(), b'keep\n')
        self.assertEqual(self.source.read_bytes(), b'replacement\n')

    def test_observed_source_shrink_is_faulted_without_replay(self):
        self.start(b'keep\n')
        original = self.status()
        self.source.write_bytes(b'')
        self.collector.wait(lambda: self.status()['status'] == 'FAULT')
        self.assertEqual(self.status()['fault'], 'SOURCE_SIZE_REGRESSED_NO_REPLAY')
        self.assertEqual((Path(original['archive'])/'native.bin').read_bytes(), b'keep\n')

    def test_finish_attestation_required_and_stop_never_seals(self):
        self.start(b'partial')
        rejected = self.call('finish', good=False)
        self.assertNotEqual(rejected.returncode, 0)
        self.assertIn('NORMALIZED_MODE_REQUIRES_QUIET', rejected.stdout)
        state = self.status()
        self.stop()
        self.assertEqual(self.collector.command('LP01')['published'], 0)
        events = [json.loads(line) for line in (Path(state['archive'])/'events.jsonl').read_text().splitlines()]
        self.assertEqual(events[-1]['status'], 'STOPPED')
        self.assertEqual(events[-1]['pending_native_bytes'], 7)

    def test_nonregular_source_is_rejected_without_blocking(self):
        self.source.unlink(); os.mkfifo(self.source)
        result = subprocess.run([NATIVE,'run','--root',str(self.collector.root),'--source',str(self.source),'--from','beginning'],
                                capture_output=True,text=True,timeout=3)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('regular file', result.stderr)


if __name__ == '__main__':
    print('Synthetic regular files only; no guest/native live run, collision/crash/recovery/replay acceptance.', flush=True)
    unittest.main(verbosity=2)
