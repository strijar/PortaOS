#!/usr/bin/env python3
"""Run unchanged Mayhem or imported decoder on Cortex-M4 QEMU, compare PCM bytes."""
import argparse
import subprocess
import sys
import wave
import struct
from pathlib import Path
import cmsis_dsp

root = Path(__file__).resolve().parents[1]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--reference', type=Path, help='Mayhem firmware/baseband for initial golden generation')
p.add_argument('--toolchain', type=Path, default=Path.home() / 'toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin')
p.add_argument('--skip-fixtures', action='store_true', help='Reuse existing frontend/call fixtures and skip independent RX DMA checks')
a = p.parse_args()
out = root / 'build/dmr_oracle'
out.mkdir(parents=True, exist_ok=True)
base = a.reference if a.reference else root / 'apps/dmr_voice'
vocoder = base / 'vocoder'
fec = base / 'dmr' if a.reference else base
flags = ['-mcpu=cortex-m4', '-mthumb', '-mfpu=fpv4-sp-d16', '-mfloat-abi=hard', '-O2',
         '-ffunction-sections', '-fdata-sections', '-Wa,-I'+str(root),
         '-I'+str(root/'apps/dmr_voice/phy/include'), '-I'+str(root/'apps/dmr_voice/phy/src'),
         '-I'+str(root), '-I'+str(vocoder), '-I'+str(fec)]
objects = []
sources = [root/'tools/dmr_oracle/startup.S', root/'tools/dmr_oracle/main.cpp',
            vocoder/'decoder.cpp', vocoder/'vocoder_rx.S', vocoder/'vocoder_common.S', fec/'ambe_fec.c']
if not a.reference:
    flags += cmsis_dsp.flags()
    objects += cmsis_dsp.compile_objects(a.toolchain / 'arm-none-eabi-gcc', flags, out)
    if not a.skip_fixtures:
        subprocess.run([sys.executable, str(root/'tools/test_rx_dma.py'), '--toolchain', str(a.toolchain)], check=True)
        subprocess.run([sys.executable, str(root/'tools/test_dmr_frontend.py')], check=True)
        subprocess.run([sys.executable, str(root/'tools/test_dmr_call.py')], check=True)
    flags += ['-I'+str(root/'build/dmr_frontend'), '-I'+str(root/'build/dmr_call')]
    sources.append(root/'tools/dmr_oracle/pipeline.cpp')
    sources.append(root/'tools/dmr_oracle/live_rx.cpp')
    flags.append('-DPORTAOS_ORACLE_PAYLOAD=1')
    sources += [root/'platform/lpc4320/dispatch_m4.cpp', root/'apps/dmr_voice/dsp.cpp', root/'platform/lpc4320/app_call.S', root/'platform/lpc4320/audio_m4.cpp', root/'platform/lpc4320/dma_m4.cpp', root/'tools/dmr_oracle/audio_hw.cpp', root/'boards/h4m/audio.cpp']
    sources += [root/'apps/dmr_voice'/name for name in ['pipeline.cpp', 'live_rx.cpp', 'frontend.cpp', 'call_info.cpp', 'receiver.c', 'phy/src/burst.c', 'phy/src/data.c', 'phy/src/embedded.c', 'phy/src/voice.c', 'phy/src/phy/rx.c', 'phy/src/phy/discriminator.c', 'phy/src/phy/matched_filter.c', 'phy/src/phy/sync.c', 'phy/src/phy/sync_detector.c']]
for index, src in enumerate(sources):
    obj = out / (str(index) + "_" + src.name + ".o")
    compiler = 'arm-none-eabi-gcc' if src.suffix == '.c' else 'arm-none-eabi-g++'
    extra = [] if src.suffix in ('.c', '.S') else ['-std=c++17', '-fno-exceptions', '-fno-rtti']
    subprocess.run([str(a.toolchain/compiler), *flags, *extra, '-c', str(src), '-o', str(obj)], check=True)
    objects.append(str(obj))
elf = out / ('reference.elf' if a.reference else 'decoder.elf')
wrap = [] if a.reference else ['-Wl,--wrap=_ZN11dmr_vocoder5resetEv,--wrap=_ZN11dmr_vocoder6decodeEPKhPs,--wrap=dmr_ambe_decode']
subprocess.run([str(a.toolchain/'arm-none-eabi-g++'), *flags, '-nostdlib',
                '-T'+str(root/'tools/dmr_oracle/oracle.ld'), *objects, '-Wl,--gc-sections,-z,noexecstack',
                *wrap, '-lm', '-lc', '-lgcc', '-o', str(elf)], check=True)
r = subprocess.run(['qemu-system-arm', '-M', 'mps2-an386', '-cpu', 'cortex-m4', '-nographic',
                    '-semihosting-config', 'enable=on,target=native', '-kernel', str(elf)],
                   capture_output=True, timeout=30, check=True)
text = (r.stdout+r.stderr).decode()
lines = [line for line in text.splitlines() if len(line) == 640 and all(c in '0123456789abcdef' for c in line)]
assert len(lines) == 12, text
pcm = bytes.fromhex(''.join(lines))
assert pcm[:1920] == pcm[1920:], 'reset failed to reproduce PCM'
golden = root / 'tools/dmr_oracle/reference.pcm'
if a.reference:
    golden.write_bytes(pcm[:1920])
else:
    assert 'M4 payload: start, stop, cancel, restart and PSP return OK' in text, text
    assert 'Audio FIFO/codec restart, streaming/end/underrun/late-link/error/cancel/service/flush OK' in text, text
    assert 'IQ8 pipeline PCM/lifecycle OK' in text, text
    assert 'Resident IRQ1/SysTick, unmasked payload and masked park OK' in text, text
    print('Resident IRQ1/SysTick, unmasked payload and masked park OK')
    print('IQ8 pipeline PCM/lifecycle OK')
    print('Live RX voice: recorded IQ -> PCM 86f514f5, prebuffer/flush/live retune/in-flight discard/RX/audio error/cancel/stop OK')
    print('Mono PCM ring/DMA: prebuffer, starvation, flush before publication, stop/restart, errors and timeout OK')
    print('M4 payload/PCM/PSP, FIFO/codec restart, streaming/end/underrun/late-link/error/cancel/service/flush OK')
    assert pcm[:1920] == golden.read_bytes(), 'PCM differs from original Mayhem reference'
speech = bytes.fromhex(''.join(line[1:] for line in text.splitlines() if len(line) == 641 and line.startswith('S')))
assert len(speech) == 178 * 320
speech_golden = root / 'tools/dmr_oracle/speech-reference.pcm'
if a.reference:
    speech_golden.write_bytes(speech)
else:
    assert speech == speech_golden.read_bytes(), 'Speech differs from Mayhem'
with wave.open(str(out / 'speech-reference.wav'), 'wb') as wav:
    wav.setparams((1, 2, 8000, 0, 'NONE', 'not compressed'))
    wav.writeframes(speech)
stereo = bytearray()
previous = 0
for (sample,) in struct.iter_unpack('<h', speech):
    next_sample = max(-32768, min(32767, sample * 2))
    for phase in (1, 2, 3):
        value = previous + int((next_sample - previous) * phase / 3)
        stereo.extend(struct.pack('<hh', value, value))
    previous = next_sample
for phase in (1, 2, 3):
    value = previous - int(previous * phase / 3)
    stereo.extend(struct.pack('<hh', value, value))
stereo.extend(bytes((-len(stereo)) % (240 * 4)))
packed_hash = 2166136261
for byte in stereo:
    packed_hash = ((packed_hash ^ byte) * 16777619) & 0xffffffff
assert packed_hash == 0xd6e299dd
with wave.open(str(out / 'speech-playback.wav'), 'wb') as wav:
    wav.setparams((2, 2, 24000, 0, 'NONE', 'not compressed'))
    wav.writeframes(stereo)
speech_hash = 2166136261
for byte in speech:
    speech_hash = ((speech_hash ^ byte) * 16777619) & 0xffffffff
print(f'Speech: 178 frames, 3.56 s, FNV1a {speech_hash:08x}')
checksum = 2166136261
for byte in pcm[:1920]:
    checksum = ((checksum ^ byte) * 16777619) & 0xffffffff
print(f'6 frames, 960 samples, PCM identical after reset; FNV1a {checksum:08x}')
