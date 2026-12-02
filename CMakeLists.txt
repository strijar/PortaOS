cmake_minimum_required(VERSION 3.18)
project(PortaOS LANGUAGES C CXX ASM)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
option(PORTAOS_LCD_IPS "Mayhem IPS panel settings" OFF)
option(PORTAOS_APP_VERIFY "Full two-pass app CRC and RAM readback" OFF)
option(PORTAOS_MEMORY_DIAGNOSTICS "Heap and stack diagnostics" OFF)
set(LACON_USE_FREETYPE OFF CACHE BOOL "" FORCE)
set(LACON_USE_PNG OFF CACHE BOOL "" FORCE)
set(LACON_RENDER_TARGET RGB565 CACHE STRING "" FORCE)
set(LACON_BUILD_SDL_EXAMPLE OFF CACHE BOOL "" FORCE)
set(LACON_BUILD_PYTHON OFF CACHE BOOL "" FORCE)
set(LACON_BUILD_EXTRA ON CACHE BOOL "" FORCE)
set(m0_flags -mcpu=cortex-m0 -mthumb -mfloat-abi=soft)
set(m4_flags -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard)
add_subdirectory(lacon EXCLUDE_FROM_ALL)
foreach(target lacon lacon_extra)
    target_compile_options(${target} PRIVATE ${m0_flags} -Os -ffunction-sections -fdata-sections)
endforeach()
include(cmake/lacon-speed.cmake)
add_executable(portaos_m4 platform/lpc4320/startup.S platform/lpc4320/boot_m4.cpp
    platform/lpc4320/rx_worker_m4.cpp platform/lpc4320/sgpio_m4.cpp platform/lpc4320/rx_dma_m4.cpp platform/lpc4320/rx_copy_m4.S platform/lpc4320/dispatch_m4.cpp platform/lpc4320/audio_m4.cpp platform/lpc4320/dma_m4.cpp platform/lpc4320/clock_200.cpp platform/lpc4320/ram_probe.cpp platform/lpc4320/app_call.S)
# Compile the owner's HackRF checkout directly; no upstream startup, USB or TX service.
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/hackrf/firmware/libopencm3/include/libopencm3/lpc43xx/sgpio.h")
    message(FATAL_ERROR "Initialize hackrf and its firmware/libopencm3 submodule")
endif()
add_library(hackrf_rx_m4 STATIC
    hackrf/firmware/common/sgpio.c hackrf/firmware/common/gpio_lpc.c)
target_include_directories(hackrf_rx_m4 PUBLIC
    hackrf/firmware/common hackrf/firmware/libopencm3/include)
target_compile_definitions(hackrf_rx_m4 PUBLIC IS_NOT_PRALINE=1)
target_compile_options(hackrf_rx_m4 PRIVATE ${m4_flags} -Os -ffunction-sections -fdata-sections)
target_sources(portaos_m4 PRIVATE boards/h4m/hackrf_platform.cpp)
target_link_libraries(portaos_m4 PRIVATE hackrf_rx_m4)
target_compile_options(portaos_m4 PRIVATE ${m4_flags})
target_link_options(portaos_m4 PRIVATE ${m4_flags} -Wl,--build-id=sha1)
target_compile_definitions(portaos_m4 PRIVATE PORTAOS_XIP=1 PORTAOS_XIP_AHB_DATA=1 PORTAOS_XIP_FAST_SPIFI=1)
add_executable(portaos platform/lpc4320/startup_m0.S platform/lpc4320/app_call_m0.S
    platform/lpc4320/platform_m0.cpp platform/lpc4320/runtime.cpp
    boards/h4m/rffc5072.cpp boards/h4m/max2837.cpp boards/h4m/rf_bus.cpp boards/h4m/sample_clock.cpp boards/h4m/clock_bus.cpp boards/h4m/audio.cpp boards/h4m/lcd.cpp boards/h4m/sd.cpp boards/h4m/controls.cpp boards/h4m/input.cpp
    storage/fat.cpp storage/app_image.cpp storage/app_load.cpp
    system/main.cpp system/theme.cpp system/app_gui.cpp system/sd_browser.cpp
    fonts/jetbrains_12.cpp fonts/jetbrains_16.cpp)
target_compile_options(portaos PRIVATE ${m0_flags})
target_link_options(portaos PRIVATE ${m0_flags})
target_compile_definitions(portaos PRIVATE PORTAOS_M0=1 PORTAOS_CORE_MHZ=200
    PORTAOS_GUI=1 PORTAOS_INPUT=1 PORTAOS_SD_BROWSER=1 PORTAOS_XIP=1 PORTAOS_XIP_AHB_DATA=1
    PORTAOS_LCD_IPS=$<BOOL:${PORTAOS_LCD_IPS}>
    PORTAOS_APP_VERIFY=$<BOOL:${PORTAOS_APP_VERIFY}>
    PORTAOS_MEMORY_DIAGNOSTICS=$<BOOL:${PORTAOS_MEMORY_DIAGNOSTICS}>)
target_link_libraries(portaos PRIVATE lacon_extra lacon)
foreach(target portaos portaos_m4)
    target_sources(${target} PRIVATE platform/lpc4320/boot_trace.cpp)
    if(target STREQUAL "portaos")
        set(script ${CMAKE_CURRENT_SOURCE_DIR}/platform/lpc4320/m0.ld)
    else()
        set(script ${CMAKE_CURRENT_SOURCE_DIR}/platform/lpc4320/m4.ld)
    endif()
    target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(${target} PRIVATE -Os -ffunction-sections -fdata-sections -Wall -Wextra -Wpedantic)
    target_link_options(${target} PRIVATE -nostartfiles --specs=nano.specs -T${script}
        -Wl,--gc-sections,--print-memory-usage,-Map=${CMAKE_CURRENT_BINARY_DIR}/${target}.map)
    set_target_properties(${target} PROPERTIES SUFFIX .elf LINK_DEPENDS "${script}")
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${target}> ${target}.raw.bin
        COMMAND ${CMAKE_SIZE} -A $<TARGET_FILE:${target}> VERBATIM)
endforeach()
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/m4_identity.hpp
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/m4_identity.py
        $<TARGET_FILE:portaos_m4> ${CMAKE_CURRENT_BINARY_DIR}/m4_identity.hpp
    DEPENDS portaos_m4 tools/m4_identity.py tools/kernel_exports.py VERBATIM)
target_sources(portaos PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/m4_identity.hpp)
target_include_directories(portaos PRIVATE ${CMAKE_CURRENT_BINARY_DIR})

set(export_args --nm ${CMAKE_NM} --archive $<TARGET_FILE:lacon> --archive $<TARGET_FILE:lacon_extra>
    --keep ${CMAKE_CURRENT_BINARY_DIR}/kernel-keep.rsp)
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/kernel-keep.rsp
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/kernel_exports.py ${export_args}
    DEPENDS lacon lacon_extra tools/kernel_exports.py VERBATIM)
add_custom_target(kernel_exports DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/kernel-keep.rsp)
add_dependencies(portaos kernel_exports)
target_link_options(portaos PRIVATE "-Wl,@${CMAKE_CURRENT_BINARY_DIR}/kernel-keep.rsp" "-Wl,--build-id=sha1")
set_property(TARGET portaos APPEND PROPERTY LINK_DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/kernel-keep.rsp)
add_custom_target(images ALL
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_dual_core.py
        $<TARGET_FILE:portaos_m4> $<TARGET_FILE:portaos> --objdump ${CMAKE_OBJDUMP} --readelf ${CMAKE_READELF}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_app_call.py
        $<TARGET_FILE:portaos> --objdump ${CMAKE_OBJDUMP}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/combine_cores.py
        ${CMAKE_CURRENT_BINARY_DIR}/portaos_m4.raw.bin ${CMAKE_CURRENT_BINARY_DIR}/portaos.raw.bin
        ${CMAKE_CURRENT_BINARY_DIR}/portaos.bin
    DEPENDS portaos portaos_m4 VERBATIM)
add_custom_target(apps ALL
    COMMAND ${CMAKE_COMMAND} -S ${CMAKE_CURRENT_SOURCE_DIR}/tools/host-tests
        -B ${CMAKE_CURRENT_BINARY_DIR}/host -DCMAKE_BUILD_TYPE=Debug
    COMMAND ${CMAKE_COMMAND} -E env --unset=MAKEFLAGS --unset=MFLAGS
        ${CMAKE_COMMAND} --build ${CMAKE_CURRENT_BINARY_DIR}/host --target check_app --parallel 1
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/apps/hello/build.py
        --firmware $<TARGET_FILE:portaos> --validator ${CMAKE_CURRENT_BINARY_DIR}/host/check_app
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/apps/dmr_voice/build.py
        --firmware $<TARGET_FILE:portaos> --validator ${CMAKE_CURRENT_BINARY_DIR}/host/check_app
    DEPENDS images VERBATIM)
