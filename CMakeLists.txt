cmake_minimum_required(VERSION 3.18)
project(PortaOS LANGUAGES C CXX ASM)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
option(PORTAOS_LCD_IPS "Use Mayhem IPS inversion and gamma (otherwise TN)" OFF)
option(PORTAOS_MEMORY_DIAGNOSTICS "Show heap/stack watermarks instead of input timing" OFF)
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
set(LACON_BUILD_EXTRA OFF CACHE BOOL "" FORCE)
add_subdirectory(lacon EXCLUDE_FROM_ALL)
target_compile_options(lacon PRIVATE -Os -ffunction-sections -fdata-sections)
include(cmake/lacon-speed.cmake)
include(cmake/render-profile.cmake)

foreach(target portaos_ram portaos_lcd_test portaos_input_test)
    add_executable(${target}
        platform/lpc4320/startup.S
        platform/lpc4320/runtime.cpp
        platform/lpc4320/platform.cpp
        boards/h4m/lcd.cpp
        system/main.cpp)
    target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(${target} PRIVATE -Os -ffunction-sections -fdata-sections
        -Wall -Wextra -Wpedantic)
    target_compile_definitions(${target} PRIVATE PORTAOS_LCD_IPS=$<BOOL:${PORTAOS_LCD_IPS}>)
    if(NOT target STREQUAL "portaos_lcd_test")
        target_sources(${target} PRIVATE lacon/examples/bitmap_font/montserrat_28.cpp)
        target_link_libraries(${target} PRIVATE lacon)
        target_compile_definitions(${target} PRIVATE PORTAOS_GUI=1)
    else()
        target_compile_definitions(${target} PRIVATE PORTAOS_GUI=0)
    endif()
    if(target STREQUAL "portaos_input_test")
        target_sources(${target} PRIVATE boards/h4m/controls.cpp boards/h4m/input.cpp system/input_test.cpp system/render_profile.cpp)
        target_link_options(${target} PRIVATE ${PORTAOS_RENDER_WRAP_OPTIONS})
        target_compile_definitions(${target} PRIVATE PORTAOS_INPUT=1 PORTAOS_MEMORY_DIAGNOSTICS=$<BOOL:${PORTAOS_MEMORY_DIAGNOSTICS}> PORTAOS_CORE_MHZ=${PORTAOS_INPUT_MHZ})
    endif()
    target_link_options(${target} PRIVATE -nostartfiles --specs=nano.specs
        -T${CMAKE_CURRENT_SOURCE_DIR}/platform/lpc4320/ram.ld
        -Wl,--gc-sections,--print-memory-usage,-Map=${CMAKE_CURRENT_BINARY_DIR}/${target}.map)
    set_target_properties(${target} PROPERTIES SUFFIX .elf
        LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/platform/lpc4320/ram.ld;${CMAKE_CURRENT_SOURCE_DIR}/tools/dfu.py")
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${target}> ${target}.bin
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/dfu.py
            ${target}.bin ${target}.dfu
        COMMAND ${CMAKE_SIZE} -A $<TARGET_FILE:${target}>
        VERBATIM)
endforeach()
