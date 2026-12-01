#!/usr/bin/env python3
"""Pack raw segments into experimental PortaOS .app v2; no ELF relocation."""
import argparse
import json
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib
from kernel_exports import Elf


def number(value):
    n = int(value, 0) if isinstance(value, str) else value
    if not isinstance(n, int) or isinstance(n, bool) or not 0 <= n <= 0xffffffff:
        raise ValueError('expected uint32')
    return n


def layout_id(hot_end, build_id=bytes(20)):
    if len(build_id) != 20:
        raise ValueError("kernel build-id must be 20 bytes")
    return zlib.crc32(struct.pack('<11I', 2, 2, hot_end, 0x2000c000,
                                0x2000c000, 0x2000e000, 0xc20, 0x10000000, 0x10018000, 0x10080000, 0x1008a000) + build_id)


def pack(manifest, directory, hot_end, build_id=bytes(20)):
    segments = manifest['segments']
    if not 1 <= len(segments) <= 8:
        raise ValueError('expected 1..8 segments')
    offset = 52 + 20 * len(segments)
    table, payload = bytearray(), bytearray()
    for segment in segments:
        path = directory / segment['file'] if segment.get('file') else None
        if path and path.stat().st_size > 200 * 1024:
            raise ValueError('segment exceeds physical RAM')
        data = path.read_bytes() if path else b''
        table += struct.pack('<5I', offset, number(segment['address']), len(data),
                             number(segment['memory_size']), number(segment.get('flags', 0)))
        payload += data
        offset += len(data)
    image = bytearray(struct.pack('<8s11I', b'PORTAPP\0', 2, layout_id(hot_end, build_id), offset,
                                 len(segments), number(manifest['entry']),
                                 number(manifest['stack_begin']), number(manifest['stack_end']), 0,
                                 number(manifest.get('dsp_entry', 0)), number(manifest.get('dsp_stack_begin', 0)),
                                 number(manifest.get('dsp_stack_end', 0))))
    image += table + payload
    struct.pack_into('<I', image, 36, zlib.crc32(image))
    return image


def firmware_hot_end(elf, nm):
    symbols = {}
    for line in subprocess.check_output([nm, '-n', str(elf)], text=True).splitlines():
        fields = line.split()
        if len(fields) == 3:
            symbols[fields[2]] = int(fields[0], 16)
    if symbols.get('__data_start') != 0x20000000 or symbols.get('__stack_top') != 0x20008000:
        raise ValueError('firmware must use AHB0 data and stack')
    return symbols['__app_code_start']


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('manifest', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--firmware', required=True, type=Path)
    parser.add_argument('--nm', default='arm-none-eabi-nm')
    parser.add_argument('--validator', required=True, type=Path)
    args = parser.parse_args()
    try:
        hot_end = firmware_hot_end(args.firmware, args.nm)
        build_id = Elf(args.firmware).build_id()
        image = pack(json.loads(args.manifest.read_text()), args.manifest.parent, hot_end, build_id)
        with tempfile.TemporaryDirectory(prefix='portaos-app-') as tmp:
            candidate = Path(tmp) / 'candidate.app'
            candidate.write_bytes(image)
            subprocess.run([str(args.validator.resolve()), str(candidate), hex(hot_end), build_id.hex()], check=True)
        args.output.write_bytes(image)
    except (OSError, ValueError, KeyError, TypeError, struct.error, subprocess.SubprocessError) as error:
        parser.exit(1, f'app pack: {error}\n')


if __name__ == '__main__':
    main()
