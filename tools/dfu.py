#!/usr/bin/env python3
"""LPC43xx ROM header + SRAM payload + standard DFU suffix. No USB writes.

Header reference: HackRF firmware/dfu.py (16 bytes, DA FF, LE block count).
Use its conservative floor(size/512)+1 block count, with explicit padding.
The suffix covers the complete download file so dfu-suffix can verify it.
"""
import argparse
import struct
import zlib
from pathlib import Path


def pack(payload):
    if len(payload) < 8:
        raise ValueError("Payload must contain initial MSP and reset vector")
    blocks = len(payload) // 512 + 1
    if blocks * 512 > 96 * 1024:
        raise ValueError("Padded payload exceeds LPC4320 SRAM0 (96 KiB)")
    stack, reset = struct.unpack_from("<II", payload)
    if stack & 7 or not 0x10080000 < stack <= 0x1008A000:
        raise ValueError("MSP must be aligned and inside SRAM1")
    if not reset & 1 or not 320 <= (reset & ~1) < len(payload):
        raise ValueError("Reset vector must be Thumb code within the image alias")
    header = b"\xda\xff" + struct.pack("<H", blocks) + b"\xff" * 12
    body = header + payload.ljust(blocks * 512, b"\xff")
    suffix = struct.pack("<HHHH3sB", 0, 0x000C, 0x1FC9, 0x0100, b"UFD", 16)
    image = body + suffix
    return image + struct.pack("<I", zlib.crc32(image) ^ 0xFFFFFFFF)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    try:
        result = pack(args.binary.read_bytes())
    except ValueError as error:
        parser.error(str(error))
    args.output.write_bytes(result)
    print(f"{args.output}: {len(result)} bytes (ROM header + padded payload + DFU suffix)")
