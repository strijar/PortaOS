#!/usr/bin/env python3
"""Validate the headerless LPC4320 SPIFI image; never access hardware.

ROM boot: NXP UM10503 section 5.3.6.4. The reset vector targets the cached
0x14000000 window; this is not a RAM payload and must not be wrapped as DFU.
"""
import argparse
import struct
from pathlib import Path

FLASH_BASE = 0x14000000
FLASH_SIZE = 1024 * 1024
VECTOR_SIZE = 320


def check(payload):
    if not VECTOR_SIZE < len(payload) <= FLASH_SIZE or len(payload) % 4:
        raise ValueError("XIP image must be word-aligned, contain code and fit 1 MiB")
    vectors = struct.unpack_from("<80I", payload)
    if vectors[0] != 0x1008A000:
        raise ValueError("Initial MSP must match the SRAM1 boot stack top")
    for index, handler in enumerate(vectors[1:], 1):
        if not handler & 1 or not FLASH_BASE + VECTOR_SIZE <= (handler & ~1) < FLASH_BASE + len(payload):
            raise ValueError(f"Vector {index} must point to Thumb code inside cached XIP")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    args = parser.parse_args()
    payload = args.binary.read_bytes()
    try:
        check(payload)
    except ValueError as error:
        parser.error(str(error))
    print(f"{args.binary}: {len(payload)} bytes, headerless SPIFI XIP vectors valid")
