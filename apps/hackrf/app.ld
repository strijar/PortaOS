ENTRY(app_entry)
INCLUDE hackrf-layout.ld

MEMORY {
    HACKRF (rx) : ORIGIN = 0x10000000, LENGTH = 64K
    CODE (rx) : ORIGIN = 0x20008000, LENGTH = 12K
    DATA (rw) : ORIGIN = 0x2000b000, LENGTH = 0x1000
}

PHDRS {
    metadata PT_NOTE FLAGS(4);
    hackrf PT_LOAD FLAGS(5);
    code PT_LOAD FLAGS(5);
    data PT_LOAD FLAGS(6);
}

SECTIONS {
    .note.portaos 0 : { KEEP(*(.note.portaos)) } :metadata
    .m4.code : { KEEP(*(.m4.code)) } > HACKRF :hackrf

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
    } > CODE :code

    .data : ALIGN(4) { *(.data*) . = ALIGN(4); } > DATA :data

    .bss (NOLOAD) : ALIGN(4) {
        *(.bss*) *(COMMON)
        . = ALIGN(8); __app_data_end = .;
    } > DATA :data

    __app_stack_begin = 0x2000c000;
    __app_stack_end = 0x2000e000;
    /DISCARD/ : { *(.comment) *(.note.GNU-stack) *(.ARM.exidx*) *(.ARM.extab*) }
}

ASSERT(__app_code_start == ORIGIN(CODE), "Kernel app code layout changed")
ASSERT(__data_start == 0x20000000 && __stack_top == 0x20008000, "Kernel data/stack layout changed")
ASSERT(SIZEOF(.note.portaos) == 68, "Invalid PortaOS note size")
ASSERT(SIZEOF(.code) > 0 && SIZEOF(.code) <= LENGTH(CODE), "App code exceeds AHB1")
ASSERT(__app_data_end <= ORIGIN(DATA) + LENGTH(DATA), "App data overlaps stack")
ASSERT((__app_stack_begin & 7) == 0 && (__app_stack_end & 7) == 0, "App stack alignment")
ASSERT(__app_stack_end - __app_stack_begin >= 2048, "App stack too small")

ASSERT(SIZEOF(.m4.code) == __hackrf_size && __hackrf_size <= LENGTH(HACKRF), "HackRF image moved/truncated")
ASSERT((__m4_entry & 1) && __m4_entry >= ORIGIN(HACKRF) + 0x401 && __m4_entry < ORIGIN(HACKRF) + SIZEOF(.m4.code), "Invalid HackRF reset alias")
ASSERT(SIZEOF(.data) == 0 && SIZEOF(.bss) == 0, "HackRF launcher unexpectedly needs data/BSS")
