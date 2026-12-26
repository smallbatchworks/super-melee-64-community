"""Exercise the menu asset generation used by both platforms, without player files."""
import hashlib
import json
from pathlib import Path
import struct
import sys
from tempfile import TemporaryDirectory
import zipfile

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
LAB = ROOT / 'outputs/sm64-melee-lab'
sys.path.insert(0, str(LAB / 'native'))
import build_branding
from package_release import package_name
from royale_previews import install_stage_photos


def run():
    branding = LAB / 'branding'
    hashes = json.loads((ROOT / 'installer/branding.json').read_bytes())
    for name, sha in hashes.items():
        assert hashlib.sha256((branding / name).read_bytes()).hexdigest() == sha, name
    build_branding.build()
    for name, side in [('logo', 1024), ('title-sonic', 1254), ('title-charizard', 1254)]:
        data = (branding / (name + '.rgba')).read_bytes()
        assert struct.unpack_from('<II', data) == (side, side)
        assert len(data) == 8 + side * side * 4
        assert min(data[11::4]) == 0 and max(data[11::4]) == 255
    with Image.open(branding / 'Super Melee 64.ico') as icon:
        assert {(16, 16), (32, 32), (256, 256)} <= icon.ico.sizes()
    with TemporaryDirectory() as folder:
        cache = Path(folder)
        install_stage_photos(branding, cache)
        assert (cache / 'royale-arenas.bin').stat().st_size == 6 * 512 * 512 * 4
        cards = (cache / 'royale-previews.bin').read_bytes()
        assert struct.unpack_from('<4sIII', cards) == (b'SMR1', 320, 180, 19)
        assert len(cards) == 16 + 19 * 320 * 180 * 4
    if '--mac' in sys.argv:
        stem = package_name('mac')
        with zipfile.ZipFile(LAB / 'release/dist' / (stem + '.zip')) as z:
            for prefix in ('', 'Install Super Melee 64.app/Contents/Resources/SourceKit/'):
                folder = stem + '/' + prefix + 'outputs/sm64-melee-lab/'
                for name, sha in hashes.items():
                    assert hashlib.sha256(z.read(folder + 'branding/' + name)).hexdigest() == sha
                for name in ('sm64_royale.inc', 'sm64_royale_ui.inc', 'sm64_royale.h',
                             'sm64_title_call.inc', 'sm64_local_select.inc', 'royale_previews.py'):
                    assert z.read(folder + 'native/' + name) == (LAB / 'native' / name).read_bytes()
    print('Menu graphics, title artwork, desktop icons and stage photos verified.')


if __name__ == '__main__':
    run()
