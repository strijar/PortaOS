#!/usr/bin/env python3
"""Structural audit of the linked Cortex-M0 bridge, not CPU emulation."""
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
assert joined.count('blx') == 1 and 'blx r3' in joined
before, after = joined.split('blx r3')
for register in ('CONTROL', 'PSP', 'PRIMASK'):
    assert re.search(r'mrs r\d+, ' + register, before), register
    assert re.search(r'msr ' + register + r', r\d+', after), register
assert before.index('msr PSP, r1') < before.index('msr CONTROL, r4') < before.rindex('isb')
assert 'movs r4, #2' in before
assert after.index('cpsid i') < after.index('msr CONTROL, r1') < after.index('pop {r4, r5, r6}')
assert after.index('msr PSP, r5') < after.index('msr PRIMASK, r6')
for register, low in [('r8', 'r4'), ('r9', 'r5'), ('sl', 'r6'), ('fp', 'r7')]:
    assert f'mov {low}, {register}' in before
    assert f'mov {register}, {low}' in after
assert after.rstrip().endswith('pop {r4, r5, r6, r7, pc}')
assert not re.search(r'vpush|vpop|fpscr|BASEPRI|FAULTMASK', joined)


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


assert stack_delta(before) == 48
assert stack_delta(after) == -48
print('App bridge: 48-byte MSP frame, PSP switch, register restore order checked; hardware test still required')
