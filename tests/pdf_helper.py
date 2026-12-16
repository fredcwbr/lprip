#!/usr/bin/env python3
"""Converter shell orchestration with fake filter/renderer/viewer, not visual/PDF
validation. No guest execution or collector collision/crash/recovery tests.
Frederico Carlos Wilhelms; Academia Co-scientist / Academia.edu; GPT-6.1 Sol.
"""
import os
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
SCRIPT=str(Path(sys.argv.pop(1)).resolve())
class PDFHelper(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory(prefix='cv-');self.addCleanup(self.temp.cleanup)
        self.root=Path(self.temp.name);self.tools=self.root/'tools';self.tools.mkdir()
        self.env={k:v for k,v in os.environ.items() if k not in ['EVC','FI','F','DT','BASEDIR','REPORTS_ROOT','TOOLS','LPRIP_ROOT']}
        self.env.update(TOOLS=str(self.tools),REPORTS_ROOT=str(self.root/'reports'),DT='20261215')
        self.report=self.root/'reports/LP01/clone-test/20261215/sample.lst'
        self.report.parent.mkdir(parents=True)
        Path(str(self.report)+'.wire').write_bytes(b' synthetic\n')
        Path(str(self.report)+'.READY').write_text('test-only\n')
        self.tool('sim990_1403_filter','#!/bin/bash\ncat\n')
        self.tool('prt1403', '''#!/bin/bash
set -eu
[[ $1 == -e && $2 == --report-trailers && $3 == -i && $4 == sample.lst && $5 == -o ]]
printf '%%PDF-stub\\n' > "$6"
cat "${@: -1}" >> "$6"
''')
        self.tool('evince','#!/bin/bash\nprintf "%s" "$1" > "$VIEW_LOG"\n')
        self.env.update(PATH=str(self.tools)+':'+os.environ['PATH'],VIEW_LOG=str(self.root/'viewer.log'))
    def tool(self,name,text):
        p=self.tools/name;p.write_text(text);p.chmod(0o700)
    def call(self,*args,good=True):
        p=subprocess.run(['bash',SCRIPT,*args],env=self.env,capture_output=True,text=True,timeout=5)
        if good:self.assertEqual(p.returncode,0,p.stderr+p.stdout)
        return p
    @property
    def pdf(self):return self.report.with_suffix('.pdf')
    def test_no_argument_has_english_usage_and_failure(self):
        p=self.call(good=False);self.assertEqual(p.returncode,2);self.assertIn('Usage:',p.stderr)
        self.assertFalse(self.pdf.exists())
    def test_basename_date_path_and_correct_output_extension(self):
        self.call('sample.lst');self.assertTrue(self.pdf.read_bytes().startswith(b'%PDF-stub'))
        self.assertFalse(Path(str(self.report)+'.pdf').exists())
        self.assertEqual(Path(str(self.report)+'.1403.txt').read_bytes(),b' synthetic\n')
        self.assertFalse(list(self.report.parent.glob('.cvtpdf.*')))
    def test_absolute_wire_path_with_spaces(self):
        folder=self.root/'space in directory';folder.mkdir()
        self.report=folder/'sample.lst'
        Path(str(self.report)+'.wire').write_bytes(b' saved\n')
        Path(str(self.report)+'.READY').write_text('test\n')
        self.call(str(self.report)+'.wire');self.assertTrue(self.pdf.exists())
    def test_fi_and_legacy_f_environment_fallback(self):
        self.env['FI']='sample.lst';self.env['F']='wrong.lst'
        self.call();self.assertTrue(self.pdf.exists())
    def test_legacy_f_alone_is_accepted(self):
        self.env['F']='sample.lst';self.call();self.assertTrue(self.pdf.exists())
    def test_existing_pdf_is_not_overwritten_or_filter_created(self):
        self.pdf.write_bytes(b'keep')
        p=self.call('sample.lst',good=False);self.assertNotEqual(p.returncode,0)
        self.assertEqual(self.pdf.read_bytes(),b'keep')
        self.assertFalse(Path(str(self.report)+'.1403.txt').exists())
    def test_unsealed_input_is_refused(self):
        Path(str(self.report)+'.READY').unlink()
        self.assertNotEqual(self.call('sample.lst',good=False).returncode,0)
        self.assertFalse(self.pdf.exists())
    def test_failed_filter_does_not_publish_outputs(self):
        self.tool('sim990_1403_filter','#!/bin/bash\nprintf partial\nexit 9\n')
        self.assertNotEqual(self.call('sample.lst',good=False).returncode,0)
        self.assertFalse(self.pdf.exists());self.assertFalse(Path(str(self.report)+'.1403.txt').exists())
        self.assertFalse(list(self.report.parent.glob('.cvtpdf.*')))
    def test_evc_viewer_uses_actual_pdf_not_lst_pdf(self):
        self.env['EVC']='1';self.call('sample.lst')
        self.assertEqual((self.root/'viewer.log').read_text(),str(self.pdf))
    def test_evc_zero_disables_viewer(self):
        self.env['EVC']='0';self.call('sample.lst')
        self.assertFalse((self.root/'viewer.log').exists())
    def test_plain_manifest_selects_consumer_flag(self):
        Path(str(self.report)+'.json').write_text(json.dumps({'wire_protocol':'native-plain/1'}))
        self.tool('sim990_1403_filter','#!/bin/bash\n[[ $1 == --native-plain ]] || exit 12\ncat\n')
        self.call('sample.lst');self.assertTrue(self.pdf.exists())
    def test_explicit_plain_flag_for_saved_wire(self):
        self.tool('sim990_1403_filter','#!/bin/bash\n[[ $1 == --native-plain ]] || exit 12\ncat\n')
        self.call('--native-plain','sample.lst');self.assertTrue(self.pdf.exists())
    def test_unknown_protocol_is_refused_before_outputs(self):
        Path(str(self.report)+'.json').write_text(json.dumps({'wire_protocol':'unknown'}))
        self.assertNotEqual(self.call('sample.lst',good=False).returncode,0)
        self.assertFalse(self.pdf.exists())
    def test_date_and_boolean_validation(self):
        self.env['DT']='bad-date';self.assertNotEqual(self.call('sample.lst',good=False).returncode,0)
        self.env['EVC']='anything';self.assertNotEqual(self.call('sample.lst',good=False).returncode,0)
if __name__=='__main__':unittest.main(verbosity=2)
