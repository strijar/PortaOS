#!/usr/bin/env python3
"""Audit linked images and SRAM clock transition, without emulating hardware."""
import argparse
import re
import subprocess
import struct
from kernel_exports import Elf

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('m4')
parser.add_argument('m0')
parser.add_argument('--objdump', default='arm-none-eabi-objdump')
parser.add_argument('--readelf', default='arm-none-eabi-readelf')
args = parser.parse_args()

for path, cpu, base, size, stack in [(args.m4, 'v7E-M', 0x14000000, 320, 0x20010000),
                                    (args.m0, 'v6S-M', 0x14004000, 192, 0x20008000)]:
    elf = Elf(path)
    symbols = elf.symbols()
    assert elf.named['.vectors'][3:6:2] == (base, size)
    assert symbols['__stack_top'][0] == stack
    assert symbols['__heap_end'][0] <= symbols['__stack_bottom'][0]
    attrs = subprocess.check_output([args.readelf, '-A', path], text=True)
    assert f'Tag_CPU_arch: {cpu}' in attrs, attrs
    if path == args.m0:
        assert 'Tag_FP_arch:' not in attrs and 'VFP registers' not in attrs
        assert symbols['__app_code_start'][0] == 0x20008000
        assert elf.named['.ramfunc'][5] == 0
        assert elf.named['.data'][3] == 0x20000000
        elf.build_id()
        assert Elf(args.m4).build_id() in elf.section_data(elf.named['.text']), 'M0 must bind the resident M4 identity'
        assert 'RITIMER_IRQHandler' in symbols, 'M0 input requires RITIMER; LPC43xx M0 has no SysTick'
        vectors = struct.unpack('<48I', elf.section_data(elf.named['.vectors']))
        assert vectors[16 + 11] == symbols['RITIMER_IRQHandler'][0], 'RITIMER is M0 IRQ11'
        assert vectors[15] == symbols['Fault_Handler'][0], 'Unsupported M0 SysTick must not drive input'
    else:
        vectors = struct.unpack('<80I', elf.section_data(elf.named['.vectors']))
        assert vectors[18] == symbols['DMA_IRQHandler'][0]
        assert vectors[18] != symbols['Fault_Handler'][0]
        assert vectors[17] == symbols['M0APP_IRQHandler'][0]
        assert vectors[14] == symbols['PendSV_Handler'][0]
        assert vectors[15] == symbols['SysTick_Handler'][0]
        assert vectors[15] != symbols['Fault_Handler'][0]
        assert vectors[17] != symbols['Fault_Handler'][0]
        assert elf.named['.data'][3] == 0x2000e100
        assert symbols['__image_end'][0] <= 0x14004000
        assert symbols['__ramfunc_start'][0] == 0x10000000
        copy_start = symbols['__rx_copy_start'][0]
        copy_end = symbols['__rx_copy_end'][0]
        assert 0x2000e100 <= copy_start < copy_end <= symbols['__bss_start'][0]
        assert symbols['__data_end'][0] <= copy_start
        assert copy_start <= (symbols['portaos_rx_copy'][0] & ~1) < copy_end
        audio_irq = symbols['_ZN7portaos13audio_dma_irqEv'][0] & ~1
        assert copy_start <= audio_irq < copy_end, 'Audio DMA IRQ must execute in resident RAM'
        table = subprocess.check_output([args.objdump, '-t', args.m4], text=True)
        consume = [int(line.split()[0], 16) & ~1 for line in table.splitlines()
                   if line.split() and line.split()[-1].startswith('_ZN') and 'RxAudio7consume' in line]
        assert consume and all(copy_start <= address < copy_end for address in consume), 'PCM interpolation must execute in resident RAM'
        copy_load = symbols['__rx_copy_load'][0]
        assert 0x14000000 <= copy_load < copy_load + copy_end - copy_start <= symbols['__image_end'][0]

copy_text = subprocess.check_output([args.objdump, '-d', '--disassemble=portaos_rx_copy', args.m4], text=True)
assert 'ldmia' in copy_text and 'stmia' in copy_text
assert not re.search(r'\bblx?\s', copy_text), 'Resident RX copy must not call Flash'
assert not re.search(r'\b(?:140|141)[0-9a-f]{5}\b', copy_text), 'Flash reference in resident RX copy'

text = subprocess.check_output([args.objdump, '-d', '-j', '.ramfunc', args.m4], text=True)
assert '<portaos_clock_200>:' in text
assert not re.search(r'\bblx?\s', text), 'Flash call during clock transition'
assert not re.search(r'\b(?:140|141)[0-9a-f]{5}\b', text), 'Flash reference during clock transition'
print('M0 Thumb-1 soft-float, separate banks/stacks, M4 SRAM clock transition verified')
