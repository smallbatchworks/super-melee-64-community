"""No game data. Exercise both launch paths with synthetic logs."""
import contextlib
import io
import json
import os
from pathlib import Path
import plistlib
import subprocess
import tempfile
import unittest
from unittest import mock

import mac_playtest as check

START = 'SMB EMBED CONFIG host_owned=1 discovery=off\n'
DRAW = 'SMB NATIVE RENDER frame=91 draws=67 status=0 items=0\n'
END = 'SMB HOST EMBED COMPLETE pid=123 host_frames=180 native_ticks=360\n'


class TestReport(unittest.TestCase):
    def test_both_render_paths_and_failures(self):
        for marker in (DRAW, 'SMB HOST NATIVE RENDER frame=1 pixels=875 width=960\n'):
            self.assertEqual(check.check_log(START+marker+END, 0)['status'], 'pass')
        for log in (DRAW+END, START+END, START+DRAW, START+DRAW+END.replace('180','179'),
                    START+DRAW.replace('status=0','status=1')+END,
                    START+DRAW.replace('draws=67','draws=0')+END):
            self.assertNotEqual(check.check_log(log, 0)['status'], 'pass')
        self.assertEqual(check.check_log(START+DRAW+END, 1)['status'], 'process-error')

    def test_timeout(self):
        with mock.patch.object(subprocess, 'run', side_effect=subprocess.TimeoutExpired('fixture',120)):
            self.assertEqual(check.launch('fixture','Classic')['status'], 'timeout')

    def test_repeated_launch_profiles_and_privacy(self):
        profiles = []
        def simulate(args, **kw):
            self.assertEqual(args[1:], ['--app-smoke'] + ([] if len(profiles)%2 else ['--classic']))
            self.assertNotIn('SMB_SAVE_MODE', kw['env'])
            root = Path(kw['env']['SMB_APP_SMOKE_ROOT'])
            self.assertFalse((root/check.LOG).exists())
            profiles.append(root)
            (root/check.LOG).parent.mkdir()
            (root/check.LOG).write_text('private-test-entry 192.0.2.1\n'+START+DRAW+END)
            return subprocess.CompletedProcess(args, 0)

        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root/'Contents').mkdir()
            (root/'Contents/Info.plist').write_bytes(plistlib.dumps({
                'CFBundleIdentifier':check.APP_ID, 'CFBundleVersion':'0.7.0b2'}))
            output = io.StringIO()
            with mock.patch.object(check.sys,'platform','darwin'), \
                 mock.patch.object(check.platform,'machine',return_value='arm64'), \
                 mock.patch.object(check.platform,'mac_ver',return_value=('15.0',(),'')), \
                 mock.patch.object(check.sys,'argv',['tester','--runs','2','--app',folder]), \
                 mock.patch.dict(os.environ,SMB_SAVE_MODE='private-test-entry'), \
                 mock.patch.object(subprocess,'run',side_effect=simulate), \
                 contextlib.redirect_stdout(output):
                self.assertEqual(check.main(),0)
            report = output.getvalue()
            self.assertEqual(len(json.loads(report)['checks']),4)
            self.assertEqual(len(set(profiles)),4)
            for path in profiles:
                self.assertFalse(path.exists())
            for value in ('private-test-entry','192.0.2.1',folder,'pid='):
                self.assertNotIn(value,report)
