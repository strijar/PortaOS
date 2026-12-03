/* LPC4320 + HackRF One pre-r6, 1 MiB SPI Flash.
 * ROM configures SPIFI before dispatching the headerless vector table.
 * Cached XIP window: Mayhem common/memory_map.hpp and LPC43xx lpc43xx.inc.
 * Data bank is SRAM1 or validated AHB0; CODE_RAM holds SPIFI and GUI hot paths.
 * Startup probes AHB before using it for initialized data or runtime stack.
 * CMake substitutes input-section selectors; font data stays in Flash. */

ENTRY(Reset_Handler)
__shadow_base = 0x14000000;
__vector_base = 0x14000000;
/* ROM vector keeps a known SRAM1 stack until the AHB test succeeds. */
__boot_stack_top = 0x1008a000;
__boot_stack_bottom = __boot_stack_top - 1024;

MEMORY {
    IMAGE (rx) : ORIGIN = 0x14000000, LENGTH = 1M
    CODE_RAM (rx) : ORIGIN = 0x10000000, LENGTH = 96K
    RAM (rwx) : ORIGIN = @PORTAOS_DATA_RAM_BASE@, LENGTH = @PORTAOS_DATA_RAM_SIZE@
}

SECTIONS {
    .vectors : { KEEP(*(.vectors)) } > IMAGE
    .text : { @PORTAOS_XIP_FLASH_TEXT@ *(.rodata*) . = ALIGN(4); } > IMAGE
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
