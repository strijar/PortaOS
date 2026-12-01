cmake_minimum_required(VERSION 3.18)
project(PortaOS LANGUAGES C CXX ASM)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
option(PORTAOS_XIP_AHB_DATA "Place M3 data/bss/heap/stack in AHB0 with an early RAM test" OFF)
option(PORTAOS_SD_BROWSER "Build the current M3 read-only SD/FAT screen" ON)
option(PORTAOS_XIP_RAM_HOT_CODE "Run measured GUI hot paths from SRAM0 in XIP builds" ON)
option(PORTAOS_XIP_CACHE_DIAGNOSTICS "Build a static read-only SPIFI cache diagnostic screen" OFF)
option(PORTAOS_XIP_FAST_SPIFI "Apply Mayhem SPIFI prefetch/timing and 96 MHz clock from SRAM" ON)
option(PORTAOS_BUILD_XIP "Build experimental ROM-boot SPI Flash input image" ON)
option(PORTAOS_LCD_IPS "Use Mayhem IPS inversion and gamma (otherwise TN)" OFF)
option(PORTAOS_MEMORY_DIAGNOSTICS "Show heap/stack watermarks instead of input timing" OFF)
if(PORTAOS_XIP_AHB_DATA AND (NOT PORTAOS_BUILD_XIP OR NOT PORTAOS_SD_BROWSER OR NOT PORTAOS_XIP_FAST_SPIFI OR NOT PORTAOS_XIP_RAM_HOT_CODE))
    message(FATAL_ERROR "AHB data requires M3 XIP, fast SPIFI and hot code in SRAM0")
endif()
set(PORTAOS_INPUT_MHZ 96 CACHE STRING "Input diagnostic M4 clock: 12 or 96 MHz")
set_property(CACHE PORTAOS_INPUT_MHZ PROPERTY STRINGS 12 96)
if(NOT PORTAOS_INPUT_MHZ MATCHES "^(12|96)$")
    message(FATAL_ERROR "PORTAOS_INPUT_MHZ must be 12 or 96")
endif()
set(LACON_USE_FREETYPE OFF CACHE BOOL "" FORCE)
set(LACON_USE_PNG OFF CACHE BOOL "" FORCE)
set(LACON_RENDER_TARGET RGB565 CACHE STRING "" FORCE)
set(LACON_BUILD_SDL_EXAMPLE OFF CACHE BOOL "" FORCE)
set(LACON_BUILD_PYTHON OFF CACHE BOOL "" FORCE)
set(LACON_BUILD_EXTRA ON CACHE BOOL "" FORCE)
add_subdirectory(lacon EXCLUDE_FROM_ALL)
target_compile_options(lacon PRIVATE -Os -ffunction-sections -fdata-sections)
target_compile_options(lacon_extra PRIVATE -Os -ffunction-sections -fdata-sections)
include(cmake/lacon-speed.cmake)
include(cmake/render-profile.cmake)

set(portaos_targets portaos_ram portaos_lcd_test portaos_input_test)
if(PORTAOS_BUILD_XIP)
    if(NOT PORTAOS_INPUT_MHZ STREQUAL "96")
        message(FATAL_ERROR "XIP preserves ROM clocks and requires PORTAOS_INPUT_MHZ=96")
    endif()
    if(PORTAOS_SD_BROWSER)
        if(PORTAOS_MEMORY_DIAGNOSTICS OR PORTAOS_XIP_CACHE_DIAGNOSTICS)
            message(FATAL_ERROR "M3 SD screen does not use M2 memory/cache diagnostics")
        endif()
        set(portaos_targets portaos_sd_xip)
    else()
        set(portaos_targets portaos_input_xip)
    endif()
endif()

foreach(target IN LISTS portaos_targets)
    set(output_name "${target}")
    if(target STREQUAL "portaos_sd_xip")
        set(output_name portaos)
    endif()
    set(linker_script "${CMAKE_CURRENT_SOURCE_DIR}/platform/lpc4320/ram.ld")
    if(target MATCHES "_xip$")
        set(PORTAOS_DATA_RAM_BASE 0x10080000)
        set(PORTAOS_DATA_RAM_SIZE 40K)
        if(PORTAOS_XIP_AHB_DATA)
            set(PORTAOS_DATA_RAM_BASE 0x20000000)
            set(PORTAOS_DATA_RAM_SIZE 32K)
        endif()
        set(PORTAOS_XIP_FLASH_TEXT "*(.text*)")
        set(PORTAOS_XIP_RAM_TEXT "")
        if(PORTAOS_XIP_RAM_HOT_CODE)
            # Keep font data and cold GUI code in Flash; select archive members
            # without changing Lacon sources or the shared RAM target library.
            set(hot_members
                "*liblacon.a:bitmap_font.cpp.obj"
                "*liblacon.a:draw_blend_rgb565.cpp.obj"
                "*liblacon.a:style.cpp.obj"
                "*liblacon.a:object_style.cpp.obj"
                "*liblacon.a:object_layout.cpp.obj")
            list(JOIN hot_members " " hot_exclude)
            set(PORTAOS_XIP_FLASH_TEXT "*(EXCLUDE_FILE (${hot_exclude}) .text*)")
            foreach(member IN LISTS hot_members)
                string(APPEND PORTAOS_XIP_RAM_TEXT "${member}(.text*)\n        ")
            endforeach()
        endif()
        set(linker_script "${CMAKE_CURRENT_BINARY_DIR}/${output_name}.ld")
        configure_file(platform/lpc4320/xip.ld "${linker_script}" @ONLY)
    endif()
    # Legacy static RAM tests remain explicit targets only.
    set(target_exclusion "")
    if(target STREQUAL "portaos_ram" OR target STREQUAL "portaos_lcd_test")
        set(target_exclusion EXCLUDE_FROM_ALL)
    endif()
    add_executable(${target} ${target_exclusion}
        platform/lpc4320/startup.S
        platform/lpc4320/runtime.cpp
        platform/lpc4320/platform.cpp
        boards/h4m/lcd.cpp
        system/main.cpp)
    if(target STREQUAL "portaos_sd_xip" AND PORTAOS_XIP_AHB_DATA)
        set(export_args --nm ${CMAKE_NM}
            --archive $<TARGET_FILE:lacon> --archive $<TARGET_FILE:lacon_extra>
            --keep ${CMAKE_CURRENT_BINARY_DIR}/kernel-keep.rsp)
        add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/kernel-keep.rsp
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/kernel_exports.py ${export_args}
            DEPENDS lacon lacon_extra tools/kernel_exports.py VERBATIM)
        add_custom_target(kernel_exports DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/kernel-keep.rsp)
        add_dependencies(${target} kernel_exports)
        target_link_libraries(${target} PRIVATE lacon_extra)
        target_link_options(${target} PRIVATE "-Wl,@${CMAKE_CURRENT_BINARY_DIR}/kernel-keep.rsp" "-Wl,--build-id=sha1")
        set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/kernel-keep.rsp)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/kernel_exports.py ${export_args}
                --elf $<TARGET_FILE:${target}> --output ${CMAKE_CURRENT_BINARY_DIR}/kernel-symbols.S
            COMMAND ${CMAKE_C_COMPILER} -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard -c ${CMAKE_CURRENT_BINARY_DIR}/kernel-symbols.S
                -o ${CMAKE_CURRENT_BINARY_DIR}/kernel-symbols.o VERBATIM)
        # Same-build C++ imports: always publish a matching app after the kernel.
        # Only the host validator is needed here, not the full host test suite.
        add_custom_target(apps ALL
            COMMAND ${CMAKE_COMMAND} -S ${CMAKE_CURRENT_SOURCE_DIR}/tools/host-tests
                -B ${CMAKE_CURRENT_BINARY_DIR}/host -DCMAKE_BUILD_TYPE=Debug
            COMMAND ${CMAKE_COMMAND} -E env --unset=MAKEFLAGS --unset=MFLAGS
                ${CMAKE_COMMAND} --build ${CMAKE_CURRENT_BINARY_DIR}/host --target check_app --parallel 1
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/apps/hello/build.py
                --firmware $<TARGET_FILE:${target}> --validator ${CMAKE_CURRENT_BINARY_DIR}/host/check_app
            DEPENDS ${target} VERBATIM)

    endif()
    target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(${target} PRIVATE -Os -ffunction-sections -fdata-sections
        -Wall -Wextra -Wpedantic)
    target_compile_definitions(${target} PRIVATE PORTAOS_LCD_IPS=$<BOOL:${PORTAOS_LCD_IPS}>)
    if(NOT target STREQUAL "portaos_lcd_test")
        target_sources(${target} PRIVATE fonts/jetbrains_12.cpp fonts/jetbrains_16.cpp)
        target_link_libraries(${target} PRIVATE lacon)
        target_compile_definitions(${target} PRIVATE PORTAOS_GUI=1)
    else()
        target_compile_definitions(${target} PRIVATE PORTAOS_GUI=0)
    endif()
    if(target MATCHES "_xip$")
        target_compile_definitions(${target} PRIVATE PORTAOS_XIP=1 PORTAOS_XIP_RAM_HOT_CODE=$<BOOL:${PORTAOS_XIP_RAM_HOT_CODE}> PORTAOS_XIP_FAST_SPIFI=$<BOOL:${PORTAOS_XIP_FAST_SPIFI}> PORTAOS_XIP_CACHE_DIAGNOSTICS=$<BOOL:${PORTAOS_XIP_CACHE_DIAGNOSTICS}>)
        if(PORTAOS_XIP_FAST_SPIFI)
            target_sources(${target} PRIVATE platform/lpc4320/spifi.cpp)
        endif()
    endif()
    if(target MATCHES "^portaos_(input_|sd_)")
        if(target STREQUAL "portaos_sd_xip")
            target_sources(${target} PRIVATE boards/h4m/sd.cpp storage/fat.cpp storage/app_image.cpp storage/app_load.cpp system/theme.cpp system/app_gui.cpp system/sd_browser.cpp boards/h4m/controls.cpp boards/h4m/input.cpp)
            target_compile_definitions(${target} PRIVATE PORTAOS_SD_BROWSER=1)
        elseif(target MATCHES "_xip$" AND PORTAOS_XIP_CACHE_DIAGNOSTICS)
            target_sources(${target} PRIVATE platform/lpc4320/spifi_probe.cpp system/cache_test.cpp)
        else()
            target_sources(${target} PRIVATE boards/h4m/controls.cpp boards/h4m/input.cpp system/input_test.cpp)
        endif()
        if(PORTAOS_XIP_AHB_DATA)
            target_sources(${target} PRIVATE platform/lpc4320/ram_probe.cpp platform/lpc4320/app_call.S)
            target_compile_definitions(${target} PRIVATE PORTAOS_XIP_AHB_DATA=$<BOOL:${PORTAOS_XIP_AHB_DATA}>)
        endif()
        target_sources(${target} PRIVATE system/render_profile.cpp)
        target_link_options(${target} PRIVATE ${PORTAOS_RENDER_WRAP_OPTIONS})
        target_compile_definitions(${target} PRIVATE PORTAOS_INPUT=1 PORTAOS_MEMORY_DIAGNOSTICS=$<BOOL:${PORTAOS_MEMORY_DIAGNOSTICS}> PORTAOS_CORE_MHZ=${PORTAOS_INPUT_MHZ})
    endif()
    target_link_options(${target} PRIVATE -nostartfiles --specs=nano.specs
        -T${linker_script}
        -Wl,--gc-sections,--print-memory-usage,-Map=${CMAKE_CURRENT_BINARY_DIR}/${output_name}.map)
    set_target_properties(${target} PROPERTIES OUTPUT_NAME "${output_name}" SUFFIX .elf
        LINK_DEPENDS "${linker_script};${CMAKE_CURRENT_SOURCE_DIR}/tools/dfu.py;${CMAKE_CURRENT_SOURCE_DIR}/tools/check_xip.py")
    if(target MATCHES "_xip$")
        set(image_command ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_xip.py ${output_name}.bin)
    else()
        set(image_command ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/dfu.py ${output_name}.bin ${output_name}.dfu)
    endif()
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${target}> ${output_name}.bin
        COMMAND ${image_command}
        COMMAND ${CMAKE_SIZE} -A $<TARGET_FILE:${target}>
        VERBATIM)
    if(PORTAOS_XIP_AHB_DATA)
        set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_ram_layout.py" "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_app_call.py")
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_ram_layout.py
                $<TARGET_FILE:${target}> --objdump ${CMAKE_OBJDUMP}
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_app_call.py
                $<TARGET_FILE:${target}> --objdump ${CMAKE_OBJDUMP}
            VERBATIM)
    endif()
endforeach()
