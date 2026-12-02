#!/usr/bin/env python3
"""Build LC fixtures using local encoders; exercise call state on host and M4."""
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
lib = root.parent / 'DMR/libdmr-wip'
ref = root.parent / 'portapack-mayhem.strijar/firmware/baseband/dmr'
port = root / 'apps/dmr_voice/phy'
out = root / 'build/dmr_call'
out.mkdir(parents=True, exist_ok=True)
tc = Path.home() / 'toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin'
subprocess.run(['cc', '-std=c11', '-O2', '-UNDEBUG', '-ffunction-sections', '-fdata-sections',
                '-I' + str(lib / 'include'), '-I' + str(lib / 'src'), '-I/usr/local/include',
                str(root / 'tools/dmr_call/fixtures.c'),
                *[str(lib / src) for src in ['src/data.c', 'src/embedded.c', 'src/burst.c', 'src/phy/tx.c', 'src/phy/sync.c']],
                '-Wl,--gc-sections', '-L/usr/local/lib', '-Wl,-rpath,/usr/local/lib', '-lliquid', '-lm',
                '-o', str(out / 'fixtures')], check=True)
(out / 'fixtures.hpp').write_bytes(subprocess.check_output([str(out / 'fixtures')]))
for mode, base in [('host', port), ('reference', ref), ('m4', port)]:
    arm = mode == 'm4'
    flags = ['-Os', '-ffunction-sections', '-fdata-sections', '-Wall', '-Wextra',
             '-I' + str(root), '-I' + str(out), '-I' + str(base / 'include'), '-I' + str(ref)]
    if arm:
        flags += ['-mcpu=cortex-m4', '-mthumb', '-mfpu=fpv4-sp-d16', '-mfloat-abi=hard', '-DM4']
    objects = []
    sources = [base / 'src/data.c', base / 'src/embedded.c', base / 'src/burst.c',
               ref / 'call_info.cpp', root / 'apps/dmr_voice/call_info.cpp', root / 'tools/dmr_call/check.cpp']
    if arm:
        sources.append(root / 'tools/dmr_oracle/startup.S')
    for src in sources:
        cxx = src.suffix == '.cpp'
        compiler = str(tc / ('arm-none-eabi-g++' if cxx else 'arm-none-eabi-gcc')) if arm else ('c++' if cxx else 'cc')
        options = ['-std=c++17'] if cxx else ['-std=c11']
        if arm and cxx:
            options += ['-fno-exceptions', '-fno-rtti']
        obj = out / (mode + '-' + str(len(objects)) + '-' + src.name + '.o')
        subprocess.run([compiler, *flags, *options, '-c', str(src), '-o', str(obj)], check=True)
        objects.append(str(obj))
    exe = out / (mode + ('.elf' if arm else ''))
    extra = ['-nostdlib', '-T' + str(root / 'tools/dmr_oracle/oracle.ld')] if arm else []
    subprocess.run([str(tc / 'arm-none-eabi-g++') if arm else 'c++', *flags, *extra, *objects,
                    '-Wl,--gc-sections,-z,noexecstack', *(['-lc', '-lgcc'] if arm else []), '-o', str(exe)], check=True)
    if arm:
        subprocess.run(['qemu-system-arm', '-M', 'mps2-an386', '-cpu', 'cortex-m4', '-nographic',
                        '-semihosting-config', 'enable=on,target=native', '-kernel', str(exe)], check=True, timeout=30)
        subprocess.run([str(tc / 'arm-none-eabi-size'), str(exe)], check=True)
    else:
        subprocess.run([str(exe)], check=True)
    print(mode + ': CallInfo equals actual Mayhem: header/embedded/corruption/select/reset OK')
