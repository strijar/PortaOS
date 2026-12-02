#!/usr/bin/env python3
"""Bit-exact fixed DMR frontend vs original Mayhem under Cortex-M4 QEMU."""
from pathlib import Path
import subprocess
import sys
import hashlib
import json
import numpy as np
from scipy.signal import resample_poly

root = Path(__file__).resolve().parents[1]
ref = root.parent / 'portapack-mayhem.strijar/firmware'
out = root / 'build/dmr_frontend'
out.mkdir(parents=True, exist_ok=True)
tc = Path.home() / 'toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin'
vectors = root.parent / 'DMR/libdmr-wip/tests/vectors'
names = ['hackrf_ms_voice_01', 'hackrf_ms_voice_low_01']
checksums = ['4e6881d2aba96c9c3b71ebd77c8c74a4e6e2cf2693ede716f4c93b308724d138',
             '851a3a06f7eebe543e66c9e69a9790076cee553bce266e6ec2637ec1cbe2f0b6']
for name, checksum in zip(names, checksums):
    data = (vectors / (name + '.cs8')).read_bytes()
    assert hashlib.sha256(data).hexdigest() == checksum
    raw = np.frombuffer(data, np.int8).reshape(-1, 2).astype(np.float64)
    baseband = (raw[:, 0] + 1j * raw[:, 1]) * np.exp(-2j * np.pi * 18750 * np.arange(len(raw)) / 2000000)
    resampled = resample_poly(baseband, 768, 625)
    shifted = resampled * np.array([1, 1j, -1, -1j])[np.arange(len(resampled)) % 4]
    quantized = np.clip(np.rint(np.column_stack((shifted.real, shifted.imag)) * 0.8), -128, 127).astype(np.int8)
    assert quantized.shape == (196608, 2)
    (out / (name + '.cs8')).write_bytes(quantized.tobytes())
with (out / 'fixture_paths.hpp').open('w') as header:
    header.write('#pragma once\n\n')
    for key, suffix in [('fixture_paths', '.cs8'), ('output_paths', '.cf32')]:
        header.write('constexpr const char* ' + key + '[] = {\n')
        for name in names:
            header.write('    ' + json.dumps(str(out / (name + suffix))) + ',\n')
        header.write('};\n\n')
local = [root / 'tools/dmr_frontend/check.cpp', root / 'apps/dmr_voice/frontend.cpp']
subprocess.run(['c++', '-std=c++17', '-O2', '-Wall', '-Wextra', '-Werror', '-I' + str(root), '-I' + str(out),
                *map(str, local), '-o', str(out / 'host')], check=True)
host = subprocess.check_output([str(out / 'host')], text=True)
flags = ['-std=c++17', '-Os', '-mcpu=cortex-m4', '-mthumb', '-mfpu=fpv4-sp-d16',
         '-mfloat-abi=hard', '-ffunction-sections', '-fdata-sections',
         '-fno-exceptions', '-fno-rtti', '-DREFERENCE', '-DLPC43XX_M4',
         '-I' + str(root), '-I' + str(out), '-I' + str(root / 'tools/dmr_frontend')]
for directory in ['baseband', 'common', 'chibios/os/ports/common/ARMCMx/CMSIS/include',
                  'chibios-portapack/os/hal/platforms/LPC43xx_M4',
                  'chibios-portapack/os/hal/platforms/LPC43xx']:
    flags.append('-I' + str(ref / directory))
objects = []
for src in [*local, ref / 'baseband/dsp_decimate.cpp', root / 'tools/dmr_oracle/startup.S']:
    obj = out / (src.name + '.o')
    optimization = ['-O3'] if src == root/'apps/dmr_voice/frontend.cpp' else []
    subprocess.run([str(tc / 'arm-none-eabi-g++'), *flags, *optimization, '-c', str(src), '-o', str(obj)], check=True)
    objects.append(str(obj))
elf = out / 'frontend.elf'
subprocess.run([str(tc / 'arm-none-eabi-g++'), *flags, '-nostdlib',
                '-T' + str(root / 'tools/dmr_oracle/oracle.ld'), *objects,
                '-Wl,--gc-sections,-z,noexecstack', '-lc', '-lgcc', '-o', str(elf)], check=True)
result = subprocess.run(['qemu-system-arm', '-M', 'mps2-an386', '-cpu', 'cortex-m4',
                         '-nographic', '-semihosting-config', 'enable=on,target=native',
                         '-kernel', str(elf)], capture_output=True, text=True, timeout=60, check=True)
assert host == result.stdout + result.stderr, result
print('Frontend: host scalar == M4 SIMD == original Mayhem; zero/random/rails/Fs4/impulse, restart OK')
subprocess.run([str(tc / 'arm-none-eabi-size'), str(elf)], check=True)

subprocess.run([sys.executable, str(root / 'tools/test_dmr_phy.py')], check=True)
for name in names:
    iq = out / (name + '.cf32')
    results = [subprocess.check_output([str(root / 'build/dmr_phy' / exe), str(iq)], text=True)
               for exe in ('port', 'reference')]
    assert results[0] == results[1]
    expected = json.loads((vectors / (name + '.json')).read_text())['expected']['dibits']
    index, slot, kind, dibits = results[0].strip().split()
    assert slot == '1' and kind == '1' and dibits == expected
    print(f'{name}: 2.4576 MHz frontend -> PHY, all 132 dibits match; first sample {index}')

# Device fixture is the first frontend output packed as little-endian IQ16.
channel = np.fromfile(out / (names[0] + '.cf32'), dtype='<f4')
assert np.all(channel == np.rint(channel)) and np.all(np.abs(channel) <= 32768)
assert channel.astype('<i2').tobytes() == (root / 'apps/dmr_voice/iq_fixture.iq16').read_bytes()
