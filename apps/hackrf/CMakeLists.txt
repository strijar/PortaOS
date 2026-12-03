include(../../cmake/app.cmake)
include(ExternalProject)

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/hackrf/firmware/libopencm3/Makefile")
    message(FATAL_ERROR "Initialize the pinned dependency: git -C apps/hackrf/hackrf submodule update --init firmware/libopencm3")
endif()

set(hackrf_out ${CMAKE_CURRENT_BINARY_DIR})
set(hackrf_build ${hackrf_out}/firmware-build)
set(hackrf_elf ${hackrf_build}/upstream/hackrf_usb/hackrf_usb_ram.elf)
get_filename_component(toolchain_bin ${CMAKE_C_COMPILER} DIRECTORY)

# Isolate upstream's Cortex-M4/M0 flags and project options from PortaOS.
ExternalProject_Add(hackrf_firmware
    SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/upstream
    BINARY_DIR ${hackrf_build}
    DOWNLOAD_COMMAND "" UPDATE_COMMAND "" INSTALL_COMMAND ""
    CONFIGURE_COMMAND ${CMAKE_COMMAND} -E env "PATH=${toolchain_bin}:$ENV{PATH}"
        ${CMAKE_COMMAND} -S <SOURCE_DIR> -B <BINARY_DIR> -G "Unix Makefiles"
        -DCMAKE_TOOLCHAIN_FILE=${CMAKE_CURRENT_SOURCE_DIR}/hackrf/firmware/toolchain-arm-cortex-m.cmake
        -DCMAKE_OBJCOPY=${CMAKE_OBJCOPY} -DBOARD=HACKRF_ONE
    BUILD_COMMAND ${CMAKE_COMMAND} -E env --unset=MAKEFLAGS --unset=MFLAGS "PATH=${toolchain_bin}:$ENV{PATH}"
        ${CMAKE_COMMAND} --build <BINARY_DIR> --target hackrf_usb_ram.elf --parallel 4
    BUILD_ALWAYS TRUE
    BUILD_BYPRODUCTS ${hackrf_elf})

add_custom_command(OUTPUT ${hackrf_out}/hackrf-ram.bin ${hackrf_out}/hackrf-layout.ld
    COMMAND ${CMAKE_OBJCOPY} -O binary ${hackrf_elf} ${hackrf_out}/hackrf-ram.bin
    COMMAND ${CMAKE_COMMAND} -DNM=${CMAKE_NM} -DREADELF=${CMAKE_READELF}
        -DELF=${hackrf_elf} -DOUT=${hackrf_out} -P ${CMAKE_CURRENT_SOURCE_DIR}/payload.cmake
    DEPENDS ${hackrf_elf} payload.cmake VERBATIM)

configure_file(payload.S.in ${hackrf_out}/payload.S @ONLY)
set_source_files_properties(${hackrf_out}/payload.S PROPERTIES OBJECT_DEPENDS
    "${hackrf_out}/hackrf-ram.bin;${hackrf_out}/hackrf-layout.ld")
portaos_add_app(hackrf main.cpp handoff.S ${hackrf_out}/payload.S)
add_dependencies(hackrf_elf hackrf_firmware)
set_property(TARGET hackrf_elf APPEND PROPERTY LINK_DEPENDS ${hackrf_out}/hackrf-layout.ld)
