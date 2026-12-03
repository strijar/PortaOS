#!/usr/bin/env python3
"""Check ELF-embedded HackRF RAM startup and execute the tiny M0 handoff's MMIO trace.

This validates the binary, not LPC43xx reset/clock behavior or USB on hardware.
"""
import argparse
from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from kernel_exports import Elf


def check_handoff(elf):
    section = elf.named['.code']
    base, data = section[3], elf.section_data(section)
    pc = elf.symbols()['hackrf_handoff'][0] & ~1
    regs, writes, masked = [0] * 8, [], False

    def read(address, size):
        if not base <= address <= base + len(data) - size:
            raise ValueError('handoff reads outside app RAM')
        return int.from_bytes(data[address - base:address - base + size], 'little')

    for _ in range(80):
        op = read(pc, 2)
        next_pc = pc + 2
        if op == 0xb672:  # CPSID i
            masked = True
        elif op == 0xf3bf and read(pc + 2, 2) in (0x8f4f, 0x8f6f):  # DSB/ISB
            next_pc += 2
        elif op & 0xf800 == 0x4800:  # LDR literal (only from our RAM image)
            regs[(op >> 8) & 7] = read(((pc + 4) & ~3) + (op & 255) * 4, 4)
        elif op & 0xf800 == 0x2000:  # MOVS immediate
            regs[(op >> 8) & 7] = op & 255
        elif op & 0xf800 == 0:  # LSLS immediate
            regs[op & 7] = (regs[(op >> 3) & 7] << ((op >> 6) & 31)) & 0xffffffff
        elif op & 0xf800 == 0x6000:  # STR immediate
            if not masked:
                raise ValueError('handoff MMIO with M0 IRQs enabled')
            writes.append((regs[(op >> 3) & 7] + ((op >> 6) & 31) * 4, regs[op & 7]))
        elif op == 0xbf30:  # WFI, followed by branch back to itself
            if read(next_pc, 2) != 0xe7fd:
                raise ValueError('handoff can return after reset')
            break
        else:
            raise ValueError(f'unsupported/unsafe handoff instruction {op:04x} at {pc:08x}')
        pc = next_pc
    else:
        raise ValueError('handoff does not park')

    expected = [(address, 0x01000800) for address in
                (0x40050070, 0x4005006c, 0x40050064, 0x40050080,
                 0x40050084, 0x40050090, 0x40050094, 0x40050098)]
    expected += [(0x40043100, 0x10000000), (0x40053100, 2), (0x40053104, 1 << 24)]
    if writes != expected:
        raise ValueError(f'unexpected clock/remap/reset sequence: {writes}')


def check_image(image, hackrf):
    elf = Elf(image)
    data = elf.data
    offset = struct.unpack_from('<I', data, 28)[0]
    stride, count = struct.unpack_from('<HH', data, 42)
    assert stride == 32
    segments = [struct.unpack_from('<8I', data, offset + i * stride) for i in range(count)]
    payload = next(s for s in segments if s[0] == 1 and s[2] == 0x10000000 and s[6] == 5)
    assert payload[3] == payload[2] and payload[4] == payload[5]
    raw = data[payload[1]:payload[1] + payload[4]]
    stack, reset = struct.unpack_from('<2I', raw)
    if stack != 0x10087fe0 or reset != hackrf.symbols()['reset_handler'][0]:
        raise ValueError('packed vectors differ from upstream ELF')
    if not 0x400 <= (reset & ~1) < hackrf.named['.text'][5] or not reset & 1:
        raise ValueError('invalid reset entry')
    if len(raw) > 65536:
        raise ValueError('firmware overlaps USB bulk buffer')
    for name in ('.text', '.ARM.exidx', '.m0_text'):
        section = hackrf.named[name]
        if raw[section[3]:section[3] + section[5]] != hackrf.section_data(section):
            raise ValueError(f'packed {name} differs from upstream ELF')
    data_load = hackrf.symbols()['_data_loadaddr'][0]
    section = hackrf.named['.data']
    if raw[data_load:data_load + section[5]] != hackrf.section_data(section):
        raise ValueError('reset_handler cannot initialize .data')
    if hackrf.symbols()['_ebss'][0] > 0x10086000:
        raise ValueError('BSS overlaps M4 stack')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--launcher', type=Path, required=True)
    parser.add_argument('--hackrf', type=Path, required=True)
    parser.add_argument('--image', type=Path, required=True)
    args = parser.parse_args()
    check_handoff(Elf(args.launcher))
    check_image(args.image, Elf(args.hackrf))
    print('HackRF ELF vectors/data/M0 image and RAM-only IRC/remap/reset handoff: OK (hardware not emulated)')
