#!/usr/bin/env python3
"""Keep/export symbols from kernel libraries; no widget-specific factory table.
Additional libraries (e.g. future DSP) use the same --archive mechanism.
"""
import argparse
from pathlib import Path
import struct
import subprocess

# Shared allocator: never link a second C++ runtime into an application.
RUNTIME = ('_Znwj', '_Znaj', '_ZnwjRKSt9nothrow_t', '_ZnajRKSt9nothrow_t',
           '_ZdlPv', '_ZdaPv', '_ZdlPvj', '_ZdaPvj', '_ZSt7nothrow',
           'memcpy', 'memmove', 'memset', 'memcmp', 'strlen')


class Elf:
    def __init__(self, path):
        self.data = Path(path).read_bytes()
        if self.data[:7] != b'\x7fELF\x01\x01\x01' or struct.unpack_from('<H', self.data, 18)[0] != 40:
            raise ValueError('expected ELF32 little-endian ARM')
        offset = struct.unpack_from('<I', self.data, 32)[0]
        stride, count, strings = struct.unpack_from('<HHH', self.data, 46)
        if stride != 40 or not count or strings >= count:
            raise ValueError('unsupported ELF section table')
        self.sections = [struct.unpack_from('<10I', self.data, offset + i * stride) for i in range(count)]
        names = self.section_data(self.sections[strings])
        self.named = {self.string(names, s[0]): s for s in self.sections}

    @staticmethod
    def string(data, offset):
        return data[offset:data.index(b'\0', offset)].decode('ascii')

    def section_data(self, section):
        return self.data[section[4]:section[4] + section[5]]

    def build_id(self):
        note = self.section_data(self.named['.build_id'])
        if len(note) != 36 or struct.unpack_from('<III', note) != (4, 20, 3) or note[12:16] != b'GNU\0':
            raise ValueError('expected GNU SHA1 build-id note')
        return note[16:]

    def symbols(self):
        result = {}
        for section in self.sections:
            if section[1] != 2:
                continue
            if section[9] != 16:
                raise ValueError('invalid symbol table')
            strings = self.section_data(self.sections[section[6]])
            for offset in range(section[4], section[4] + section[5], 16):
                name, value, size, info, other, index = struct.unpack_from('<IIIBBH', self.data, offset)
                if index and info >> 4 in (1, 2):
                    result[self.string(strings, name)] = (value, info & 15, index)
        return result


def archive_symbols(nm, archives):
    names = set(RUNTIME)
    for archive in archives:
        output = subprocess.check_output([nm, '-g', '--defined-only', '--format=posix', str(archive)], text=True)
        for line in output.splitlines():
            fields = line.split()
            if len(fields) >= 3 and fields[1] in ('T', 'W', 'V', 'D', 'R', 'B'):
                names.add(fields[0])
    return sorted(names)


def export(elf, names, output):
    symbols = Elf(elf).symbols()
    lines = ['/* Exact kernel build; typed absolute symbols, no code/data copies. */', '.syntax unified', '.thumb']
    for name in names:
        value, kind, index = symbols[name]
        if kind == 2 and not value & 1:
            raise ValueError(f'exported function is not Thumb: {name}')
        lines.append(f'.global {name}')
        lines.append(f'.type {name}, %' + ('function' if kind == 2 else 'object'))
        lines.append(('.thumb_set ' if kind == 2 else '.set ') + f'{name}, 0x{value:08x}')
    Path(output).write_text('\n'.join(lines) + '\n')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--nm', required=True)
    parser.add_argument('--archive', action='append', required=True)
    parser.add_argument('--keep', required=True, type=Path)
    parser.add_argument('--elf', type=Path)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    names = archive_symbols(args.nm, args.archive)
    if args.elf:
        export(args.elf, names, args.output)
    else:
        args.keep.write_text('\n'.join('--require-defined=' + name for name in names) + '\n')


if __name__ == '__main__':
    main()
