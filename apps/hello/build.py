#!/usr/bin/env python3
"""Build the freestanding ABI-2 M0 hello app against the current firmware layout."""

import argparse
import json
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
from app_pack import firmware_hot_end, pack
from kernel_exports import Elf, archive_symbols, export

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--toolchain', type=Path, default=Path.home() / 'toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin')
parser.add_argument('--firmware', type=Path, default=ROOT / 'build/portaos.elf')
parser.add_argument('--validator', type=Path, default=ROOT / 'build/host/check_app')
args = parser.parse_args()

def tool(name):
    return str(args.toolchain / ('arm-none-eabi-' + name))

def run(*command):
    subprocess.run([str(x) for x in command], check=True)

hot = firmware_hot_end(args.firmware, tool('nm'))
build_id = Elf(args.firmware).build_id()
exports = args.firmware.parent / 'kernel-symbols.S'
export(args.firmware, archive_symbols(tool('nm'), [args.firmware.parent / 'lacon/liblacon.a', args.firmware.parent / 'lacon/liblacon_extra.a']), exports)
run(tool('gcc'), '-mcpu=cortex-m0', '-mthumb', '-mfloat-abi=soft', '-c', exports, '-o', exports.with_suffix('.o'))
out = args.firmware.parent / 'apps/hello'
out.mkdir(parents=True, exist_ok=True)
script = (Path(__file__).parent / 'app.ld.in').read_text().replace('@HOT_END@', hex(hot))
(out / 'app.ld').write_text(script)

# This tiny app uses no allocation, exceptions, polymorphism or library startup.

run(tool('g++'), '-std=c++17', '-mcpu=cortex-m0', '-mthumb',
    '-mfloat-abi=soft', '-Os', '-ffreestanding', '-fno-exceptions', '-fno-rtti',
    '-fno-unwind-tables', '-fno-asynchronous-unwind-tables', '-ffunction-sections',
    '-fdata-sections', '-DLACON_USE_FREETYPE=0', '-DLACON_USE_PNG=0', '-I', ROOT / 'lacon/src', '-I', ROOT / 'lacon/extra', '-Wall', '-Wextra', '-Wpedantic', '-nostdlib', '-I', ROOT,
    ROOT / 'apps/hello/main.cpp', '-T', out / 'app.ld', exports.with_suffix('.o'),
    '-Wl,--gc-sections,-Map=' + str(out / 'hello.map'), '-o', out / 'hello.elf')

symbols = {}

for line in subprocess.check_output([tool('nm'), '-n', str(out / 'hello.elf')], text=True).splitlines():
    fields = line.split()
    if len(fields) == 3:
        symbols[fields[2]] = int(fields[0], 16)

run(tool('objcopy'), '-O', 'binary', '--only-section=.code', out / 'hello.elf', out / 'code.bin')
run(tool('objcopy'), '-O', 'binary', '--only-section=.data', out / 'hello.elf', out / 'data.bin')

manifest = dict(entry=symbols['app_entry'] | 1,
                stack_begin=symbols['__app_stack_begin'], stack_end=symbols['__app_stack_end'],
                segments=[dict(file='code.bin', address=hot, memory_size=(out / 'code.bin').stat().st_size, flags=1),
                          dict(file='data.bin', address=0x2000b000, memory_size=symbols['__app_data_end'] - 0x2000b000)])

(out / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
candidate = out / 'candidate.app'
candidate.write_bytes(pack(manifest, out, hot, build_id))
run(args.validator.resolve(), candidate, hex(hot), build_id.hex())

# Keep one deployable hello.app; ELF/raw segments above are analysis/build inputs.

run(sys.executable, ROOT / 'tools/check_app_exports.py', '--firmware', args.firmware,
    '--imports', exports.with_suffix('.o'), '--app', out / 'hello.elf', '--image', candidate,
    '--validator', args.validator, '--nm', tool('nm'), '--archive', args.firmware.parent / 'lacon/liblacon.a',
    '--archive', args.firmware.parent / 'lacon/liblacon_extra.a')
candidate.replace(out.parent / 'hello.app')
run(tool('size'), '-A', out / 'hello.elf')
print(f'{out.parent / "hello.app"}: {(out.parent / "hello.app").stat().st_size} bytes, expected result 42')
