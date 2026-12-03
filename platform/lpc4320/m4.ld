/* M4 ROM bootstrap: first 16 KiB Flash, transient clock routine in SRAM0.
 * Early stack in SRAM1 until the AHB RAM probe finishes. Resident data and
 * MSP occupy ETB upper 8 KiB, excluding the 256-byte core mailbox. */

ENTRY(Reset_Handler)

__shadow_base = 0x14000000;
__vector_base = 0x14000000;
/* ROM vector keeps a known SRAM1 stack until the AHB test succeeds. */
__boot_stack_top = 0x1008a000;
__boot_stack_bottom = __boot_stack_top - 1024;

MEMORY {
    IMAGE (rx) : ORIGIN = 0x14000000, LENGTH = 16K
    CODE_RAM (rx) : ORIGIN = 0x10000000, LENGTH = 96K
    RAM (rwx) : ORIGIN = 0x2000e100, LENGTH = 0x1f00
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
    __image_end = LOADADDR(.rx_copy) + SIZEOF(.rx_copy);

    /* Resident RX copy and audio IRQ code; startup copies this whole range. */

    .rx_copy : ALIGN(4) {
        __rx_copy_start = .; *(.rx_copy) . = ALIGN(4); __rx_copy_end = .;
    } > RAM AT > IMAGE

    __rx_copy_load = LOADADDR(.rx_copy);

    .bss (NOLOAD) : ALIGN(8) {
        __bss_start = .; *(.bss*) *(COMMON) . = ALIGN(8); __bss_end = .;
    } > RAM

    .heap (NOLOAD) : ALIGN(8) {
        __heap_start = .; . += 0; __heap_end = .;
    } > RAM

    .stack ORIGIN(RAM) + LENGTH(RAM) - 4K (NOLOAD) : {
        __stack_bottom = .; . += 4K; __stack_top = .;
    } > RAM
    /DISCARD/ : { *(.comment) *(.note*) }
}

ASSERT(ADDR(.vectors) == ORIGIN(IMAGE), "Vector table must start SPI Flash")
ASSERT((ADDR(.vectors) & 511) == 0, "VTOR requires vector alignment")
ASSERT(SIZEOF(.vectors) == 320, "Expected 16 core + 64 peripheral vectors")
ASSERT(__image_end <= ORIGIN(IMAGE) + LENGTH(IMAGE), "M4 boot image overlaps M0 Flash reservation")
ASSERT(__heap_end <= __stack_bottom, "Kernel data/bss/heap overlaps stack")
ASSERT(__stack_top <= ORIGIN(RAM) + LENGTH(RAM), "Kernel data bank overflow")
ASSERT((__stack_top & 7) == 0, "MSP must be 8-byte aligned")

ASSERT((__stack_bottom & 3) == 0 && (__stack_top & 3) == 0, "Stack paint requires word alignment")

ASSERT(SIZEOF(.ramfunc) <= LENGTH(CODE_RAM), "Selected hot-code bank overflow")

ASSERT(__boot_stack_bottom >= 0x10080000 && __boot_stack_top <= 0x1008a000, "Boot stack outside SRAM1")
ASSERT((__boot_stack_top & 7) == 0, "Boot stack alignment")

ASSERT(SIZEOF(.build_id) == 0 || SIZEOF(.build_id) == 36, "Expected GNU SHA1 build-id")

ASSERT(__rx_copy_start >= __data_end && __rx_copy_end <= __bss_start, "Resident RX code overlaps data")
ASSERT((__rx_copy_start & 3) == 0 && (__rx_copy_end & 3) == 0, "RX code copy requires word alignment")
