/* LPC4320 bank boundaries: NXP UM10503 table 10; HackRF LPC4320_M4_memory.ld.
 * The ROM shadows SRAM0 to zero. All payload LMAs are contiguous in this alias.
 * No M0 image, SPIFI, external RAM, or AHB banks are used by this iteration. */

ENTRY(Reset_Handler)

MEMORY {
    IMAGE (rx) : ORIGIN = 0x00000000, LENGTH = 96K
    RAM (rwx) : ORIGIN = 0x10080000, LENGTH = 40K
}

SECTIONS {
    .vectors : { KEEP(*(.vectors)) } > IMAGE
    .text : { *(.text*) *(.rodata*) . = ALIGN(4); } > IMAGE
    .ARM.extab : { *(.ARM.extab*) } > IMAGE

    .ARM.exidx : {
        __exidx_start = .; *(.ARM.exidx*) __exidx_end = .;
    } > IMAGE

    .preinit_array : {
        __preinit_array_start = .; KEEP(*(.preinit_array*)) __preinit_array_end = .;
    } > IMAGE

    .init_array : {
        __init_array_start = .; KEEP(*(SORT(.init_array.*))) KEEP(*(.init_array)) __init_array_end = .;
    } > IMAGE

    .fini_array : { KEEP(*(.fini_array*)) } > IMAGE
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

ASSERT(ADDR(.vectors) == 0, "Vector table must start the ROM payload")
ASSERT(SIZEOF(.vectors) == 320, "Expected 16 core + 64 peripheral vectors")
ASSERT((__image_end / 512 + 1) * 512 <= LENGTH(IMAGE), "DFU payload exceeds SRAM0")
ASSERT(__heap_end <= __stack_bottom, "SRAM1 data/bss/heap overlaps stack")
ASSERT(__stack_top <= ORIGIN(RAM) + LENGTH(RAM), "SRAM1 overflow")
ASSERT((__stack_top & 7) == 0, "MSP must be 8-byte aligned")

ASSERT((__stack_bottom & 3) == 0 && (__stack_top & 3) == 0, "Stack paint requires word alignment")
