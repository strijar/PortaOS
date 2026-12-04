# DMR Voice: independently linked M4 payload inside a static M0 ELF.

include(../../cmake/app.cmake)

set(dmr_root ${CMAKE_CURRENT_SOURCE_DIR}/../..)
set(dmr_out ${CMAKE_CURRENT_BINARY_DIR})

add_executable(dmr_voice_dsp
    dsp.cpp vocoder/decoder.cpp vocoder/vocoder_rx.S vocoder/vocoder_common.S
    ambe_fec.c pipeline.cpp live_rx.cpp frontend.cpp call_info.cpp receiver.c
    phy/src/burst.c phy/src/data.c phy/src/embedded.c phy/src/voice.c
    phy/src/phy/rx.c phy/src/phy/discriminator.c phy/src/phy/matched_filter.c
    phy/src/phy/sync.c phy/src/phy/sync_detector.c)

target_include_directories(dmr_voice_dsp PRIVATE ${dmr_root} phy/include phy/src)
target_compile_options(dmr_voice_dsp PRIVATE ${m4_flags} -O2
    -ffunction-sections -fdata-sections -fno-unwind-tables -fno-asynchronous-unwind-tables
    $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions;-fno-rtti>
    -Wa,-I${dmr_root})

target_link_options(dmr_voice_dsp PRIVATE ${m4_flags} -nostdlib
    -T${CMAKE_CURRENT_SOURCE_DIR}/dsp.ld
    -Wl,--gc-sections,-z,noexecstack,-Map=${dmr_out}/dsp.map)

target_link_libraries(dmr_voice_dsp PRIVATE cmsis_dsp_m4 m c gcc)
set_target_properties(dmr_voice_dsp PROPERTIES OUTPUT_NAME dsp SUFFIX .elf
    LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/dsp.ld)

# The payload remains bytes to the M0 linker, with no mixed ARM attributes.

add_custom_command(OUTPUT ${dmr_out}/dsp-code.bin ${dmr_out}/dsp-data.bin
        ${dmr_out}/m4-layout.ld
    COMMAND ${CMAKE_OBJCOPY} -O binary --only-section=.code
        $<TARGET_FILE:dmr_voice_dsp> ${dmr_out}/dsp-code.bin
    COMMAND ${CMAKE_OBJCOPY} -O binary --only-section=.data
        $<TARGET_FILE:dmr_voice_dsp> ${dmr_out}/dsp-data.bin
    COMMAND ${CMAKE_COMMAND} -DNM=${CMAKE_NM} -DREADELF=${CMAKE_READELF}
        -DDSP=$<TARGET_FILE:dmr_voice_dsp> -DOUT=${dmr_out}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/payload.cmake
    DEPENDS dmr_voice_dsp payload.cmake VERBATIM)

configure_file(payload.S.in ${dmr_out}/payload.S @ONLY)

set_source_files_properties(${dmr_out}/payload.S PROPERTIES OBJECT_DEPENDS
    "${dmr_out}/dsp-code.bin;${dmr_out}/dsp-data.bin;${dmr_out}/m4-layout.ld")

portaos_add_app(dmr_voice main.cpp ${dmr_out}/payload.S)
set_property(TARGET dmr_voice_elf APPEND PROPERTY LINK_DEPENDS ${dmr_out}/m4-layout.ld)
