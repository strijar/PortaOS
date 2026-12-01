#!/usr/bin/env python3
"""Audit actual ARM import symbols; no execution/emulation claim."""
import argparse
from pathlib import Path
import struct
import subprocess
import tempfile
from kernel_exports import Elf, archive_symbols

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--firmware', required=True, type=Path)
parser.add_argument('--imports', required=True, type=Path)
parser.add_argument('--app', required=True, type=Path)
parser.add_argument('--image', required=True, type=Path)
parser.add_argument('--validator', required=True, type=Path)
parser.add_argument('--nm', required=True)
parser.add_argument('--archive', action='append', required=True)
args = parser.parse_args()

kernel, imports, app = Elf(args.firmware), Elf(args.imports), Elf(args.app)
ks, ins, aps = kernel.symbols(), imports.symbols(), app.symbols()
names = archive_symbols(args.nm, args.archive)
for name in names:
    assert name in ins and name in aps, name
    assert ins[name][0] == ks[name][0] == aps[name][0], name
    assert ins[name][1] == (2 if ks[name][1] == 2 else 1), name
    assert ins[name][2] == aps[name][2] == 0xfff1, name  # SHN_ABS, never copied to app RAM.
    if ins[name][1] == 2:
        assert ins[name][0] & 1, name
assert not any(s[2] & 2 and s[5] for s in imports.sections), 'imports contain allocated code/data'

# Every compiled widget constructor is available, even when hello does not use it.
for name in ('Label', 'Image', 'Dropdown', 'Textarea', 'Keyboard', 'Table', 'Spinbox',
             'Switch', 'Slider', 'Button', 'Spectrum', 'Waterfall'):
    assert f'_ZN5lacon{len(name)}{name}C1EPNS_6ObjectE' in names, name

hot = ks['__app_code_start'][0]
identity = kernel.build_id()
command = [str(args.validator.resolve()), str(args.image), hex(hot)]
assert subprocess.run(command + [identity.hex()]).returncode == 0

# Same ABI/layout, different kernel bytes/build identity must fail before loading.
mutated = bytearray(kernel.data)
note = kernel.named['.build_id']
mutated[note[4] + 16] ^= 1
with tempfile.TemporaryDirectory(prefix='portaos-build-id-') as tmp:
    other = Path(tmp) / 'other.elf'
    other.write_bytes(mutated)
    assert subprocess.run(command + [Elf(other).build_id().hex()]).returncode == 3

print(f'{len(names)} typed kernel imports and all 12 widget constructors verified; wrong build rejected')
