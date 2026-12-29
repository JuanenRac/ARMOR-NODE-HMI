#!/usr/bin/env python3
"""ARMOR-NODE-HMI - writes the firmware GitHub Actions built to the screen over its serial port, keeping the settings it holds.

    python tools/flash_screen.py --port COM4 [--ref BRANCH_OR_RUN] [--complete]

By default it takes the artifact of the last green firmware-check run of `main` (or of the branch or run number of --ref), reads the revision of the chip (v1.x is rev1,
v3.x is rev3), and writes only the application image to the first application slot of
partitions.csv (after checking that the board has that layout): the settings of the screen stay. --complete writes the complete image at 0x0 and ERASES the settings
(the first flash of a board, or a change from another firmware).
Nothing is built here. Needs `gh` (signed in) and esptool 5 (`python -m esptool`). The downloaded files are removed at the end.
Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
"""
from __future__ import annotations

import argparse
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

REPOSITORY = "JuanenRac/ARMOR-NODE-HMI"
NO_WINDOW = 0x08000000 if sys.platform == "win32" else 0
TABLE_ADDRESS = 0x10000   # CONFIG_PARTITION_TABLE_OFFSET
PARTITIONS = Path(__file__).resolve().parent.parent / "partitions.csv"


def partitions(path: Path) -> dict[str, tuple[int, int]]:
    """name -> (offset, size) of the partition table of the firmware."""
    table = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        fields = [f.strip() for f in line.split("#")[0].split(",")]
        if len(fields) >= 5 and fields[0]:
            table[fields[0]] = (int(fields[3], 0), int(fields[4], 0))
    return table


def parse_table(raw: bytes) -> dict[str, tuple[int, int]]:
    """The same from the binary table read from a board."""
    table = {}
    for at in range(0, len(raw) - 31, 32):
        magic, _kind, _subtype, offset, size, label, _flags = struct.unpack("<HBBII16sI", raw[at:at + 32])
        if magic != 0x50AA:
            break
        table[label.split(b"\0")[0].decode("ascii", "replace")] = (offset, size)
    return table


def same_layout(board: dict[str, tuple[int, int]], wanted: dict[str, tuple[int, int]]) -> bool:
    return all(board.get(name) == wanted[name] for name in ("ota_0", "otadata"))


def run(command: list[str], check: bool = True) -> str:
    done = subprocess.run(command, capture_output=True, text=True, encoding="utf-8", errors="replace", creationflags=NO_WINDOW)
    if check and done.returncode != 0:
        raise SystemExit("failed: " + " ".join(command[:4]) + "\n" + (done.stderr or done.stdout)[-800:])
    return done.stdout + done.stderr


def revision_of(text: str) -> int | None:
    """The major revision of the chip in what esptool printed."""
    found = re.search(r"revision v(\d+)\.(\d+)", text)
    return int(found.group(1)) if found else None


def chip_revision(port: str) -> int | None:
    for command in ("chip-info", "chip_id"):
        major = revision_of(run([sys.executable, "-m", "esptool", "--chip", "esp32p4", "-p", port, command], check=False))
        if major is not None:
            return major
    return None


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--port", required=True, help="the serial port of the screen (COM4, /dev/ttyUSB0...)")
    parser.add_argument("--ref", default="main", help="a branch (its last green firmware-check run) or a run number")
    parser.add_argument("--complete", action="store_true", help="the complete image at 0x0: it ERASES the settings")
    arguments = parser.parse_args()

    major = chip_revision(arguments.port)
    if major is None:
        raise SystemExit("the revision of the chip could not be read: is the screen on " + arguments.port + "?")
    revision = "rev1" if major < 3 else "rev3"
    variant = "jc1060-" + revision
    print(f"chip v{major}.x: build {variant}")

    if arguments.ref.isdigit():
        run_id = arguments.ref
    else:
        run_id = run(["gh", "run", "list", "-R", REPOSITORY, "--branch", arguments.ref, "--workflow", "firmware-check.yml", "--status", "success", "--limit", "1",
                      "--json", "databaseId", "-q", ".[0].databaseId"]).strip()
        if not run_id:
            raise SystemExit("no green firmware-check run on the branch " + arguments.ref)
    work = Path(tempfile.mkdtemp(prefix="flash_screen_"))
    try:
        run(["gh", "run", "download", run_id, "-R", REPOSITORY, "-n", "hmi-" + variant, "-D", str(work)])
        suffix = "-complete.bin" if arguments.complete else "-app.bin"
        files = sorted(work.glob("*" + suffix))
        if not files:
            raise SystemExit("the artifact has no *" + suffix + " file")
        address, table = "0x0", partitions(PARTITIONS)
        esptool = [sys.executable, "-m", "esptool", "--chip", "esp32p4", "-p", arguments.port]
        if not arguments.complete:
            dump = work / "table.bin"
            run(esptool + ["read-flash", hex(TABLE_ADDRESS), "0xC00", str(dump)])
            if not same_layout(parse_table(dump.read_bytes()), table):
                raise SystemExit("the partition table of the board is not the one of this firmware: use --complete (it erases the settings)")
            address = hex(table["ota_0"][0])
            # after an update over the network the board may start from the other slot: without this record it starts from the first one
            run(esptool + ["erase-region", hex(table["otadata"][0]), hex(table["otadata"][1])])
        print(f"writing {files[0].name} at {address}" + (" (the settings are ERASED)" if arguments.complete else " (the settings stay)"))
        print(run([sys.executable, "-m", "esptool", "--chip", "esp32p4", "-p", arguments.port, "-b", "460800", "--after", "hard-reset", "write-flash", address, str(files[0])])[-400:])
    finally:
        shutil.rmtree(work, ignore_errors=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
