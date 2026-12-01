#!/usr/bin/env python3
"""Combine ROM M4 bootstrap and M0 XIP image; never access hardware."""
import argparse
import struct
from pathlib import Path
from check_xip import check


def combine(boot, gui):
    if len(boot) > 0x4000:
        raise ValueError('M4 bootstrap overlaps M0 image')
    if len(gui) < 192 or len(gui) % 4:
        raise ValueError('Invalid M0 image size')
    vectors = struct.unpack_from('<48I', gui)
    if vectors[0] != 0x20008000:
        raise ValueError('M0 stack must end at AHB0 boundary')
    for vector in vectors[1:]:
        if not vector & 1 or not 0x140040c0 <= vector & ~1 < 0x14004000 + len(gui):
            raise ValueError('M0 vector outside its XIP image')
    result = boot + bytes([255]) * (0x4000 - len(boot)) + gui
    check(result)
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('boot', type=Path)
    parser.add_argument('gui', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    result = combine(args.boot.read_bytes(), args.gui.read_bytes())
    args.output.write_bytes(result)
    print(f'{args.output}: {len(result)} bytes, M4 and M0 vectors valid')
