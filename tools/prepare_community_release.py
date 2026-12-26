"""Prepare a source-only Windows kit from the staged, reviewed community tree."""
import argparse
import hashlib
import io
import json
from pathlib import Path
import subprocess
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
LAB = 'outputs/sm64-melee-lab'
BASE = '36124608e4159c98c3ea2c0dfadc9917f74e50e2'
INSTALL = ROOT / 'installer'
BRAND = ROOT / LAB / 'branding'
ART = ('Super Melee 64 Rendered.png', 'title-sonic.png', 'title-charizard.png',
       'royale-arenas.png', 'royale-previews.png')


def git(*args):
    return subprocess.check_output(['git', '-c', 'core.autocrlf=false', '-C', ROOT, *args])


def verify(tree, patch):
    # A patch can apply cleanly and still leave a stale or missing module.
    # Compare every patched file to the actual index used for the release.
    with tempfile.TemporaryDirectory() as scratch:
        original = git('archive', '--format=zip', BASE, LAB)
        with zipfile.ZipFile(io.BytesIO(original)) as upstream:
            upstream.extractall(scratch)
        subprocess.run(['git', '-c', 'core.autocrlf=false', 'apply', '--unidiff-zero',
                        '--whitespace=nowarn', '-'], input=patch, cwd=scratch, check=True)
        for name in ART:
            (Path(scratch) / LAB / 'branding' / name).write_bytes((BRAND / name).read_bytes())
        with zipfile.ZipFile(io.BytesIO(git('archive', '--format=zip', tree, LAB))) as target:
            files = {p.relative_to(scratch).as_posix() for p in Path(scratch).rglob('*') if p.is_file()}
            assert files == {f.filename for f in target.infolist() if not f.is_dir()}
            for key in files:
                if target.read(key) != (Path(scratch) / key).read_bytes():
                    raise ValueError('Community patch mismatch in ' + key)
        print('Verified', len(files), 'files against the staged game tree.')


def package(path, version):
    prefix = 'SuperMelee64-' + version
    path.mkdir(parents=True, exist_ok=True)
    archive = path / (prefix + '-Windows-Standalone-Setup.zip')
    inputs = {name: INSTALL / name for name in ('Install Community Patch.cmd',
              'install_windows.py', 'bootstrap_windows.ps1', 'community.patch', 'branding.json')}
    inputs.update({'branding/' + name: BRAND / name for name in ART})
    inputs.update({name: ROOT / name for name in ('LICENSE', 'LICENSING.md', 'README.md')})
    inputs.update({'docs/' + name: ROOT / 'docs' / name
                   for name in ('COMMUNITY-RELEASE-NOTES.md', 'MELEE-ROYALE.md')})
    with zipfile.ZipFile(archive, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for name, source in inputs.items():
            z.write(source, prefix + '/' + name)
    with zipfile.ZipFile(archive) as z:
        assert z.testzip() is None
    print(archive)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--write', action='store_true', help='Refresh the patch and artwork checksums')
    mode.add_argument('--check', action='store_true', help='Check the committed patch')
    mode.add_argument('--package', type=Path, help='Check, then write the Windows ZIP here')
    args = parser.parse_args()
    tree = git('write-tree').decode().strip()
    patch_path = INSTALL / 'community.patch'
    hashes_path = INSTALL / 'branding.json'
    hashes = {name: hashlib.sha256((BRAND / name).read_bytes()).hexdigest() for name in ART}
    if args.write:
        patch = git('diff', '--no-ext-diff', '--no-renames', '--full-index', '--unified=0',
                    BASE, tree, '--', LAB + '/native', LAB + '/release', LAB + '/Recommended Playthrough.html')
        verify(tree, patch)
        patch_path.write_bytes(patch)
        hashes_path.write_text(json.dumps(hashes, indent=2) + '\n', encoding='utf-8', newline='\n')
    else:
        assert hashes == json.loads(hashes_path.read_bytes())
        verify(tree, patch_path.read_bytes().replace(b'\r\n', b'\n'))
    if args.package:
        import sys
        sys.path.insert(0, str(ROOT / LAB / 'native'))
        from package_release import VERSION
        package(args.package, VERSION)


if __name__ == '__main__':
    main()
