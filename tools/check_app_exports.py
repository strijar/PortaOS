#!/usr/bin/env python3
"""Audit same-build absolute imports and the ELF PortaOS note; no execution."""
import argparse
from pathlib import Path
import struct
import subprocess
from kernel_exports import Elf, archive_symbols

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--firmware', required=True, type=Path)
parser.add_argument('--app', required=True, type=Path)
parser.add_argument('--image', required=True, type=Path)
parser.add_argument('--nm', required=True)
parser.add_argument('--archive', action='append', required=True)
args = parser.parse_args()

kernel, app, image = Elf(args.firmware), Elf(args.app), Elf(args.image)
ks, aps = kernel.symbols(), app.symbols(include_local=True)
names = archive_symbols(args.nm, args.archive)
for name in names:
    assert aps[name][:2] == ks[name][:2], name
    assert aps[name][2] == 0xfff1, name  # SHN_ABS, never copied to app RAM.
    if aps[name][1] == 2:
        assert aps[name][0] & 1, name
assert not subprocess.check_output([args.nm, '-u', str(args.app)], text=True).strip()
assert not any(s[1] in (4, 9) and s[5] for s in app.sections), 'relocations remain'

note = image.section_data(image.named['.note.portaos'])
assert len(note) == 68
assert struct.unpack_from('<III8sII', note) == (8, 48, 1, b'PortaOS\0', 1, 2)
assert note[28:48] == kernel.build_id(), 'wrong kernel build ID'
assert struct.unpack_from('<5I', note, 48) == tuple(aps[name][0] for name in (
    '__app_stack_begin', '__app_stack_end', '__m4_entry', '__m4_stack_begin', '__m4_stack_end'))
assert struct.unpack_from('<I', image.data, 24)[0] == aps['app_entry'][0]

# Hello's startup owns constructors/destructors; their arrays must survive strip.
code = image.named['.code']
for prefix in ('__init_array', '__fini_array'):
    begin, end = aps[prefix + '_start'][0], aps[prefix + '_end'][0]
    assert code[3] <= begin <= end <= code[3] + code[5] and (end - begin) % 4 == 0
    for address in range(begin, end, 4):
        value = struct.unpack_from('<I', image.section_data(code), address - code[3])[0]
        assert value & 1 and code[3] <= (value & ~1) < code[3] + code[5]

print(f'{args.image.name}: {len(names)} typed absolute imports, note/build ID and init/fini arrays verified')
