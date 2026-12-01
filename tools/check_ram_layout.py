#!/usr/bin/env python3
"""Check actual M3 AHB-data ELF placement; this does not emulate AHB hardware."""
import argparse
import re
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("elf")
parser.add_argument("--objdump", default="arm-none-eabi-objdump")
args = parser.parse_args()


def dump(*options):
    return subprocess.check_output([args.objdump, *options, args.elf], text=True)


def require(condition, reason):
    if not condition:
        raise SystemExit(reason)


sections = {}
for line in dump("-h").splitlines():
    match = re.match(r"\s*\d+\s+(\S+)\s+([0-9a-f]+)\s+([0-9a-f]+)\s+([0-9a-f]+)", line)
    if match:
        sections[match[1]] = tuple(int(match[i], 16) for i in (2, 3, 4))

base, limit = (0x10000000, 0x10018000)
size, address, load = sections[".ramfunc"]
require(address == base and 0 < size <= limit - base, "Hot code outside selected physical bank")
require(0x14000000 <= load < load + size <= 0x14100000, "Hot code has no valid Flash load image")
data_base, data_end = (0x20000000, 0x20008000)
previous_end = data_base
for name in (".data", ".bss", ".heap", ".stack"):
    count, start, _ = sections[name]
    require(previous_end <= start and start + count <= data_end, f"Invalid data bank layout: {name}")
    previous_end = start + count
require(previous_end == data_end, "Unexpected stack top")
data_size, _, data_load = sections[".data"]
require(0x14000000 <= data_load < data_load + data_size <= 0x14100000, "Data must be initialized from Flash")
for name, (count, start, _) in sections.items():
    if count and 0x20000000 <= start < 0x20010000:
        allowed = {".data", ".bss", ".heap", ".stack"}
        require(name in allowed, "Unexpected section in AHB probe area")

symbols = {}
for line in dump("-t").splitlines():
    fields = line.split()
    if len(fields) >= 5 and re.fullmatch(r"[0-9a-f]{8}", fields[0]):
        symbols[fields[-1]] = int(fields[0], 16)
for name in ("portaos_ram_probe", "Reset_Handler", "runtime_start"):
    require(0x14000000 <= symbols[name] < 0x14100000, f"Early startup {name} must execute from Flash")
require(base <= symbols["portaos_spifi_fast"] < base + size, "SPIFI routine must execute from RAM")

startup = dump("-d", "--disassemble=Reset_Handler")
probe = startup.index("<portaos_ram_probe>")
probe_call = re.search(r"([0-9a-f]+):[^\n]*\bbl\s+[0-9a-f]+\s+<portaos_ram_probe>", startup)
require(probe_call is not None, "Missing probe call")
probe_address = int(probe_call[1], 16)
require(probe_address < symbols["__kernel_data_init"] < symbols["__kernel_stack_ready"], "AHB probe must precede data initialization and stack switch")
require(symbols["__boot_stack_top"] == 0x1008A000, "Boot stack must remain in local SRAM1")
require(symbols["__stack_top"] == data_end, "Runtime stack must move to AHB0")
require(len(re.findall(r"\bmsr\s+MSP", startup)) == 2, "Expected separate boot and runtime MSP setup")
require("<Early_Fault_Handler>" in dump("-d", "--disassemble=Fault_Handler"), "Early faults must not write AHB globals")
require(re.search(r"beq[^\n]*<Early_Fault_Handler>", startup), "Early probe failure must stop before touching AHB data")
runtime = startup.index("<runtime_start>")
require(probe < runtime, "AHB test must precede constructors")
require("str.w\tr3, [r1], #4" in startup[probe:runtime], "RAM copy must follow the destructive AHB test")
require("isb" in startup[probe:runtime], "Missing synchronization before executing copied code")
for target in re.findall(r"\bbl(?:\.w)?\s+([0-9a-f]+)\s+<", dump("-d", "--disassemble=portaos_ram_probe")):
    require(0x14000000 <= int(target, 16) < 0x14100000, "Probe calls RAM before it is initialized")
print("code=sram0, data=ahb0: ELF sections, Flash LMA, startup order and pre-copy calls checked")
