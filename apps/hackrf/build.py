#!/usr/bin/env python3

"""Build pinned HackRF One RAM firmware and its one-way PortaOS .app launcher."""

import argparse
import json
import os
from pathlib import Path
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
APP = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT / 'tools'))
from app_pack import firmware_hot_end, pack
from kernel_exports import Elf, archive_symbols, export

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--toolchain', type=Path, default=Path.home() / 'toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin')
parser.add_argument('--firmware', type=Path, default=ROOT / 'build/portaos.elf')
parser.add_argument('--validator', type=Path, default=ROOT / 'build/host/check_app')
args = parser.parse_args()
env = dict(os.environ, PATH=str(args.toolchain) + os.pathsep + os.environ.get('PATH', ''))

def tool(name):
    return str(args.toolchain / ('arm-none-eabi-' + name))

def run(*command):
    subprocess.run([str(x) for x in command], check=True, env=env)

upstream = APP / 'hackrf'

if not (upstream / 'firmware/libopencm3/Makefile').is_file():
    parser.error('initialize the pinned dependency: git -C apps/hackrf/hackrf submodule update --init firmware/libopencm3')

out = args.firmware.parent / 'apps/hackrf'
out.mkdir(parents=True, exist_ok=True)
build = out / 'upstream-build'

run('cmake', '-S', APP, '-B', build,
    '-DCMAKE_TOOLCHAIN_FILE=' + str(upstream / 'firmware/toolchain-arm-cortex-m.cmake'),
    '-DCMAKE_OBJCOPY=' + tool('objcopy'), '-DBOARD=HACKRF_ONE')
run('cmake', '--build', build, '--target', 'hackrf_usb_ram.elf', '-j4')

hackrf_elf = build / 'upstream/hackrf_usb/hackrf_usb_ram.elf'
hackrf = Elf(hackrf_elf)

symbols = hackrf.symbols()
run(tool('objcopy'), '-O', 'binary', hackrf_elf, out / 'hackrf-ram.bin')
raw = (out / 'hackrf-ram.bin').read_bytes()
stack, reset = struct.unpack_from('<2I', raw)

if not (0x400 < len(raw) <= 0x10000 and stack == 0x10087fe0 and reset & 1 and 0x400 <= (reset & ~1) < hackrf.named['.text'][5]):
    raise ValueError('invalid HackRF RAM image/reset vectors')
if symbols['_ebss'][0] > 0x10086000 or symbols['_data'][0] != 0x10080000:
    raise ValueError('HackRF data/stack layout changed')
if subprocess.check_output([tool('nm'), '-u', str(hackrf_elf)], text=True).strip():
    raise ValueError('unresolved HackRF symbols')

hot = firmware_hot_end(args.firmware, tool('nm'))
build_id = Elf(args.firmware).build_id()
archives = [args.firmware.parent / 'lacon/liblacon.a', args.firmware.parent / 'lacon/liblacon_extra.a']
exports = out / 'kernel-symbols.S'
export(args.firmware, archive_symbols(tool('nm'), archives), exports)
run(tool('gcc'), '-mcpu=cortex-m0', '-mthumb', '-mfloat-abi=soft', '-c', exports, '-o', out / 'imports.o')

(out / 'app.ld').write_text((ROOT / 'apps/hello/app.ld.in').read_text().replace('@HOT_END@', hex(hot)))

# As in existing apps, borrow the resident Lacon allocator/runtime; no C++ startup.

run(tool('g++'), '-std=c++17', '-mcpu=cortex-m0', '-mthumb', '-mfloat-abi=soft',
    '-Os', '-ffreestanding', '-fno-exceptions', '-fno-rtti', '-fno-unwind-tables',
    '-fno-asynchronous-unwind-tables', '-ffunction-sections', '-fdata-sections',
    '-DLACON_USE_FREETYPE=0', '-DLACON_USE_PNG=0', '-I', ROOT / 'lacon/src',
    '-I', ROOT / 'lacon/extra', '-I', ROOT, '-Wall', '-Wextra', '-Wpedantic',
    '-nostdlib', APP / 'main.cpp', APP / 'handoff.S', out / 'imports.o',
    '-T', out / 'app.ld', '-Wl,--gc-sections,-z,noexecstack,-Map=' + str(out / 'launcher.map'),
    '-o', out / 'launcher.elf')
launcher = Elf(out / 'launcher.elf')
launch_symbols = launcher.symbols()

if launcher.named['.data'][5] or launcher.named['.bss'][5]:
    raise ValueError('launcher unexpectedly needs data/BSS segments')

run(tool('objcopy'), '-O', 'binary', '--only-section=.code', out / 'launcher.elf', out / 'launcher.bin')

# Keep the original shadow-linked image intact, including .data load bytes and
# M0 image. Upstream reset_handler copies .data/clears .bss after core takeover.
# dsp_entry is the physical alias of reset_handler, never called via DSP Start.

manifest = dict(entry=launch_symbols['app_entry'][0] | 1,
                stack_begin=launch_symbols['__app_stack_begin'][0], stack_end=launch_symbols['__app_stack_end'][0],
                dsp_entry=0x10000000 + reset, dsp_stack_begin=0x10086000, dsp_stack_end=0x10088000,
                segments=[dict(file='launcher.bin', address=hot, memory_size=(out / 'launcher.bin').stat().st_size, flags=1),
                          dict(file='hackrf-ram.bin', address=0x10000000, memory_size=len(raw), flags=3)])

(out / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')

candidate = out / 'candidate.app'
candidate.write_bytes(pack(manifest, out, hot, build_id))

run(args.validator.resolve(), candidate, hex(hot), build_id.hex())
run(sys.executable, ROOT / 'tools/check_app_exports.py', '--firmware', args.firmware,
    '--imports', out / 'imports.o', '--app', out / 'launcher.elf', '--image', candidate,
    '--validator', args.validator, '--nm', tool('nm'), '--archive', archives[0], '--archive', archives[1])
run(sys.executable, ROOT / 'tools/test_hackrf_app.py', '--launcher', out / 'launcher.elf',
    '--hackrf', hackrf_elf, '--image', candidate)
candidate.replace(out.parent / 'hackrf.app')
run(tool('size'), '-A', out / 'launcher.elf')

print(f'{out.parent / "hackrf.app"}: {(out.parent / "hackrf.app").stat().st_size} bytes; reset to return to PortaOS')
