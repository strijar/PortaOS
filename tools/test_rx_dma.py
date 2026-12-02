#!/usr/bin/env python3
"""Exercise resident LPC4320 RX DMA with modeled MMIO and real M4 NVIC IRQ2."""
import argparse
import subprocess
from pathlib import Path

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--toolchain', type=Path, default=Path.home() / 'toolchain/xpack-arm-none-eabi-gcc-15.2.1-1.1/bin')
args = parser.parse_args()
out = root / 'build/rx_dma'
out.mkdir(parents=True, exist_ok=True)
compiler = args.toolchain / 'arm-none-eabi-g++'
sources = ['tools/dmr_oracle/startup.S', 'tools/dmr_oracle/rx_dma.cpp',
           'platform/lpc4320/rx_worker_m4.cpp', 'platform/lpc4320/sgpio_m4.cpp', 'platform/lpc4320/rx_dma_m4.cpp', 'platform/lpc4320/rx_copy_m4.S', 'platform/lpc4320/dma_m4.cpp']
elf = out / 'rx_dma.elf'
hackrf_flags = ['-DIS_NOT_PRALINE=1', '-I'+str(root/'third_party/hackrf_rx/common'),
                '-I'+str(root/'third_party/hackrf_rx/libopencm3/include')]
sgpio_object = out / 'hackrf_sgpio.o'
subprocess.run([str(args.toolchain / 'arm-none-eabi-gcc'), '-mcpu=cortex-m4',
                '-mthumb', '-mfpu=fpv4-sp-d16', '-mfloat-abi=hard', '-Os',
                '-ffunction-sections', '-fdata-sections', *hackrf_flags,
                '-include', str(root/'tools/dmr_oracle/hackrf_mmio.h'),
                '-c', str(root/'third_party/hackrf_rx/common/sgpio.c'),
                '-o', str(sgpio_object)], check=True)
sources.append('boards/h4m/hackrf_platform.cpp')
subprocess.run([str(compiler), '-mcpu=cortex-m4', '-mthumb', '-mfpu=fpv4-sp-d16',
                '-mfloat-abi=hard', '-std=c++17', '-Os', '-ffunction-sections', '-fdata-sections',
                '-fno-exceptions', '-fno-rtti', '-DPORTAOS_ORACLE_RX=1', '-I'+str(root),
                *hackrf_flags, str(sgpio_object), '-nostdlib', '-T'+str(root/'tools/dmr_oracle/oracle.ld'),
                *[str(root/source) for source in sources], '-Wl,--gc-sections,-z,noexecstack',
                '-lc', '-lgcc', '-o', str(elf)], check=True)
subprocess.run(['qemu-system-arm', '-M', 'mps2-an386', '-cpu', 'cortex-m4', '-nographic',
                '-semihosting-config', 'enable=on,target=native', '-kernel', str(elf)],
               capture_output=True, timeout=15, check=True)
print('PendSV RX preemption/FPU/cancel/lifetime, SGPIO RX clock/reset/pinmux/slices/start/stop, RX DMA: IRQ2, ring/snapshot/order/backlog/coalescing, torn copy/lap/error, stop/restart and channel 2 isolation OK')
