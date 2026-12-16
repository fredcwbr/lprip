#!/usr/bin/env python3
"""Synthetic files/processes/PTY only. No guest/driver or crash/replay tests.
Frederico Carlos Wilhelms; Academia Co-scientist / Academia.edu; GPT-6.1 Sol.
"""
import fcntl
import json
import os
from pathlib import Path
import pty
import select
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import time
import unittest
CORE = str(Path(sys.argv.pop(1)).resolve())
NATIVE = str(Path(sys.argv.pop(1)).resolve())
END = b'\f' * 6 + b'\n'

class ManagedNative(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='mn-')
        self.addCleanup(self.temp.cleanup)
        self.base = Path(self.temp.name)
        self.root = self.base/'r'
        self.source = self.base/'source.raw'
        self.source.write_bytes(b'')
        self.env = {k:v for k,v in os.environ.items() if not k.startswith('LPRIP_')}
        self.env.update(LPRIP_LP01_NATIVE_SOURCE=str(self.source),
                        LPRIP_LP01_NATIVE_FROM='beginning',LPRIP_LP01_NATIVE_MODE='normalized',
                        LPRIP_LP01_FILENAME='native-{printer}-NNNNNN-XXXXXX')
        self.process = None
        self.addCleanup(self.stop)

    def start(self, data=b'', extra=(), ready=True):
        self.source.write_bytes(data)
        self.process = subprocess.Popen([CORE,'serve','--root',str(self.root),
            '--printers','LP01,LP02',*extra], env=self.env,
            stdout=subprocess.PIPE,stderr=subprocess.PIPE)
        if ready:
            self.wait(lambda: (self.root/'.run/LP01.sock').exists())
            self.captured(len(data))

    def stop(self):
        if self.process is not None:
            if self.process.poll() is None: self.process.terminate()
            out,err=self.process.communicate(timeout=15)
            self.assertEqual(self.process.returncode,0,(out,err))
            self.process=None

    def wait(self, fn):
        until=time.monotonic()+12
        while time.monotonic()<until:
            if fn(): return
            if self.process is not None and self.process.poll() is not None:
                raise AssertionError('service exited before observation')
            select.select([],[],[],.01)
        raise AssertionError('managed observation timed out')

    def request(self, command='STATUS', channel='LP01'):
        with socket.socket(socket.AF_UNIX,socket.SOCK_STREAM) as c:
            c.settimeout(25);c.connect(str(self.root/'.run'/f'{channel}.sock'))
            c.sendall(command.encode()+b'\n');c.shutdown(socket.SHUT_WR)
            data=bytearray()
            while part:=c.recv(65536):data.extend(part)
        return json.loads(data)

    def call(self, binary, command, *args, good=True):
        r=subprocess.run([binary,command,'--root',str(self.root),*args],
            env=self.env,capture_output=True,text=True,timeout=30)
        if good:self.assertEqual(r.returncode,0,r.stderr+r.stdout)
        return r

    def captured(self, n):
        self.wait(lambda:self.request()['native']['native_captured_through']==n)

    def append(self, data):
        with self.source.open('ab',buffering=0) as f:f.write(data)

    def cut(self, binary=CORE, *args):
        r=json.loads(self.call(binary,'finish','--quiet',*args).stdout)
        self.assertEqual(r['status'],'PUBLISHED',r)
        self.assertTrue(r['managed']);self.assertFalse(r['guest_status_changed'])
        return r

    def test_env_service_owns_backend_and_flushes_partial_tail(self):
        native=b'one\r\ntail\r'
        self.start(native);state=self.request()
        self.assertEqual(state['input_mode'],'native')
        self.assertTrue(state['native']['managed']);self.assertTrue(state['native']['pending_cr'])
        self.assertTrue((self.root/'.run/collector-LP01.sock').exists())
        self.assertTrue((self.root/'.run/adapter-LP01.sock').exists())
        before=self.source.stat();receipt=self.cut()
        self.assertEqual(Path(receipt['collector_receipt']['path']+'.body').read_bytes(),b'one\ntail\r\n')
        self.assertEqual((Path(receipt['archive'])/'native.bin').read_bytes(),native)
        self.assertEqual(self.source.read_bytes(),native)
        after=self.source.stat();self.assertEqual((before.st_ino,before.st_size,before.st_mtime_ns),(after.st_ino,after.st_size,after.st_mtime_ns))

    def test_unconfirmed_public_cuts_cannot_bypass_adapter(self):
        self.start(b'pending\r')
        for verb in ('RIP','FINISH','COMPLETE','ABORT CLOSE'):
            self.assertEqual(self.request(verb)['error'],'NATIVE_QUIET_CONFIRMATION_REQUIRED')
        self.assertEqual(self.request('FINISH',channel='native-LP01')['status'],'ERROR')
        self.assertNotEqual(self.call(CORE,'finish',good=False).returncode,0)
        state=self.request();self.assertEqual(state['published'],0)
        self.assertEqual(state['native']['pending_native_bytes'],7)
        self.assertTrue(state['native']['pending_cr'])
        self.cut()

    def test_lpnative_cuts_through_public_server_and_empty_cut_is_no_data(self):
        self.start(b'first')
        first=self.cut(NATIVE,'first.lst','reports/LP01/specified')
        self.assertEqual(Path(first['collector_receipt']['path']).name,'first.lst')
        self.append(b'second\n');self.captured(12)
        second=self.cut(CORE)
        self.assertEqual(second['report_source_start'],5)
        manifest=json.loads(Path(second['collector_receipt']['path']+'.json').read_text())
        self.assertEqual(first['collector_receipt']['wire_end'],manifest['wire_start'])
        self.assertEqual(json.loads(self.call(NATIVE,'finish','--quiet').stdout)['status'],'NO_DATA')

    def test_abort_close_holds_capture_then_resume_preserves_new_interval(self):
        old=b'bad tail\r';new=b'new\n';self.start(old)
        aborted=json.loads(self.call(CORE,'ABORT','CLOSE','--quiet','operator test').stdout)
        self.assertEqual(aborted['status'],'ABORTED');self.assertTrue(aborted['held'])
        self.assertEqual(self.request()['status'],'HELD')
        self.append(new)
        # Source is live, but the held adapter must not consume new bytes.
        self.assertEqual(self.request()['native']['native_captured_through'],len(old))
        self.assertNotEqual(self.call(NATIVE,'finish','--quiet',good=False).returncode,0)
        history=json.loads(self.call(CORE,'list').stdout)
        token=history['jobs'][0]['job']
        self.assertTrue(token.startswith('abort-'))
        inquiry=json.loads(self.call(CORE,'inquire',token).stdout)
        self.assertFalse(inquiry['manifest']['guest_status_changed'])
        self.call(NATIVE,'resume');self.captured(len(old+new))
        report=self.cut()
        self.assertEqual(report['report_source_start'],len(old))
        self.assertEqual(Path(report['collector_receipt']['path']+'.body').read_bytes(),new)
        self.assertEqual((Path(report['archive'])/'native.bin').read_bytes(),old+new)

    def test_native_abort_client_and_core_resume_share_state(self):
        self.start(b'')
        r=json.loads(self.call(NATIVE,'abort','--quiet','empty hold').stdout)
        self.assertEqual(r['status'],'ABORTED');self.assertEqual(r['aborts'],1)
        self.call(CORE,'resume');self.append(b'after\n');self.captured(6)
        self.cut()

    def test_native_stop_is_not_independent_service_lifecycle(self):
        self.start(b'pending')
        r=self.call(NATIVE,'stop',good=False)
        self.assertNotEqual(r.returncode,0)
        self.assertIn('MANAGED_BY_LPRIP_SERVE',r.stdout)
        self.assertIsNone(self.process.poll());self.cut()

    def test_shutdown_retains_pending_without_sealing_and_reaps_children(self):
        native=b'pending\r';self.start(native)
        state=self.request()['native'];archive=Path(state['archive'])
        children=[int(x) for x in Path(f'/proc/{self.process.pid}/task/{self.process.pid}/children').read_text().split()]
        self.stop()
        self.assertEqual((archive/'native.bin').read_bytes(),native)
        events=[json.loads(x) for x in (archive/'events.jsonl').read_text().splitlines()]
        self.assertEqual(events[-1]['status'],'STOPPED')
        self.assertEqual(events[-1]['cuts'],0)
        self.assertEqual(events[-1]['pending_native_bytes'],7)
        for pid in children:self.assertFalse(Path(f'/proc/{pid}').exists())
        self.assertFalse((self.root/'.run/LP01.sock').exists())
        self.assertFalse((self.root/'.run/native-LP01.sock').exists())

    def test_native_pages_never_auto_end_and_lp02_remains_independent(self):
        self.start(b'page\f'*6+b'\n')
        self.assertEqual(self.request()['published'],0)
        wire=b' independent\n'+END
        with (self.root/'.run/LP02.fifo').open('wb',buffering=0) as f:f.write(wire)
        self.wait(lambda:self.request(channel='LP02')['published']==len(wire))
        self.assertEqual(self.request()['published'],0);self.cut()

    def test_source_fault_propagates_to_public_status_and_refuses_cut(self):
        self.start(b'keep\n');self.source.unlink();self.source.write_bytes(b'replacement\n')
        self.wait(lambda:self.request()['status']=='FAULT')
        result=self.call(CORE,'finish','--quiet',good=False)
        self.assertNotEqual(result.returncode,0)
        self.assertEqual(self.request()['published'],0)

    def test_cli_override_end_start_requires_explicit_quiet(self):
        self.start(b'old\n',extra=('--native-from','end','--quiet'))
        self.assertEqual(self.request()['captured'],0)
        self.append(b'new\n');self.captured(8)
        r=self.cut();self.assertEqual(r['native_capture_start'],4)
        self.assertEqual(Path(r['collector_receipt']['path']+'.body').read_bytes(),b'new\n')

    def test_missing_start_policy_fails_without_reading_source(self):
        self.env.pop('LPRIP_LP01_NATIVE_FROM')
        self.start(b'untouched',ready=False)
        _,err=self.process.communicate(timeout=4)
        self.assertEqual(self.process.returncode,2,err)
        self.assertEqual(self.source.read_bytes(),b'untouched');self.process=None

    def test_prebuild_refuses_live_service_without_stopping_it(self):
        self.start(b'keep pending')
        script=Path(__file__).resolve().parent.parent/'deployment/assert_stopped.py'
        p=subprocess.run([sys.executable,str(script),str(self.root)],capture_output=True,text=True,timeout=3)
        self.assertNotEqual(p.returncode,0);self.assertIn('BUILD REFUSED',p.stderr)
        self.assertIsNone(self.process.poll());self.assertEqual(self.source.read_bytes(),b'keep pending')

    def test_prebuild_read_only_empty_root_and_native_owner_lock(self):
        script=Path(__file__).resolve().parent.parent/'deployment/assert_stopped.py'
        before=list(self.base.iterdir())
        r=subprocess.run([sys.executable,str(script),str(self.root)],capture_output=True,timeout=3)
        self.assertEqual(r.returncode,0);self.assertEqual(list(self.base.iterdir()),before)
        owner=self.root/'.native/LP01/owner.lock';owner.parent.mkdir(parents=True)
        fd=os.open(owner,os.O_RDWR|os.O_CREAT,0o600)
        try:
            fcntl.flock(fd,fcntl.LOCK_EX|fcntl.LOCK_NB)
            r=subprocess.run([sys.executable,str(script),str(self.root)],capture_output=True,text=True,timeout=3)
            self.assertNotEqual(r.returncode,0);self.assertIn('still owns',r.stderr)
        finally:os.close(fd)

    def test_invalid_native_start_policies_fail_closed(self):
        for args in [('--native-from','bad'),('--native-from','end'),('--native-source','relative'),('--printers','LP02')]:
            with self.subTest(args=args):
                self.start(b'not read',extra=args,ready=False)
                _,err=self.process.communicate(timeout=4)
                self.assertEqual(self.process.returncode,2,err)
                self.assertEqual(self.source.read_bytes(),b'not read');self.process=None

    def open_tui(self):
        master,slave=pty.openpty()
        fcntl.ioctl(slave,0x5414,struct.pack('HHHH',36,120,0,0))
        env=dict(self.env,TERM='xterm')
        p=subprocess.Popen([CORE,'tui','--root',str(self.root),'--printers','LP01,LP02'],
            env=env,stdin=slave,stdout=slave,stderr=slave)
        os.close(slave)
        def cleanup():
            if p.poll() is None:p.terminate()
            p.wait(timeout=5);os.close(master)
        self.addCleanup(cleanup)
        return p,master

    def screen(self, fd, needle):
        result=bytearray();until=time.monotonic()+8
        while time.monotonic()<until:
            if select.select([fd],[],[],.1)[0]:
                result.extend(os.read(fd,65536))
                if needle in result:return bytes(result)
        self.fail('TUI prompt not found: '+repr(needle)+' in '+repr(bytes(result)[-1000:]))

    def test_ncurses_finish_confirmation_cancel_and_success(self):
        self.start(b'tui tail\r');p,fd=self.open_tui()
        self.screen(fd,b'Native:');os.write(fd,b'r')
        self.screen(fd,b'Type QUIET:');os.write(fd,b'NO\n')
        self.screen(fd,b'canceled');self.assertEqual(self.request()['published'],0)
        os.write(fd,b'r');self.screen(fd,b'Type QUIET:');os.write(fd,b'QUIET\n')
        self.wait(lambda:self.request()['native']['cuts']==1)
        os.write(fd,b'q');self.assertEqual(p.wait(timeout=5),0)

    def test_ncurses_named_finish_and_abort_resume(self):
        self.start(b'named tail');p,fd=self.open_tui();self.screen(fd,b'Native:')
        os.write(fd,b'n');self.screen(fd,b'Filename/template')
        os.write(fd,b'from-tui.lst\n');self.screen(fd,b'Relative directory')
        os.write(fd,b'reports/LP01/tui\n');self.screen(fd,b'Type QUIET:')
        os.write(fd,b'QUIET\n');self.wait(lambda:self.request()['native']['cuts']==1)
        self.assertTrue((self.root/'reports/LP01/tui/from-tui.lst').exists())
        self.append(b'bad tail');self.captured(18)
        os.write(fd,b'a');self.screen(fd,b'Type ABORT CLOSE')
        os.write(fd,b'ABORT CLOSE\n');self.screen(fd,b'Reason:')
        os.write(fd,b'TUI test\n');self.screen(fd,b'Type QUIET:')
        os.write(fd,b'QUIET\n');self.wait(lambda:self.request()['status']=='HELD')
        os.write(fd,b'u');self.wait(lambda:self.request()['status']=='READY')
        os.write(fd,b'q');self.assertEqual(p.wait(timeout=5),0)

if __name__=='__main__':
    print('Managed host service: synthetic native files, real C processes and ncurses PTY; no guest/driver/crash/replay acceptance.',flush=True)
    unittest.main(verbosity=2)
