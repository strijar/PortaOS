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

ROOT = Path(__file__).resolve().parents[1]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--reference', type=Path, default=ROOT.parent / 'portapack-mayhem.strijar/firmware/baseband/dmr')
p.add_argument('--libdmr', type=Path, default=ROOT.parent / 'DMR/libdmr-wip')
p.add_argument('--toolchain', type=Path, default=Path.home() / 'toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin')
a = p.parse_args()
out = ROOT / 'build/dmr_phy'
out.mkdir(parents=True, exist_ok=True)
flags = ['-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-UNDEBUG']
sources = ['src/burst.c'] + ['src/phy/' + name + '.c' for name in
                           ('rx', 'discriminator', 'matched_filter', 'sync', 'sync_detector')]
for name, base in [('port', ROOT / 'apps/dmr_voice/phy'), ('reference', a.reference)]:
    subprocess.run(['cc', *flags, *(['-DREFERENCE'] if name == 'reference' else []),
                    '-I' + str(base / 'include'), '-I' + str(base / 'src'),
                    str(ROOT / 'tools/dmr_phy/check.c'),
                    *[str(base / src) for src in sources], '-lm', '-o', str(out / name)], check=True)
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
    results = [subprocess.check_output([str(out / exe), str(iq)], text=True, timeout=30)
               for exe in ('port', 'reference')]
    assert results[0] == results[1], 'Port differs from original Mayhem'
    index, slot, kind, dibits = results[0].strip().split()
    expected = metadata['expected']
    assert int(index) == expected['first_sample_index_19200']
    assert slot == '1' and kind == '1' and dibits == expected['dibits']
    payload = dibits[:54] + dibits[78:]  # Remove the 48-bit sync field.
    channel_frames.extend(int(payload, 4).to_bytes(27, 'big'))
    fixtures.append((iq, dibits))
    print(f'{name}: all 132 dibits match Mayhem and recorded fixture; first sample {index}')
frame_source = (ROOT / 'apps/dmr_voice/frames.hpp').read_text()
known_frames = bytes(int(value, 16) for value in re.findall(r'0x([0-9a-fA-F]{2})', frame_source))
assert bytes(channel_frames) == known_frames, 'IQ bursts differ from existing FEC/PCM fixtures'
print('PHY: six extracted channel frames match the existing FEC/PCM oracle')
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
base = ROOT / 'apps/dmr_voice/phy'
armflags = ['-std=c11', '-Os', '-mcpu=cortex-m4', '-mthumb', '-mfpu=fpv4-sp-d16',
            '-mfloat-abi=hard', '-ffunction-sections', '-fdata-sections',
            '-I' + str(base / 'include'), '-I' + str(base / 'src'), '-I' + str(out)]
objects = []
for src in [ROOT / 'tools/dmr_phy/m4.c', ROOT / 'tools/dmr_oracle/startup.S',
            *[base / src for src in sources]]:
    obj = out / (src.name + '.o')
    subprocess.run([str(a.toolchain / 'arm-none-eabi-gcc'), *armflags,
                    '-c', str(src), '-o', str(obj)], check=True)
    objects.append(str(obj))
elf = out / 'phy.elf'
subprocess.run([str(a.toolchain / 'arm-none-eabi-gcc'), *armflags, '-nostdlib',
                '-T' + str(ROOT / 'tools/dmr_oracle/oracle.ld'), *objects,
                '-Wl,--gc-sections,-z,noexecstack', '-lm', '-lc', '-lgcc',
                '-o', str(elf)], check=True)
subprocess.run(['qemu-system-arm', '-M', 'mps2-an386', '-cpu', 'cortex-m4',
                '-nographic', '-semihosting-config', 'enable=on,target=native',
                '-kernel', str(elf)], check=True, timeout=30)
print('Cortex-M4 QEMU: both IQ fixtures, all dibits/positions, reset/restart OK')
subprocess.run([str(a.toolchain / 'arm-none-eabi-size'), str(elf)], check=True)
