"""Build local stage previews from the release screenshots or fresh Classic tours."""
import argparse
from pathlib import Path
import struct


def install_stage_photos(branding, cache):
    """Rebuild the original menu cards from lossless gameplay screenshots."""
    from PIL import Image
    for name, size, header in (
        ('royale-arenas', (512, 6 * 512), b''),
        ('royale-previews', (320, 19 * 180), struct.pack('<4sIII', b'SMR1', 320, 180, 19)),
    ):
        with Image.open(branding / (name + '.png')) as photo:
            if photo.size != size or photo.mode != 'RGB':
                raise ValueError('Invalid stage preview sheet: ' + name)
            content = header + photo.convert('RGBA').tobytes()
        destination = cache / (name + '.bin')
        if destination.is_file() and destination.read_bytes() == content:
            continue
        temporary = destination.with_suffix('.tmp')
        temporary.write_bytes(content)
        temporary.replace(destination)


def pack(courses, arenas, destination):
    sheet = bytearray(struct.pack("<4sIII", b"SMR1", 320, 180, 19))
    for stage in range(19):
        folder = courses if stage < 15 or stage == 18 else arenas
        frame = (folder / f"stage{stage:02}.rgba").read_bytes()
        w, h = struct.unpack_from("<II", frame)
        if w < 320 or h < 180 or len(frame) != 8 + w * h * 4:
            raise ValueError(f"Incomplete stage {stage} tour capture")
        pixels = memoryview(frame)[8:].cast("I")
        columns = [int((x + .5) * w / 320) for x in range(320)]
        for row in range(180):
            start = (h - 1 - int((row + .5) * h / 180)) * w
            sheet.extend(struct.pack("<320I", *(pixels[start + x] | 0xff000000 for x in columns)))
    temporary = destination.with_suffix(".tmp")
    temporary.write_bytes(sheet)
    temporary.replace(destination)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("courses", type=Path)
    parser.add_argument("arenas", type=Path)
    parser.add_argument("destination", type=Path)
    args = parser.parse_args()
    pack(args.courses, args.arenas, args.destination)
