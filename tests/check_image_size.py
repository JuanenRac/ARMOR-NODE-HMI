#!/usr/bin/env python3
"""How full the application slot is (ARMOR-NODE-HMI). Fails when the newest image kept in dist/ (or the one named on the command line) takes more than 97 % of its slot in partitions.csv. Skipped when there is no image to measure. Nothing is built.

Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LIMIT_PERCENT = 97.0
IMAGE_NAMES = ("armor_hmi.bin",)


def slot_size(table: str, name: str = "ota_0") -> int:
    """The size of a partition, read from the text of partitions.csv."""
    for line in table.splitlines():
        cells = [c.strip() for c in line.split(",")]
        if len(cells) >= 5 and cells[0] == name:
            return int(cells[4], 0)
    raise ValueError(f"no partition {name} in the table")


def percent(size: int, slot: int) -> float:
    return 100.0 * size / slot


def version_key(folder: Path) -> tuple:
    """dist/0.2.1-rev3-newpanel-wifi sorts after dist/0.2.0-...: the numbers are compared, not the text."""
    found = re.match(r"(\d+(?:\.\d+)*)", folder.name)
    return tuple(int(p) for p in found.group(1).split(".")) if found else ()


def newest_image() -> Path | None:
    folders = sorted((d for d in (ROOT / "dist").glob("*") if d.is_dir() and version_key(d)), key=version_key)
    for folder in reversed(folders):
        for name in IMAGE_NAMES:
            if (folder / name).is_file():
                return folder / name
        for image in sorted(p for p in list(folder.glob("armor_hmi-*.bin")) + list(folder.glob("*-app.bin")) if "complete" not in p.name):
            return image
    return None


def selftest() -> None:
    table = "# comment\nota_0, app, ota_0, 0x20000, 0x600000,\nota_1, app, ota_1, 0x620000, 0x600000,\n"
    assert slot_size(table) == 0x600000
    assert slot_size(table, "ota_1") == 0x600000
    try:
        slot_size(table, "missing")
    except ValueError:
        pass
    else:
        raise AssertionError("a partition that is not there was found")
    assert percent(0x300000, 0x600000) == 50.0
    assert version_key(Path("0.2.1-rev3-newpanel-wifi")) > version_key(Path("0.2.0-rev3-newpanel-wifi")) > version_key(Path("0.1.9-x"))
    assert version_key(Path("0.10.0-x")) > version_key(Path("0.9.9-x"))
    assert version_key(Path("release-0.1.3")) == ()


selftest()
slot = slot_size((ROOT / "partitions.csv").read_text(encoding="utf-8"))
image = Path(sys.argv[1]) if len(sys.argv) > 1 else newest_image()
if image is None or not image.is_file():
    print("IMAGE_SIZE=SKIP no image to measure (dist/ has none)")
    sys.exit(0)
size = image.stat().st_size
used = percent(size, slot)
print(f"{image.parent.name}/{image.name}: {size} of {slot} bytes = {used:.2f} % of the slot, {slot - size} bytes free")
if used > LIMIT_PERCENT:
    print(f"IMAGE_SIZE=FAIL the image takes more than {LIMIT_PERCENT:g} % of its slot ({LIMIT_PERCENT * slot / 100 - size:.0f} bytes over the limit)")
    sys.exit(1)
print(f"IMAGE_SIZE=PASS {LIMIT_PERCENT * slot / 100 - size:.0f} bytes before {LIMIT_PERCENT:g} %")
