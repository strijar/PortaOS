#!/usr/bin/env python3
"""Compare caller-owned PHY with local Mayhem on real, channelized HackRF IQ.

External reference/frontend/CS8 files are read-only; outputs stay in build/.
Requires a host C compiler and the local liquid-dsp development library.
"""
import argparse
import hashlib
import json
import re
from pathlib import Path
import subprocess
import struct
import cmsis_dsp

ROOT = Path(__file__).resolve().parents[1]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--reference', type=Path, default=ROOT.parent / 'portapack-mayhem.strijar/firmware/baseband/dmr')
p.add_argument('--libdmr', type=Path, default=ROOT.parent / 'DMR/libdmr-wip')
p.add_argument('--toolchain', type=Path, default=Path.home() / 'toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin')
baseline_options = p.add_mutually_exclusive_group()
baseline_options.add_argument('--baseline-ref', help='Compare against PHY sources from this local git revision')
baseline_options.add_argument('--baseline-dir', type=Path, help='Compare against a saved PHY source directory')
p.add_argument('--qemu', default='qemu-system-arm', help='QEMU with mps2-an386 support')
a = p.parse_args()
out = ROOT / 'build/dmr_phy'
out.mkdir(parents=True, exist_ok=True)
flags = ['-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-UNDEBUG']
sources = ['src/burst.c'] + ['src/phy/' + name + '.c' for name in
                           ('rx', 'discriminator', 'matched_filter', 'sync', 'sync_detector')]
variants = [('port', ROOT / 'apps/dmr_voice/phy'), ('reference', a.reference)]


def host_executable(name):
    # Keep port/reference names used by test_dmr_frontend.py.
    return out / ('baseline-host' if name == 'baseline' else name)


if a.baseline_ref:
    baseline = out / 'baseline-src'
    prefix = 'apps/dmr_voice/phy/'
    paths = subprocess.check_output(['git', 'ls-tree', '-r', '--name-only',
                                     a.baseline_ref, '--', prefix], cwd=ROOT, text=True)
    for path in paths.splitlines():
        target = baseline / path[len(prefix):]
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(subprocess.check_output(['git', 'show', a.baseline_ref + ':' + path], cwd=ROOT))
    variants.append(('baseline', baseline))
elif a.baseline_dir:
    variants.append(('baseline', a.baseline_dir.resolve()))
host_cmsis = cmsis_dsp.compile_objects('cc', flags, out, arm=False)
for name, base in variants:
    subprocess.run(['cc', *flags, *(['-DREFERENCE'] if name == 'reference' else []),
                    *(cmsis_dsp.flags(False) if name != 'reference' else []),
                    '-I' + str(base / 'include'), '-I' + str(base / 'src'),
                    str(ROOT / 'tools/dmr_phy/check.c'),
                    *[str(base / src) for src in sources],
                    *(host_cmsis if name != 'reference' else []), '-lm', '-o', str(host_executable(name))], check=True)
    if name != 'reference':
        check = out / (name + '-discriminator')
        subprocess.run(['cc', *flags, *cmsis_dsp.flags(False), '-DDISCRIMINATOR_HOST',
                        '-I' + str(base / 'src'), str(ROOT / 'tools/dmr_phy/discriminator_check.c'),
                        str(base / 'src/phy/discriminator.c'), *host_cmsis,
                        '-lm', '-o', str(check)], check=True)
        subprocess.run([str(check)], check=True)
subprocess.run(['cc', *flags, '-I' + str(a.libdmr / 'tools'), '-I/usr/local/include',
                str(ROOT / 'tools/dmr_phy/frontend.c'), str(a.libdmr / 'tools/hackrf_frontend.c'),
                '-L/usr/local/lib', '-Wl,-rpath,/usr/local/lib', '-lliquid', '-lm',
                '-o', str(out / 'frontend')], check=True)
fixtures = []
channel_frames = bytearray()
for name, checksum in [
        ('hackrf_ms_voice_01', '4e6881d2aba96c9c3b71ebd77c8c74a4e6e2cf2693ede716f4c93b308724d138'),
        ('hackrf_ms_voice_low_01', '851a3a06f7eebe543e66c9e69a9790076cee553bce266e6ec2637ec1cbe2f0b6')]:
    raw = a.libdmr / 'tests/vectors' / (name + '.cs8')
    metadata = json.loads(raw.with_suffix('.json').read_text())
    assert hashlib.sha256(raw.read_bytes()).hexdigest() == checksum
    assert metadata['sample_rate_hz'] == 2000000 and metadata['channel_offset_hz'] == 18750
    iq = out / (name + '.cf32')
    subprocess.run([str(out / 'frontend'), str(raw), str(iq)], check=True)
    results = [subprocess.check_output([str(host_executable(exe)), str(iq)], text=True, timeout=30)
               for exe, _ in variants]
    assert all(result == results[0] for result in results), 'PHY differs from reference/baseline'
    index, slot, kind, dibits = results[0].strip().split()
    expected = metadata['expected']
    assert int(index) == expected['first_sample_index_19200']
    assert slot == '1' and kind == '1' and dibits == expected['dibits']
    payload = dibits[:54] + dibits[78:]  # Remove the 48-bit sync field.
    channel_frames.extend(int(payload, 4).to_bytes(27, 'big'))
    fixtures.append((iq, dibits))
    print(f'{name}: all 132 dibits match Mayhem and recorded fixture; first sample {index}')
# The old firmware frames.hpp fixture was removed. Keep extracted channel
# frames as a test artifact; dibits above are checked against recording metadata.
(out / 'channel_frames.bin').write_bytes(channel_frames)
print('PHY: both recordings, chunk boundaries, reset/reacquisition, NaN/Inf gaps and silence OK')

# Generated fixtures live only in build; the firmware does not gain large IQ tables.
with (out / 'fixtures.h').open('w') as header:
    header.write('static const char expected[2][133] = {\n')
    for _, dibits in fixtures:
        header.write('"' + dibits + '",\n')
    header.write('};\n')
    for index, (iq, _) in enumerate(fixtures):
        header.write(f'static const float iq{index}[][2] = {{\n')
        for i, q in struct.iter_unpack('<ff', iq.read_bytes()):
            header.write('{' + i.hex() + 'f,' + q.hex() + 'f},\n')
        header.write('};\n')
timings = {}
for name, base in variants:
    if name == 'reference':
        continue
    armflags = ['-std=c11', '-O2', '-mcpu=cortex-m4', '-mthumb', '-mfpu=fpv4-sp-d16',
                '-mfloat-abi=hard', '-ffunction-sections', '-fdata-sections',
                '-I' + str(base / 'include'), '-I' + str(base / 'src'), '-I' + str(out)]
    objects = []
    if name != 'reference':
        armflags += cmsis_dsp.flags()
        objects += cmsis_dsp.compile_objects(a.toolchain / 'arm-none-eabi-gcc', armflags, out)
    for src in [ROOT / 'tools/dmr_phy/m4.c', ROOT / 'tools/dmr_phy/discriminator_check.c',
                ROOT / 'tools/dmr_oracle/startup.S',
                *[base / src for src in sources]]:
        obj = out / (name + '-' + src.name + '.o')
        subprocess.run([str(a.toolchain / 'arm-none-eabi-gcc'), *armflags,
                        '-c', str(src), '-o', str(obj)], check=True)
        objects.append(str(obj))
    elf = out / (name + '.elf')
    subprocess.run([str(a.toolchain / 'arm-none-eabi-gcc'), *armflags, '-nostdlib',
                    '-T' + str(ROOT / 'tools/dmr_oracle/oracle.ld'), *objects,
                    '-Wl,--gc-sections,-z,noexecstack', '-lm', '-lc', '-lgcc',
                    '-o', str(elf)], check=True)
    result = subprocess.run([a.qemu, '-M', 'mps2-an386', '-cpu', 'cortex-m4',
                    '-icount', 'shift=0,align=off,sleep=off',
                    '-nographic', '-semihosting-config', 'enable=on,target=native',
                    '-kernel', str(elf)], capture_output=True, text=True, timeout=60)
    output = result.stdout + result.stderr
    assert result.returncode == 0, f'{name}: QEMU exit {result.returncode}\n{output}'
    timings[name] = {key: int(value) for key, value in re.findall(r'(FIR\d+|DISC|PHY)=(\d+)', output)}
    assert len(timings[name]) == 5 and all(timings[name].values()), output
    print(name + ': ' + output.strip())
    print('Cortex-M4 QEMU: RRC numerical checks, IQ dibits/positions, reset/restart OK')
    subprocess.run([str(a.toolchain / 'arm-none-eabi-size'), str(elf)], check=True)
if 'baseline' in timings:
    for key, before in timings['baseline'].items():
        after = timings['port'][key]
        print(f'{key}: {before} -> {after} emulated SysTick ticks ({(after / before - 1) * 100:+.2f}%)')
        assert after <= before + 1, f'{key}: emulated instruction-work regression'
    print('QEMU icount estimates instruction work, NOT LPC4320 cycles or real-time throughput.')
(out / 'timings.json').write_text(json.dumps(timings, indent=2) + '\n')
