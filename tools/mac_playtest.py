#!/usr/bin/env python3
"""Offline launch checks for the installed Apple Silicon Community app."""
import argparse
import json
import os
from pathlib import Path
import platform
import plistlib
import re
import subprocess
import sys
import tempfile

BUNDLE = 'Super Melee 64 Community.app'
APP_ID = 'dev.supermelee64.community.launcher'
LOG = Path('Logs/latest.log')


def check_log(log, code):
    """Return only fixed strings and counters. Never echo raw log content."""
    end = re.search(r'SMB HOST EMBED COMPLETE pid=\d+ host_frames=(\d+) native_ticks=(\d+)', log)
    # The half-float transfer path skips the host's float pixel scan.
    rendered = bool(re.search(r'SMB HOST NATIVE RENDER frame=\d+ pixels=[1-9]\d*\b|'
                              r'SMB NATIVE RENDER frame=\d+ draws=[1-9]\d* status=0\b', log))
    configured = 'SMB EMBED CONFIG host_owned=1 discovery=off' in log
    frames, ticks = map(int, end.groups()) if end else (0, 0)
    if code:
        status = 'process-error'
    elif not configured:
        status = 'engine-not-ready'
    elif not rendered:
        status = 'no-render-marker'
    elif min(frames, ticks) < 180:
        status = 'incomplete'
    else:
        status = 'pass'
    return dict(status=status, exit_code=code, frames=frames, ticks=ticks, rendered=rendered)


def launch(exe, mode):
    args = [str(exe), '--app-smoke']
    if mode == 'Classic':
        args.append('--classic')
    with tempfile.TemporaryDirectory(prefix='sm64-check-') as folder:
        env = {k:v for k,v in os.environ.items()
               if not k.startswith(('SMB_', 'SM64_', 'MELEE_', 'MELEE3D_', 'DYLD_', 'SDL_'))}
        env['SMB_APP_SMOKE_ROOT'] = str(Path(folder).resolve())
        try:
            run = subprocess.run(args, env=env, cwd=folder, timeout=120,
                                 stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        except subprocess.TimeoutExpired:
            return dict(mode=mode, status='timeout')
        except OSError:
            return dict(mode=mode, status='launch-failed')
        try:
            log = (Path(folder) / LOG).read_text(errors='replace')
        except OSError:
            return dict(mode=mode, status='missing-log', exit_code=run.returncode)
        return dict(mode=mode, **check_log(log, run.returncode))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--app', type=Path, help='Installed Community .app bundle')
    parser.add_argument('--runs', type=int, choices=range(1, 6), default=1,
                        help='Number of launches per mode (default 1)')
    args = parser.parse_args()
    if sys.platform != 'darwin' or platform.machine() != 'arm64':
        parser.error('Run with native Python 3 on an Apple Silicon Mac.')
    app = args.app or next((p / BUNDLE for p in (Path('/Applications'), Path.home()/'Applications')
                            if (p / BUNDLE).is_dir()), None)
    if not app:
        parser.error('Install the Community preview or use --app.')
    root = app.resolve() / 'Contents'
    info = plistlib.loads((root/'Info.plist').read_bytes())
    if info.get('CFBundleIdentifier') != APP_ID or info.get('CFBundleVersion') != '0.7.0b2':
        parser.error('This check targets the installed Community 0.7.0-beta.2 app.')
    results = []
    for _ in range(args.runs):
        for mode in ('Classic', 'Smooth'):
            print('Checking ' + mode + '…', file=sys.stderr, flush=True)
            results.append(launch(root/'MacOS/SuperMelee64', mode))
    version = platform.mac_ver()[0]
    print(json.dumps(dict(release='0.7.0-beta.2', macOS=version, arch='arm64',
                          checks=results), indent=2))
    return 0 if all(r['status']=='pass' for r in results) else 1


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (OSError, ValueError, plistlib.InvalidFileException):
        sys.exit('Could not read the Community app or prepare a temporary profile.')
