#!/usr/bin/env python3
"""Direct operator-command checks, separate from the separation harness.

No crash injection, restart-tail fixture, automatic reconciliation or filename-
collision test is included. These are ordinary live-service operator actions.
Direction: Frederico Carlos Wilhelms. Assistance: Academia Co-scientist /
Academia.edu, GPT-6.1 Sol, remote headless Linux.
"""
import hashlib
import json
import os
import subprocess
import unittest

import separation as transport

BINARY = transport.BINARY
END = transport.END


class OperatorControls(unittest.TestCase):
    # Reuse transport/setup helpers without inheriting the separation test cases.
    setUp = transport.Separation.setUp
    tearDown = transport.Separation.tearDown
    wait = transport.Separation.wait
    command = transport.Separation.command
    send = transport.Separation.send
    captured = transport.Separation.captured
    published = transport.Separation.published
    reports = transport.Separation.reports
    verify = transport.Separation.verify

    def cli(self, *args, lp='LP01', expected=0):
        result = subprocess.run([BINARY, *args, '--root', str(self.root), '--printer', lp],
                                env=self.env, capture_output=True, text=True, check=False)
        self.assertEqual(result.returncode, expected, result.stderr + result.stdout)
        return json.loads(result.stdout)

    def test_abort_close_retains_partial_job_holds_lp_and_allows_new_job(self):
        wire = b' completed line\n unfinished'
        self.send('LP01', wire)
        self.captured('LP01', len(wire))
        receipt = self.cli('ABORT', 'CLOSE', 'operator requests a later manual reprint')
        self.assertEqual(receipt['status'], 'ABORTED')
        self.assertEqual(receipt['state'], 'HELD')
        self.assertFalse(receipt['guest_status_changed'])
        state = self.cli('inquire')
        self.assertEqual(state['status'], 'HELD')
        self.assertEqual(state['published'], 0)
        self.assertEqual(state['closed_through'], len(wire))
        self.assertEqual(state['unresolved_wire_bytes'], 0)
        self.assertEqual(state['reports_this_session'], 0)
        self.assertEqual(state['aborts_this_session'], 1)
        job = self.cli('inquire', receipt['job'])
        self.assertTrue(job['ready_present'])
        action = job['manifest']
        self.assertEqual(action['host_state'], 'ABORTED')
        self.assertEqual(action['operator_uid'], os.getuid())
        self.assertEqual(action['wire_sha256'], hashlib.sha256(wire).hexdigest())
        self.assertEqual(action['wire_bytes'], len(wire))
        self.assertFalse(action['derived_prefix_verified_complete'])
        self.assertIsNone(action['application_exit'])
        folder = self.root / '.spool' / 'LP01' / 'actions' / action['job']
        self.assertEqual((folder / 'wire').read_bytes(), wire)
        self.assertEqual((folder / 'body-prefix').read_bytes(), b'completed line\n')
        self.assertEqual((self.root / '.spool' / 'LP01' / 'journal.bin').read_bytes(), wire)
        other = b' Other virtual printer stays independent\n' + END
        self.send('LP02', other)
        self.published('LP02', len(other))
        self.assertEqual(self.command('LP01')['status'], 'HELD')
        self.assertEqual(self.cli('resume')['status'], 'READY')
        new = b' Regenerated report\n' + END
        self.send('LP01', new)
        self.published('LP01', len(wire + new))
        report = self.reports('LP01')[0]
        self.verify(report, new, b'Regenerated report\n', 'LP01')
        self.assertEqual(report['wire_start'], len(wire))
        history = self.cli('list')['jobs']
        self.assertEqual(len(history), 2)
        sealed = self.cli('inquire', 'report-' + report['transaction'])
        self.assertEqual(sealed['manifest']['host_state'], 'SEALED')

    def test_finish_and_complete_are_host_snapshot_aliases(self):
        for operation in ['finish', 'complete']:
            wire = (' ' + operation + ' snapshot\n').encode()
            self.send('LP01', wire)
            expected = sum(item['wire_bytes'] for item in self.reports('LP01')) + len(wire)
            self.captured('LP01', expected)
            receipt = self.cli(operation)
            self.assertEqual(receipt['boundary'], 'operator_snapshot')
            job = self.cli('inquire', 'report-' + receipt['transaction'])
            self.assertEqual(job['manifest']['host_state'], 'SEALED')
            self.assertIsNone(job['manifest']['application_exit'])
        self.assertEqual(len(self.cli('list')['jobs']), 2)

    def test_resume_refuses_queued_output_until_operator_aborts_it(self):
        self.cli('abort', 'close', 'hold before next job')
        wire = b' Old queued output\n'
        self.send('LP01', wire)
        self.wait(lambda: self.command('LP01')['input_pending'])
        reply = self.cli('resume', expected=1)
        self.assertEqual(reply['error'], 'INPUT_NOT_QUIET')
        self.assertEqual(self.command('LP01')['captured'], 0)
        closed = self.cli('abort', 'close', 'close queued output too')
        self.assertEqual(closed['closed_through'], len(wire))
        manifest = self.cli('inquire', closed['job'])['manifest']
        self.assertEqual(manifest['wire_bytes'], len(wire))
        self.assertEqual(manifest['derived_prefix_bytes'], 0)
        self.assertEqual(self.cli('resume')['status'], 'READY')

    def test_history_pagination_and_inquiry_validation(self):
        tokens = {self.cli('abort', 'close', 'empty administrative close')['job'] for _ in range(34)}
        first = self.cli('list')
        self.assertEqual(len(first['jobs']), 32)
        self.assertTrue(first['next'])
        second = self.cli('list', first['next'])
        self.assertEqual(len(second['jobs']), 2)
        self.assertFalse(second['next'])
        found = [item['job'] for item in first['jobs'] + second['jobs']]
        self.assertEqual(found, sorted(tokens))
        self.assertEqual(self.cli('inquire', '../invalid', expected=1)['error'], 'BAD_JOB_TOKEN')
        self.assertEqual(self.cli('list', '../invalid', expected=1)['error'], 'BAD_CURSOR')
        self.assertEqual(self.cli('inquire', 'abort-' + '0' * 32, expected=1)['error'], 'JOB_NOT_FOUND')


if __name__ == '__main__':
    print('Direct live operator controls only; NO collision/crash/reconciliation tests.', flush=True)
    unittest.main(verbosity=2)
