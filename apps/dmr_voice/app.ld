ENTRY(app_entry)
INCLUDE m4-layout.ld

MEMORY {
    M4_CODE (rx) : ORIGIN = 0x10000000, LENGTH = 96K
    M4_DATA (rw) : ORIGIN = 0x10080000, LENGTH = 32K
    M0_CODE (rx) : ORIGIN = 0x20008000, LENGTH = 12K
    M0_DATA (rw) : ORIGIN = 0x2000b000, LENGTH = 4K
}

PHDRS {
    metadata PT_NOTE FLAGS(4);
    m4_code PT_LOAD FLAGS(5);
    m4_data PT_LOAD FLAGS(6);
    m0_code PT_LOAD FLAGS(5);
    m0_data PT_LOAD FLAGS(6);
}

SECTIONS {
    .note.portaos 0 : { KEEP(*(.note.portaos)) } :metadata

    .m4.code : { KEEP(*(.m4.code)) } > M4_CODE :m4_code
    .m4.data : { KEEP(*(.m4.data)) } > M4_DATA :m4_data
    .m4.bss __m4_bss_start (NOLOAD) : { . += __m4_bss_size; } > M4_DATA :m4_data

    .code (READONLY) : ALIGN(4) {
        *(.text*) *(.rodata*)
        . = ALIGN(4);
        __init_array_start = .;
        KEEP(*(SORT(.init_array.*))) KEEP(*(.init_array))
        __init_array_end = .;
        __fini_array_start = .;
        KEEP(*(SORT(.fini_array.*))) KEEP(*(.fini_array))
        __fini_array_end = .;
        . = ALIGN(4);
    } > M0_CODE :m0_code

    .data : ALIGN(4) { *(.data*) . = ALIGN(4); } > M0_DATA :m0_data
    .bss (NOLOAD) : ALIGN(4) {
        *(.bss*) *(COMMON)
        . = ALIGN(8); __app_data_end = .;
    } > M0_DATA :m0_data

    __app_stack_begin = 0x2000c000;
    __app_stack_end = 0x2000e000;
    /DISCARD/ : { *(.comment) *(.note.GNU-stack) *(.ARM.exidx*) *(.ARM.extab*) }
}

ASSERT(__app_code_start == ORIGIN(M0_CODE), "Kernel app code layout changed")
ASSERT(__data_start == 0x20000000 && __stack_top == 0x20008000, "Kernel data/stack layout changed")
ASSERT(SIZEOF(.code) > 0 && SIZEOF(.code) <= LENGTH(M0_CODE), "M0 code exceeds AHB1")
ASSERT(__app_data_end <= ORIGIN(M0_DATA) + LENGTH(M0_DATA), "M0 data exceeds AHB1")
ASSERT(ADDR(.m4.code) == __m4_code_start && SIZEOF(.m4.code) == __m4_code_size, "M4 code moved or truncated")
ASSERT(ADDR(.m4.data) == __m4_data_start && SIZEOF(.m4.data) == __m4_data_size, "M4 data moved or truncated")
ASSERT(SIZEOF(.m4.code) <= LENGTH(M4_CODE), "M4 code exceeds SRAM0")
ASSERT(ADDR(.m4.bss) + SIZEOF(.m4.bss) <= ORIGIN(M4_DATA) + LENGTH(M4_DATA), "M4 data exceeds SRAM1")
ASSERT((__m4_entry & 1) && (__m4_entry & ~1) >= ADDR(.m4.code) && (__m4_entry & ~1) < ADDR(.m4.code) + SIZEOF(.m4.code), "Invalid M4 Thumb entry")
ASSERT(__m4_stack_begin == 0x10088000 && __m4_stack_end == 0x1008a000, "M4 stack layout changed")
ASSERT((__app_stack_begin & 7) == 0 && (__app_stack_end & 7) == 0 && __app_stack_end - __app_stack_begin >= 2048, "Invalid M0 stack")
ASSERT(SIZEOF(.note.portaos) == 68, "Invalid PortaOS note size")
