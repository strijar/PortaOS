#!/usr/bin/env python3
"""Build the freestanding ABI-2 dual-core DMR app against the current firmware layout."""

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
out = args.firmware.parent / 'apps/dmr_voice'
out.mkdir(parents=True, exist_ok=True)
script = (ROOT / 'apps/hello/app.ld.in').read_text().replace('@HOT_END@', hex(hot))
(out / 'app.ld').write_text(script)

# GUI allocations use the resident M0 allocator; no separate app C++ runtime.

run(tool('g++'), '-std=c++17', '-mcpu=cortex-m0', '-mthumb',
    '-mfloat-abi=soft', '-Os', '-ffreestanding', '-fno-exceptions', '-fno-rtti',
    '-fno-unwind-tables', '-fno-asynchronous-unwind-tables', '-ffunction-sections',
    '-fdata-sections', '-DLACON_USE_FREETYPE=0', '-DLACON_USE_PNG=0', '-I', ROOT / 'lacon/src', '-I', ROOT / 'lacon/extra', '-Wall', '-Wextra', '-Wpedantic', '-nostdlib', '-I', ROOT,
    ROOT / 'apps/dmr_voice/main.cpp', '-T', out / 'app.ld', exports.with_suffix('.o'),
    '-Wl,--gc-sections,-Map=' + str(out / 'dmr.map'), '-lgcc', '-o', out / 'dmr.elf')

symbols = {}

for line in subprocess.check_output([tool('nm'), '-n', str(out / 'dmr.elf')], text=True).splitlines():
    fields = line.split()
    if len(fields) == 3:
        symbols[fields[2]] = int(fields[0], 16)

run(tool('objcopy'), '-O', 'binary', '--only-section=.code', out / 'dmr.elf', out / 'code.bin')
run(tool('objcopy'), '-O', 'binary', '--only-section=.data', out / 'dmr.elf', out / 'data.bin')

manifest = dict(entry=symbols['app_entry'] | 1,
                stack_begin=symbols['__app_stack_begin'], stack_end=symbols['__app_stack_end'],
                segments=[dict(file='code.bin', address=hot, memory_size=(out / 'code.bin').stat().st_size, flags=1),
                          dict(file='data.bin', address=0x2000b000, memory_size=symbols['__app_data_end'] - 0x2000b000)])

# M4 is independently linked; no M0 C++ symbols or constructors cross cores.
flags = ['-mcpu=cortex-m4', '-mthumb', '-mfpu=fpv4-sp-d16', '-mfloat-abi=hard',
         '-Os', '-ffunction-sections', '-fdata-sections', '-fno-unwind-tables',
         '-fno-asynchronous-unwind-tables', '-I'+str(ROOT), '-I'+str(ROOT/'apps/dmr_voice/phy/include'), '-I'+str(ROOT/'apps/dmr_voice/phy/src'), '-Wa,-I'+str(ROOT)]
objects = []
for name in ['dsp.cpp', 'vocoder/decoder.cpp', 'vocoder/vocoder_rx.S',
             'vocoder/vocoder_common.S', 'ambe_fec.c', 'pipeline.cpp', 'live_rx.cpp', 'iq_test.cpp', 'iq_fixture.S', 'frontend.cpp', 'call_info.cpp', 'receiver.c', 'phy/src/burst.c', 'phy/src/data.c', 'phy/src/embedded.c', 'phy/src/voice.c', 'phy/src/phy/rx.c', 'phy/src/phy/discriminator.c', 'phy/src/phy/matched_filter.c', 'phy/src/phy/sync.c', 'phy/src/phy/sync_detector.c']:
    source = ROOT / 'apps/dmr_voice' / name
    obj = out / (source.name + '.o')
    compiler = tool('gcc') if source.suffix == '.c' else tool('g++')
    extra = [] if source.suffix in ('.c', '.S') else ['-std=c++17', '-fno-exceptions', '-fno-rtti']
    # Optimize the high-rate decimator for speed; keep the rest size-optimized.
    if name == 'frontend.cpp':
        extra += ['-O3']
    run(compiler, *flags, *extra, '-c', source, '-o', obj)
    objects.append(obj)
run(tool('g++'), *flags, '-nostdlib', '-T', ROOT/'apps/dmr_voice/dsp.ld',
    *objects, '-Wl,--gc-sections,-z,noexecstack,-Map='+str(out/'dsp.map'), '-lm', '-lc', '-lgcc', '-o', out/'dsp.elf')
dsp_elf = Elf(out/'dsp.elf')
for name, section in dsp_elf.named.items():
    if section[2] & 2 and section[5] and name not in ('.code', '.data', '.bss'):
        raise ValueError(f'unpacked DSP section: {name}')
    if section[1] in (4, 9) and section[5]:
        raise ValueError('DSP payload must be fully linked, without relocations')
if subprocess.check_output([tool('nm'), '-u', str(out/'dsp.elf')], text=True).strip():
    raise ValueError('unresolved DSP symbols')
dsp_symbols = dsp_elf.symbols()
run(tool('objcopy'), '-O', 'binary', '--only-section=.code', out/'dsp.elf', out/'dsp-code.bin')
run(tool('objcopy'), '-O', 'binary', '--only-section=.data', out/'dsp.elf', out/'dsp-data.bin')
manifest.update(dsp_entry=dsp_symbols['dsp_entry'][0], dsp_stack_begin=0x10088000, dsp_stack_end=0x1008a000)
manifest['segments'] += [dict(file='dsp-code.bin', address=0x10000000, memory_size=(out/'dsp-code.bin').stat().st_size, flags=3),
                         dict(file='dsp-data.bin', address=0x10080000, memory_size=dsp_symbols['__app_data_end'][0]-0x10080000, flags=2)]
run(tool('size'), '-A', out/'dsp.elf')

manifest['segments'] = [segment for segment in manifest['segments'] if segment['memory_size']]

(out / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
candidate = out / 'candidate.app'
candidate.write_bytes(pack(manifest, out, hot, build_id))
run(args.validator.resolve(), candidate, hex(hot), build_id.hex())

# Keep one deployable dmr_voice.app; ELF/raw segments above are analysis/build inputs.

run(sys.executable, ROOT / 'tools/check_app_exports.py', '--firmware', args.firmware,
    '--imports', exports.with_suffix('.o'), '--app', out / 'dmr.elf', '--image', candidate,
    '--validator', args.validator, '--nm', tool('nm'), '--archive', args.firmware.parent / 'lacon/liblacon.a',
    '--archive', args.firmware.parent / 'lacon/liblacon_extra.a')
candidate.replace(out.parent / 'dmr_voice.app')
run(tool('size'), '-A', out / 'dmr.elf')
print(f'{out.parent / "dmr_voice.app"}: {(out.parent / "dmr_voice.app").stat().st_size} bytes, expected result 42')
