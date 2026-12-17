#!/usr/bin/env python3
"""Grouped UTC History using synthetic saved metadata and real C/ncurses.
No guest, crash/replay, collision or recovery acceptance.
Frederico Carlos Wilhelms; Academia Co-scientist / Academia.edu; GPT-6.1 Sol.
"""
import fcntl
import hashlib
import json
import os
from pathlib import Path
import pty
import select
import struct
import subprocess
import time
import unittest
import operator_controls as controls  # consumes CORE executable argument
CORE=controls.BINARY

class GroupedHistory(unittest.TestCase):
    def setUp(self):
        self.h=controls.OperatorControls('runTest');self.h.setUp()
        self.addCleanup(self.h.tearDown)
        self.saved={};self.expected={};self.serial=0
    def job(self,stamp,kind='report',lp='LP01',start=False):
        self.serial+=1;ident=hashlib.sha256(str(self.serial).encode()).hexdigest()[:32];token=f'{kind}-{ident}'
        folder=self.h.root/'.spool'/lp/('actions' if kind=='abort' else 'transactions')/ident
        folder.mkdir(parents=True)
        metadata={} if stamp=='unknown' else {('host_closed' if kind=='abort' else 'host_start' if start else 'host_seal'):stamp}
        path=folder/('action.json' if kind=='abort' else 'manifest.json')
        path.write_text(json.dumps(metadata));os.utime(path,(1,1))
        ready=folder/'READY';ready.write_text('fixture\n')
        self.saved[path]=path.read_bytes();self.saved[ready]=ready.read_bytes()
        if lp=='LP01':self.expected[token]=stamp
        return token
    def sample(self,count=75):
        for i in range(count):
            self.job(f'2026-12-{15+i%5:02d}T{(i*7)%24:02d}:{(i*13)%60:02d}:00Z',
                     'abort' if i%3==0 else 'report',start=i%3==1)
        for kind in ('abort','report'):self.job('2026-12-17T12:00:00Z',kind)
        for _ in range(3):self.job('unknown')
    def model(self,dates,times):
        def key(token):
            stamp=self.expected[token]
            if stamp=='unknown':return (1,0,0,token)
            day=int(stamp[:10].replace('-',''));clock=int(stamp[11:19].replace(':',''))
            return (0,-day if dates=='desc' else day,-clock if times=='desc' else clock,token)
        return sorted(self.expected,key=key)
    def page(self,dates='desc',times='desc',cursor=''):
        args=['history','--date-order',dates,'--time-order',times]
        if cursor:args.append(cursor)
        return self.h.cli(*args)
    def all_pages(self,dates='desc',times='desc'):
        result=[];cursor='';seen=set();pages=0
        while True:
            page=self.page(dates,times,cursor);pages+=1
            self.assertEqual(page['status'],'HISTORY')
            self.assertEqual((page['date_order'],page['time_order']),(dates,times))
            self.assertLessEqual(len(page['jobs']),32)
            result.extend(page['jobs']);cursor=page['next']
            if not cursor:break
            self.assertNotIn(cursor,seen);seen.add(cursor)
            self.assertLess(pages,10)
        return result,pages
    def assert_saved_unchanged(self):
        for path,data in self.saved.items():self.assertEqual(path.read_bytes(),data)
    def test_all_four_orders_across_pages_unknown_last_and_stable_ties(self):
        self.sample()
        for dates in ('desc','asc'):
            for times in ('desc','asc'):
                with self.subTest(dates=dates,times=times):
                    rows,pages=self.all_pages(dates,times)
                    self.assertEqual(pages,3)
                    self.assertEqual([r['job'] for r in rows],self.model(dates,times))
                    self.assertEqual(len({r['job'] for r in rows}),len(self.expected))
                    self.assertTrue(all(r['date']=='unknown' for r in rows[-3:]))
                    for row in rows:
                        stamp=self.expected[row['job']]
                        self.assertEqual(row['timestamp'],stamp)
                        self.assertEqual(row['date'],stamp[:10] if stamp!='unknown' else 'unknown')
        self.assert_saved_unchanged()
    def test_default_desc_desc_and_legacy_list_cursors_unchanged(self):
        self.sample(35)
        default=self.h.cli('history')
        self.assertEqual([r['job'] for r in default['jobs']],self.model('desc','desc')[:32])
        found=[];cursor=''
        while True:
            page=self.h.cli('list',*([cursor] if cursor else []))
            self.assertEqual(page['ordering'],'job_token')
            found.extend(row['job'] for row in page['jobs']);cursor=page['next']
            if not cursor:break
        self.assertEqual(found,sorted(self.expected))
    def test_cursor_binds_both_orders_and_rejects_malformed_values(self):
        self.sample(40);cursor=self.page()['next'];self.assertTrue(cursor)
        for dates,times,value in [('asc','desc',cursor),('desc','asc',cursor),
                                  ('desc','desc','../bad'),('desc','desc',cursor[:8]+'X'+cursor[9:]),
                                  ('desc','desc',cursor[:29]+'report-../bad')]:
            r=self.h.cli('history','--date-order',dates,'--time-order',times,value,expected=1)
            self.assertEqual(r['error'],'BAD_HISTORY_CURSOR')
        for raw in ('HISTORY\twrong\tDESC\t','HISTORY\tDESC','HISTORY\tDESC\tDESC\t\t'):
            self.assertEqual(self.h.command('LP01',raw)['error'],'BAD_HISTORY_ORDER_OR_REQUEST')
        for args in [('history','--date-order','wrong'),('status','--time-order','asc')]:
            r=subprocess.run([CORE,*args,'--root',str(self.h.root)],env=self.h.env,capture_output=True,text=True)
            self.assertEqual(r.returncode,2)
    def test_empty_unknown_only_and_printer_isolation(self):
        self.assertEqual(self.h.cli('history')['jobs'],[])
        token=self.job('unknown','abort')
        other=self.job('2030-01-01T00:00:00Z',lp='LP02')
        self.assertEqual(self.h.cli('history')['jobs'][0]['job'],token)
        self.assertEqual(self.h.cli('history',lp='LP02')['jobs'][0]['job'],other)
        self.assertFalse(self.h.cli('history')['next'])
        for _ in range(35):self.job('unknown')
        for dates in ('desc','asc'):
            for times in ('desc','asc'):
                rows,pages=self.all_pages(dates,times)
                self.assertEqual(pages,2)
                self.assertEqual([row['job'] for row in rows],sorted(self.expected))
        self.assert_saved_unchanged()
    def open_tui(self,rows=48):
        master,slave=pty.openpty();fcntl.ioctl(slave,0x5414,struct.pack('HHHH',rows,120,0,0))
        p=subprocess.Popen([CORE,'tui','--root',str(self.h.root),'--printers','LP01'],
            env=dict(self.h.env,TERM='xterm'),stdin=slave,stdout=slave,stderr=slave)
        os.close(slave)
        def close():
            if p.poll() is None:p.terminate()
            p.wait(timeout=5);os.close(master)
        self.addCleanup(close);return p,master
    def screen(self,fd,needle):
        data=bytearray();until=time.monotonic()+8
        while time.monotonic()<until:
            if select.select([fd],[],[],.05)[0]:
                data.extend(os.read(fd,65536))
                if needle in data:return bytes(data)
        self.fail('screen missing '+repr(needle)+' in '+repr(bytes(data)[-1800:]))
    def history_frame(self,fd,key,dates,times):
        tokens=self.model(dates,times);os.write(fd,key)
        frame=self.screen(fd,tokens[-1].encode())
        self.assertIn(f'dates {dates.upper()} | within {times.upper()}'.encode(),frame)
        positions=[frame.find(token.encode()) for token in tokens]
        self.assertTrue(all(p>=0 for p in positions),frame)
        self.assertEqual(positions,sorted(positions))
        self.assertIn(b'=== Unknown date ===',frame)
        return frame
    def test_ncurses_independent_toggles_and_session_preferences(self):
        for day in (16,17):
            for hour in (9,18):self.job(f'2026-12-{day:02d}T{hour:02d}:00:00Z')
        self.job('unknown','abort')
        p,fd=self.open_tui();self.screen(fd,b'h history')
        frame=self.history_frame(fd,b'h','desc','desc')
        self.assertLess(frame.find(b'=== 2026-12-17 UTC ==='),frame.find(b'=== 2026-12-16 UTC ==='))
        self.history_frame(fd,b'd','asc','desc')
        self.history_frame(fd,b't','asc','asc')
        self.history_frame(fd,b'd','desc','asc')
        os.write(fd,b'q');self.screen(fd,b'h history')
        self.history_frame(fd,b'h','desc','asc')
        self.history_frame(fd,b'r','desc','asc')
        os.write(fd,b'q');self.screen(fd,b'h history')
        os.write(fd,b'q');self.assertEqual(p.wait(timeout=5),0)
        self.assert_saved_unchanged()
        self.assertEqual(self.h.command('LP01')['captured'],0)
    def test_ncurses_page_navigation_and_sort_change_reset(self):
        for i in range(40):self.job(f'2026-12-17T12:{i:02d}:00Z')
        ordered=self.model('desc','desc');p,fd=self.open_tui();self.screen(fd,b'h history')
        os.write(fd,b'h');frame=self.screen(fd,ordered[31].encode())
        self.assertIn(b'Page 1; more available',frame)
        os.write(fd,b'n');frame=self.screen(fd,ordered[-1].encode())
        self.assertIn(b'Page 2; last page',frame)
        os.write(fd,b't');ascending=self.model('desc','asc')
        frame=self.screen(fd,ascending[31].encode())
        self.assertIn(b'Page 1; more available',frame)
        self.assertIn(b'within ASC',frame)
        os.write(fd,b'n');self.screen(fd,ascending[-1].encode())
        os.write(fd,b'b');frame=self.screen(fd,ascending[31].encode())
        self.assertIn(b'Page 1; more available',frame)
        os.write(fd,b'q');self.screen(fd,b'h history')
        os.write(fd,b'q');self.assertEqual(p.wait(timeout=5),0)
        self.assert_saved_unchanged()

if __name__=='__main__':
    print('Grouped History: synthetic metadata, bounded paging, read-only archives and real ncurses; no crash/collision/replay tests.',flush=True)
    unittest.main(verbosity=2)
