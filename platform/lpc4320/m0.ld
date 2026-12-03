/* M0 GUI executes from Flash after the 16 KiB M4 boot reservation.
 * AHB0 contains kernel data/heap/MSP; AHB1 and ETB low 8 KiB are for apps.
 * M4 owns ETB upper 8 KiB. SRAM0/SRAM1 are unavailable to M0 allocations. */

ENTRY(Reset_Handler)

__shadow_base = 0x14004000;
__vector_base = 0x14004000;
/* ROM vector keeps a known SRAM1 stack until the AHB test succeeds. */
__boot_stack_top = 0x1008a000;
__boot_stack_bottom = __boot_stack_top - 1024;

MEMORY {
    IMAGE (rx) : ORIGIN = 0x14004000, LENGTH = 1008K
    CODE_RAM (rx) : ORIGIN = 0x10000000, LENGTH = 96K
    RAM (rwx) : ORIGIN = 0x20000000, LENGTH = 32K
}

SECTIONS {
    .vectors : { KEEP(*(.vectors)) } > IMAGE
    .text : { *(.text*) *(.rodata*) . = ALIGN(4); } > IMAGE
    .build_id : { __kernel_build_id = . + 16; KEEP(*(.note.gnu.build-id)) } > IMAGE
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

ASSERT(ADDR(.vectors) == ORIGIN(IMAGE), "M0 vectors must start its Flash reservation")
ASSERT((ADDR(.vectors) & 511) == 0, "M0 vector mapping requires alignment")
ASSERT(SIZEOF(.vectors) == 192, "Expected 16 core + 32 peripheral vectors")
ASSERT(__image_end <= ORIGIN(IMAGE) + LENGTH(IMAGE), "XIP image exceeds 1 MiB SPI Flash")
ASSERT(__heap_end <= __stack_bottom, "Kernel data/bss/heap overlaps stack")
ASSERT(__stack_top <= ORIGIN(RAM) + LENGTH(RAM), "Kernel data bank overflow")
ASSERT((__stack_top & 7) == 0, "MSP must be 8-byte aligned")

ASSERT((__stack_bottom & 3) == 0 && (__stack_top & 3) == 0, "Stack paint requires word alignment")

ASSERT(SIZEOF(.ramfunc) <= LENGTH(CODE_RAM), "Selected hot-code bank overflow")

ASSERT(ORIGIN(RAM) == 0x10080000 || ORIGIN(RAM) == 0x20000000, "Unexpected data bank")
ASSERT(ORIGIN(RAM) != 0x20000000 || LENGTH(RAM) == 32K, "AHB data must fit AHB0")
ASSERT(ORIGIN(RAM) != ORIGIN(CODE_RAM), "Code/data banks overlap")
ASSERT(__boot_stack_bottom >= 0x10080000 && __boot_stack_top <= 0x1008a000, "Boot stack outside SRAM1")
ASSERT((__boot_stack_top & 7) == 0, "Boot stack alignment")

ASSERT(SIZEOF(.build_id) == 0 || SIZEOF(.build_id) == 36, "Expected GNU SHA1 build-id")

__app_code_start = 0x20008000;
ASSERT(SIZEOF(.ramfunc) == 0, "M0 must not occupy M4 SRAM0")
