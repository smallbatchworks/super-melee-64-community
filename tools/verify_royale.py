"""Validate local Royale smoke runs without importing game data or touching saves."""
import argparse
from pathlib import Path
import re


def require(ok, message):
    if not ok:
        raise ValueError(message)


def read(path):
    log = path.read_text(encoding="utf-8", errors="replace")
    require("SMB HOST SMOKE COMPLETE" in log and "SMB HOST FAIL" not in log, path)
    require("SMB ROYALE tight spawn" not in log, f"overlapping fighters in {path}")
    require(not re.search(r"SMB ROYALE result .*error=1", log), path)
    rounds = re.findall(r"SMB ROYALE ready mode=(\d+) stage=(\d+) level=\d+ roster=8", log)
    hp = re.findall(r"SMB ROYALE tick=2 state=2 alive=ff .*? hp=(.*?) pos=", log)
    require(rounds and len(hp) == len(rounds), f"incomplete roster in {path}")
    require(all(values.split() == ["150"] * 8 for values in hp), f"start HP in {path}")
    require(all(f"intro cue={n} graphic=1" in log for n in (3, 4)), f"missing intro in {path}")
    return log, {(int(mode), int(stage)) for mode, stage in rounds}


def verify(courses, arenas, pads, duos):
    for mode, (file, count) in enumerate(((courses, 16), (arenas, 3))):
        _, found = read(file)
        require(all((mode, i) in found for i in range(count)), f"incomplete tour {file}")
    log, _ = read(pads)
    require(log.count("roster=8 humans=0f items=0") >= 2, "slots or item setting lost on rematch")
    positions = {}
    for tick, seat, coord in re.findall(r"PAD tick=(\d+) seat=(\d+) .*? pos=([^\s]+)", log):
        positions.setdefault((int(tick), int(seat)), tuple(map(float, coord.split(","))))
    for seat, (axis, sign) in enumerate(((0, -1), (0, 1), (2, -1), (2, 1))):
        start = positions[185, seat]
        require((positions[197, seat][axis] - start[axis]) * sign > 1, f"direction for P{seat+1}")
        require(positions[205, seat][1] > start[1] + 1, f"jump for P{seat+1}")
    require("result winner=7 alive=80 error=0" in log, "elimination or winner")
    log, _ = read(duos)
    require("SMB ROYALE finale survivors=c0" in log, "final duo")
    hp = [int(value) for value in re.findall(r"SMB ROYALE boss health=(\d+)", log)]
    require(len(hp) > 1 and min(hp) < max(hp), "boss took no damage")
    print("Passed 19 stages, eight-fighter starts, four controllers, results, rematch and boss damage.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("courses", "arenas", "pads", "duos"):
        parser.add_argument(name, type=Path)
    verify(**vars(parser.parse_args()))
