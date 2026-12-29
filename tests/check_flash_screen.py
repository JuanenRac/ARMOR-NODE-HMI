#!/usr/bin/env python3
# ARMOR-NODE-HMI - host check: the tool that updates a screen over its serial port writes the application where the partition table of the firmware puts it.
# Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import flash_screen  # noqa: E402

failures = []


def check(condition, what):
    if not condition:
        failures.append(what)


table = flash_screen.partitions(ROOT / "partitions.csv")
check(table["ota_0"][0] == 0x80000, "ota_0 is read from partitions.csv")
check(table["otadata"] == (0x31000, 0x2000), "otadata is read from partitions.csv")
guide = (ROOT / "docs" / "HARDWARE.md").read_text(encoding="utf-8")
check(f"0x{table['ota_0'][0]:x}" in guide and "0x20000" not in guide, "docs/HARDWARE.md gives the address of ota_0")
check("0x20000" not in (ROOT / "tools" / "flash_screen.py").read_text(encoding="utf-8"), "no fixed address in the tool")


def entry(kind, subtype, offset, size, label):
    return struct.pack("<HBBII16sI", 0x50AA, kind, subtype, offset, size, label.encode(), 0)


raw = entry(0, 0x10, 0x80000, 0x680000, "ota_0") + entry(1, 0x00, 0x31000, 0x2000, "otadata") + b"\xff" * 32
check(flash_screen.parse_table(raw) == {"ota_0": (0x80000, 0x680000), "otadata": (0x31000, 0x2000)}, "the table read from a board is decoded")
check(flash_screen.same_layout(flash_screen.parse_table(raw), table), "a board with this layout is accepted")
check(not flash_screen.same_layout({"ota_0": (0x20000, 0x100000)}, table), "a board with another layout is refused")

for text in failures:
    print("FAIL", text)
print("FLASH SCREEN", "FAIL" if failures else "PASS")
raise SystemExit(1 if failures else 0)
