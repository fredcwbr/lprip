#!/usr/bin/env python3
"""Passive plain LP01 + operator commands. Synthetic files, real C/PTY only.
No native-driver/guest, crash, replay or consistency acceptance.
Frederico Carlos Wilhelms; Academia Co-scientist / Academia.edu; GPT-6.1 Sol.
"""
import json
import os
from pathlib import Path
import pty
import fcntl
import struct
import subprocess
import sys
import threading
import unittest
import managed_native as host  # consumes the two executable arguments
CORE,NATIVE=host.CORE,host.NATIVE

class PlainNative(unittest.TestCase):
    def setUp(self):
        self.h=host.ManagedNative('runTest');self.h.setUp()
        self.h.env.pop('LPRIP_LP01_NATIVE_MODE')
        self.addCleanup(lambda:self.assertTrue(self.h.doCleanups()))
    def finish(self,binary=CORE,*args):
        r=json.loads(self.h.call(binary,'finish',*args).stdout)
        self.assertEqual(r['status'],'PUBLISHED',r)
        self.assertEqual(r['native_mode'],'plain');self.assertFalse(r['controls_interpreted'])
        return r
    def wire(self,r):return Path(r['collector_receipt']['path']).read_bytes()
    def test_only_column1_is_added_no_native_control_normalization(self):
        native=b'A\r\n\vV\n\fF\n mid\finside\vhere\n\n'
        self.h.start(native);before=self.h.request()['native']
        self.assertEqual(before['folded_cr'],0);self.assertEqual(before['pages'],0)
        self.assertFalse(before['pending_cr']);self.assertFalse(before['pending_page'])
        self.assertEqual(self.h.request()['published'],0)
        r=self.finish()
        self.assertEqual(self.wire(r),b' A\r\n\vV\n\fF\n  mid\finside\vhere\n \n')
        self.assertEqual((Path(r['archive'])/'native.bin').read_bytes(),native)
        self.assertEqual(self.h.source.read_bytes(),native)
    def test_six_ff_is_never_automatic_report_end(self):
        native=b'\f'*6+b'\n';self.h.start(native)
        self.assertEqual(self.h.request()['published'],0)
        self.assertEqual(self.h.request()['reports_this_session'],0)
        r=self.finish(NATIVE);self.assertEqual(self.wire(r),native)
        manifest=json.loads(Path(r['collector_receipt']['path']+'.json').read_text())
        self.assertEqual(manifest['wire_protocol'],'native-plain/1')
        self.assertEqual(manifest['boundary'],'operator_snapshot')
    def test_eof_keeps_partial_line_until_operator_cut(self):
        self.h.start(b'tail\r\f')
        s=self.h.request();self.assertEqual(s['captured'],0)
        self.assertEqual(s['native']['pending_native_bytes'],6)
        r=self.finish();self.assertEqual(self.wire(r),b' tail\r\f\n')
        self.assertEqual(r['inserted_lf'],1)
        self.assertEqual(json.loads(self.h.call(NATIVE,'finish').stdout)['status'],'NO_DATA')
    def test_plain_abort_and_resume_keep_consumer_mode(self):
        self.h.start(b'bad\r')
        r=json.loads(self.h.call(NATIVE,'abort','operator reason').stdout)
        self.assertEqual(r['status'],'ABORTED');self.assertTrue(r['held'])
        self.h.append(b'\f'*6+b'\n');self.h.call(CORE,'resume');self.h.captured(11)
        self.assertEqual(self.h.request()['reports_this_session'],0)
        self.assertEqual(self.wire(self.finish()),b'\f'*6+b'\n')
    def test_native_serve_alias_start_at_end_is_explicit_without_quiet_gate(self):
        self.h.source.write_bytes(b'old\n')
        self.h.process=subprocess.Popen([NATIVE,'serve','--root',str(self.h.root),
            '--source',str(self.h.source),'--from','end'],env=self.h.env,
            stdout=subprocess.PIPE,stderr=subprocess.PIPE)
        self.h.wait(lambda:(self.h.root/'.run/LP01.sock').exists())
        self.h.captured(4);self.assertEqual(self.h.request()['captured'],0)
        self.h.append(b'new\n');self.h.captured(8)
        r=self.finish(NATIVE);self.assertEqual(r['native_capture_start'],4)
        self.assertEqual(self.wire(r),b' new\n')
    def test_native_serve_without_source_fails_before_starting_service(self):
        env=dict(self.h.env);env.pop('LPRIP_LP01_NATIVE_SOURCE')
        r=subprocess.run([NATIVE,'serve','--root',str(self.h.root),'--from','end'],
                         env=env,capture_output=True,text=True,timeout=3)
        self.assertEqual(r.returncode,2);self.assertIn('requires --source',r.stderr)
        self.assertFalse((self.h.root/'.run').exists())
    def test_live_growing_source_does_not_require_quiet_for_manual_cut(self):
        self.h.start(b'seed\n');stop=threading.Event()
        def writer():
            while not stop.wait(.001):self.h.append(b'growing\n')
        thread=threading.Thread(target=writer);thread.start()
        try:self.finish()
        finally:stop.set();thread.join(timeout=3)
        self.assertEqual(self.h.request()['native']['cuts'],1)
    def open_tui(self):
        master,slave=pty.openpty();fcntl.ioctl(slave,0x5414,struct.pack('HHHH',36,120,0,0))
        p=subprocess.Popen([NATIVE,'tui','--root',str(self.h.root)],
            env=dict(self.h.env,TERM='xterm'),stdin=slave,stdout=slave,stderr=slave)
        os.close(slave)
        def cleanup():
            if p.poll() is None:p.terminate()
            p.wait(timeout=5);os.close(master)
        self.addCleanup(cleanup);return p,master
    def test_native_tui_r_is_manual_cut_without_quiet_dialog(self):
        self.h.start(b'TUI\r\f');p,fd=self.open_tui()
        self.h.screen(fd,b'Plain/operator cuts:');os.write(fd,b'r')
        self.h.wait(lambda:self.h.request()['native']['cuts']==1)
        item=self.h.request('LIST')['jobs'][0]
        self.assertRegex(item['timestamp'],r'^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\dZ$')
        grouped=self.h.request('HISTORY')
        self.assertEqual(grouped['jobs'][0]['timestamp'],item['timestamp'])
        self.assertEqual((grouped['date_order'],grouped['time_order']),('desc','desc'))
        os.write(fd,b'h');self.h.screen(fd,item['timestamp'].encode())
        os.write(fd,b'q');self.h.screen(fd,b'Plain/operator cuts:')
        os.write(fd,b'q');self.assertEqual(p.wait(timeout=5),0)
    def test_native_tui_named_cut_without_quiet_dialog(self):
        self.h.start(b'named');p,fd=self.open_tui();self.h.screen(fd,b'Plain/operator cuts:')
        os.write(fd,b'n');self.h.screen(fd,b'Filename/template')
        os.write(fd,b'plain-tui.lst\n');self.h.screen(fd,b'Relative directory')
        os.write(fd,b'reports/LP01/plain-tui\n')
        self.h.wait(lambda:self.h.request()['native']['cuts']==1)
        self.assertTrue((self.h.root/'reports/LP01/plain-tui/plain-tui.lst').exists())
        os.write(fd,b'q');self.assertEqual(p.wait(timeout=5),0)
    def test_plain_mode_does_not_change_independent_v1_lp02(self):
        self.h.start(b'\f'*6+b'\n')
        wire=b' independent\n'+host.END
        with (self.h.root/'.run/LP02.fifo').open('wb',buffering=0) as f:f.write(wire)
        self.h.wait(lambda:self.h.request(channel='LP02')['published']==len(wire))
        self.assertEqual(self.h.request()['published'],0)

if __name__=='__main__':
    print('Plain LP01 checkpoint: passive framing, manual cuts incl TUI; deliberately no recovery/consistency/driver acceptance.',flush=True)
    unittest.main(verbosity=2)
