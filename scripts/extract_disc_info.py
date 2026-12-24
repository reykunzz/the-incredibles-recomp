#!/usr/bin/env python3
"""Verify a GameCube main.dol SHA-1 and dump DOL header sections."""
import hashlib
import struct
import sys
from pathlib import Path

EXPECTED_SHA1 = "ef1087df2c1f04bf820b975483adf0d0d3f4d8bf"


def sha1_file(path: Path) -> str:
    h = hashlib.sha1()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def parse_dol_header(path: Path) -> None:
    data = path.read_bytes()
    if len(data) < 0x100:
        print("Error: file too small to be a valid GameCube DOL.")
        sys.exit(1)

    text_off = struct.unpack_from(">7I", data, 0x00)
    data_off = struct.unpack_from(">11I", data, 0x1C)
    text_addr = struct.unpack_from(">7I", data, 0x48)
    data_addr = struct.unpack_from(">11I", data, 0x64)
    text_size = struct.unpack_from(">7I", data, 0x90)
    data_size = struct.unpack_from(">11I", data, 0xAC)
    bss_addr, bss_size, entry = struct.unpack_from(">3I", data, 0xD8)

    print(f"File       : {path}")
    print(f"Size       : {len(data):,} bytes")
    digest = sha1_file(path)
    match = "MATCH (GIQE78 USA)" if digest == EXPECTED_SHA1 else "MISMATCH"
    print(f"SHA-1      : {digest} -> {match}")
    print(f"Entry Point: 0x{entry:08X}")
    print(f"BSS        : addr=0x{bss_addr:08X} size=0x{bss_size:X}")
    print("\nText sections:")
    for i in range(7):
        if text_size[i]:
            print(f"  .text{i}: off=0x{text_off[i]:06X} addr=0x{text_addr[i]:08X} size=0x{text_size[i]:X}")
    print("\nData sections:")
    for i in range(11):
        if data_size[i]:
            print(f"  .data{i}: off=0x{data_off[i]:06X} addr=0x{data_addr[i]:08X} size=0x{data_size[i]:X}")


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("Usage: python3 scripts/extract_disc_info.py <path/to/main.dol>")
        sys.exit(1)
    target = Path(sys.argv[1])
    if not target.is_file():
        print(f"Error: file not found: {target}")
        sys.exit(1)
    parse_dol_header(target)
