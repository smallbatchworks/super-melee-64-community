"""Build from verified Beta 9 source and player-supplied game files on Windows."""

import argparse
import hashlib
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from urllib.request import urlopen
import zipfile


VERSION = '0.8.0-beta.2'
ROOT = Path(__file__).resolve().parent
LAB = Path('outputs/sm64-melee-lab')
MANIFEST = 'PUBLIC-SOURCE-MANIFEST.json'
BETA9_SOURCE = (
    'https://github.com/memelees/super-melee-64/releases/download/v0.6.0-beta.9/'
    'SuperMelee64-0.6.0-beta.9-developer-source.zip'
)
BETA9_SHA256 = 'ba601c9d4c5724636f0d63b9906ef37fabccd5f61813be14684fd0dbbe918c3e'


def sha(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def prepare_package(package, scratch):
    kit = package / 'SourceKit'
    print('Downloading and verifying the official Beta 9 source…', flush=True)
    with urlopen(BETA9_SOURCE, timeout=60) as response:
        upstream = response.read(4 * 1024 * 1024)
    if hashlib.sha256(upstream).hexdigest() != BETA9_SHA256:
        raise ValueError('The official Beta 9 source download did not match its published checksum.')
    with zipfile.ZipFile(io.BytesIO(upstream)) as archive:
        archive.extractall(kit)
    sys.dont_write_bytecode = True
    sys.path.insert(0, str(kit / LAB / 'release'))
    from windows_dependencies import PACKAGES, fetch, unpack
    from windows_setup import source_files, verify_tools

    source_files(kit)
    tools = verify_tools(package)
    print('Preparing a private Git tool to apply the patch…', flush=True)
    archive = fetch(PACKAGES['git'], scratch / 'downloads')
    git = unpack('git', archive, scratch / 'tools', tools / '7zz.exe') / PACKAGES['git']['sentinel']
    patch = ROOT / 'community.patch'
    subprocess.run([git, '-c', 'core.autocrlf=false', 'apply', '--unidiff-zero', '--check', patch], cwd=kit, check=True)
    subprocess.run([git, '-c', 'core.autocrlf=false', 'apply', '--unidiff-zero', patch], cwd=kit, check=True)
    # Keep artwork out of the text patch. Both desktop kits use these inputs.
    art_folder = ROOT / 'branding' if (ROOT / 'branding').is_dir() else ROOT.parent / LAB / 'branding'
    artwork = json.loads((ROOT / 'branding.json').read_text(encoding='utf-8'))
    required = {'Super Melee 64 Rendered.png', 'title-sonic.png', 'title-charizard.png',
                'royale-arenas.png', 'royale-previews.png'}
    if set(artwork) != required:
        raise ValueError('The branding package is incomplete.')
    for name in sorted(required):
        image = (art_folder / name).read_bytes()
        if hashlib.sha256(image).hexdigest() != artwork[name]:
            raise ValueError('Damaged menu artwork: ' + name)
        (kit / LAB / 'branding' / name).write_bytes(image)
    if f"VERSION='{VERSION}'" not in (kit / LAB / 'native/package_release.py').read_text(encoding='utf-8'):
        raise ValueError('The patch does not match this installer version.')
    manifest = json.loads((kit / MANIFEST).read_text(encoding='utf-8'))
    manifest['files'] = {
        path.relative_to(kit).as_posix(): sha(path)
        for path in sorted(kit.rglob('*'))
        if path.is_file() and path != kit / MANIFEST
    }
    (kit / MANIFEST).write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
    source_files(kit)
    return kit


def make_shortcut(launcher):
    script = r'''
$shell = New-Object -ComObject WScript.Shell
$path = Join-Path ([Environment]::GetFolderPath('Programs')) 'Super Melee 64 Community.lnk'
$shortcut = $shell.CreateShortcut($path)
$shortcut.TargetPath = $env:SMB_COMMUNITY_LAUNCHER
$shortcut.WorkingDirectory = Split-Path -LiteralPath $env:SMB_COMMUNITY_LAUNCHER
$shortcut.Description = 'Super Melee 64 Community'
$shortcut.IconLocation = (Join-Path $shortcut.WorkingDirectory 'outputs\sm64-melee-lab\branding\Super Melee 64.ico') + ',0'
$shortcut.Save()
'''
    env = dict(os.environ, SMB_COMMUNITY_LAUNCHER=str(launcher))
    subprocess.run(['powershell.exe', '-NoProfile', '-NonInteractive', '-Command', script],
                   env=env, check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--package', required=True, type=Path)
    parser.add_argument('--rom', required=True, type=Path)
    parser.add_argument('--melee', required=True, type=Path)
    parser.add_argument('--data', required=True, type=Path)
    parser.add_argument('--check', action='store_true', help='Verify the patch and game inputs without compiling.')
    parser.add_argument('--skip-shortcut', action='store_true', help=argparse.SUPPRESS)
    args = parser.parse_args()
    package = args.package.resolve()
    data = args.data.resolve()
    with tempfile.TemporaryDirectory(prefix='patch-', dir=package.parent) as temporary:
        scratch = Path(temporary)
        kit = prepare_package(package, scratch)
        command = [sys.executable, '-X', 'utf8',
                   kit / LAB / 'release/windows_setup.py', '--package', package,
                   '--data', scratch / 'Preflight' if args.check else data,
                   '--rom', args.rom, '--melee', args.melee]
        if args.check:
            command.append('--check-only')
        subprocess.run(command, check=True)
    if not args.check:
        launcher = data / 'Workspace/Super Melee 64.exe'
        subprocess.run([launcher, '--check'], check=True)
        if args.skip_shortcut:
            print(f'Build verified. Community launcher: {launcher}')
        else:
            make_shortcut(launcher)
            print('Ready to play. Open Super Melee 64 Community from the Windows Start menu.')
    return 0


if __name__ == '__main__':
    try:
        raise SystemExit(main())
    except (OSError, ValueError, RuntimeError, subprocess.CalledProcessError) as error:
        print(f'Community setup stopped. {error}', file=sys.stderr)
        raise SystemExit(1)
