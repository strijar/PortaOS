/* LPC4320 + HackRF One pre-r6, 1 MiB SPI Flash.
 * ROM configures SPIFI before dispatching the headerless vector table.
 * Cached XIP window: Mayhem common/memory_map.hpp and LPC43xx lpc43xx.inc.
 * SRAM1 layout matches RAM; SRAM0 holds SPIFI routines and optional measured GUI hot paths.
 * CMake substitutes input-section selectors; font data stays in Flash. */

ENTRY(Reset_Handler)
__shadow_base = 0x14000000;
__vector_base = 0x14000000;

MEMORY {
    IMAGE (rx) : ORIGIN = 0x14000000, LENGTH = 1M
    CODE_RAM (rx) : ORIGIN = 0x10000000, LENGTH = 96K
    RAM (rwx) : ORIGIN = 0x10080000, LENGTH = 40K
}

SECTIONS {
    .vectors : { KEEP(*(.vectors)) } > IMAGE
    .text : { @PORTAOS_XIP_FLASH_TEXT@ *(.rodata*) . = ALIGN(4); } > IMAGE
    .ARM.extab : { *(.ARM.extab*) } > IMAGE
    .ARM.exidx : {
        __exidx_start = .; *(.ARM.exidx*) __exidx_end = .;
    } > IMAGE

    .preinit_array (READONLY) : {
        __preinit_array_start = .; KEEP(*(.preinit_array*)) __preinit_array_end = .;
    } > IMAGE

    .init_array (READONLY) : {
        __init_array_start = .; KEEP(*(SORT(.init_array.*))) KEEP(*(.init_array)) __init_array_end = .;
    } > IMAGE

    .fini_array (READONLY) : { KEEP(*(.fini_array*)) } > IMAGE
    .ramfunc : ALIGN(4) {
        __ramfunc_start = .; *(.ramfunc*)
        @PORTAOS_XIP_RAM_TEXT@
        . = ALIGN(4); __ramfunc_end = .;
    } > CODE_RAM AT > IMAGE
    __ramfunc_load = LOADADDR(.ramfunc);

    .data : ALIGN(8) {
        __data_start = .; *(.data*) . = ALIGN(8); __data_end = .;
    } > RAM AT > IMAGE

    __data_load = LOADADDR(.data);
    __image_end = LOADADDR(.data) + SIZEOF(.data);
    .bss (NOLOAD) : ALIGN(8) {
        __bss_start = .; *(.bss*) *(COMMON) . = ALIGN(8); __bss_end = .;
    } > RAM

    .heap (NOLOAD) : ALIGN(8) {
        __heap_start = .; . += 16K; __heap_end = .;
    } > RAM

    .stack ORIGIN(RAM) + LENGTH(RAM) - 8K (NOLOAD) : {
        __stack_bottom = .; . += 8K; __stack_top = .;
    } > RAM
    /DISCARD/ : { *(.comment) *(.note*) }
}

ASSERT(ADDR(.vectors) == ORIGIN(IMAGE), "Vector table must start SPI Flash")
ASSERT((ADDR(.vectors) & 511) == 0, "VTOR requires vector alignment")
ASSERT(SIZEOF(.vectors) == 320, "Expected 16 core + 64 peripheral vectors")
ASSERT(__image_end <= ORIGIN(IMAGE) + LENGTH(IMAGE), "XIP image exceeds 1 MiB SPI Flash")
ASSERT(__heap_end <= __stack_bottom, "SRAM1 data/bss/heap overlaps stack")
ASSERT(__stack_top <= ORIGIN(RAM) + LENGTH(RAM), "SRAM1 overflow")
ASSERT((__stack_top & 7) == 0, "MSP must be 8-byte aligned")

ASSERT((__stack_bottom & 3) == 0 && (__stack_top & 3) == 0, "Stack paint requires word alignment")

ASSERT(SIZEOF(.ramfunc) <= LENGTH(CODE_RAM), "SRAM0 code overflow")
