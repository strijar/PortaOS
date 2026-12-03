ENTRY(dsp_entry)

MEMORY {
    CODE (rx) : ORIGIN = 0x10000000, LENGTH = 96K
    DATA (rw) : ORIGIN = 0x10080000, LENGTH = 32K
}

SECTIONS {
    .code : ALIGN(4) { *(.text*) *(.rodata*) . = ALIGN(4); } > CODE
    .data : ALIGN(4) { *(.data*) . = ALIGN(4); } > DATA
    .bss (NOLOAD) : ALIGN(8) { *(.bss*) *(COMMON) . = ALIGN(8); __app_data_end = .; } > DATA
    __app_stack_begin = 0x10088000;
    __app_stack_end = 0x1008a000;
    /DISCARD/ : { *(.comment) *(.note*) *(.ARM.exidx*) *(.ARM.extab*) }
}

ASSERT(SIZEOF(.code) <= LENGTH(CODE), "M4 payload exceeds SRAM0")
ASSERT(__app_data_end <= ORIGIN(DATA) + LENGTH(DATA), "M4 payload overlaps PSP")

/* No exceptions/unwinding in this payload, including libc/libgcc helpers. */
