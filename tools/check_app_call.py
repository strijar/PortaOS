#!/usr/bin/env python3
"""Structural audit of the linked Cortex-M4 bridge, not CPU emulation."""
import argparse
import re
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('elf')
parser.add_argument('--objdump', default='arm-none-eabi-objdump')
args = parser.parse_args()
text = subprocess.check_output([args.objdump, '-d', '--disassemble=portaos_app_call', args.elf], text=True)
assert '<portaos_app_call>:' in text
instructions = []
for line in text.splitlines():
    fields = line.split('\t')
    if len(fields) >= 3 and re.match(r'^\s*[0-9a-f]+:', fields[0]):
        instructions.append(' '.join(fields[2:]).split('@')[0].strip())
joined = '\n'.join(instructions)
assert joined.count('blx') == 1 and 'blx ip' in joined
before, after = joined.split('blx ip')
for register in ('CONTROL', 'PSP', 'PRIMASK', 'BASEPRI', 'FAULTMASK'):
    assert re.search(r'mrs r\d+, ' + register, before), register
    assert re.search(r'msr ' + register + r', r\d+', after), register
assert before.index('cpsid i') < before.index('vpush')
assert before.index('msr PSP, r1') < before.index('msr CONTROL, r2') < before.rindex('isb')
assert 'movs r2, #2' in before and 'vpush {s16-s31}' in before
assert 'movs r1, #0' in after and 'vpop {s16-s31}' in after
assert after.index('msr CONTROL, r1') < after.index('pop {r1, r2}')
assert after.index('vpop') < after.index('msr CONTROL, r4') < after.rindex('msr PRIMASK, r3')
assert 'vmrs r4, fpscr' in before and 'vmsr fpscr, r1' in after
assert after.rstrip().endswith('bx lr')


def stack_delta(part):
    total = 0
    for instruction in part.splitlines():
        if re.match(r'(v?push|stmdb)', instruction):
            registers = instruction.split('{')[1].split('}')[0]
            total += 64 if registers == 's16-s31' else 4 * len(registers.split(','))
        elif re.match(r'(v?pop|ldmia)', instruction):
            registers = instruction.split('{')[1].split('}')[0]
            total -= 64 if registers == 's16-s31' else 4 * len(registers.split(','))
        elif instruction.startswith('sub sp, #'):
            total += int(instruction.split('#')[1])
        elif instruction.startswith('add sp, #'):
            total -= int(instruction.split('#')[1])
    return total


assert stack_delta(before) == 144
assert stack_delta(after) == -144
print('App bridge: 144-byte MSP frame, PSP switch, register/FPU restore order checked; hardware test still required')
