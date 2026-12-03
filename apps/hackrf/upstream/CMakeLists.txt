cmake_minimum_required(VERSION 3.18)
project(portaos_hackrf C)

# Build the owner's pinned sources with HackRF outputs in the build tree.
# Upstream libopencm3 still uses its own ignored in-source build artifacts.

set(BOARD HACKRF_ONE CACHE STRING "HackRF target")

if(NOT BOARD STREQUAL "HACKRF_ONE")
    message(FATAL_ERROR "PortaOS handoff supports only LPC4320/HackRF One")
endif()

add_subdirectory(../hackrf/firmware upstream)

# The upstream ExternalProject otherwise builds every supported MCU family.

set_property(TARGET libopencm3_hackrf_usb PROPERTY _EP_BUILD_COMMAND
    ${CMAKE_MAKE_PROGRAM} "TARGETS=lpc43xx/m4 lpc43xx/m0" -j4)
set_property(TARGET hackrf_usb_ram.elf APPEND_STRING PROPERTY LINK_FLAGS
    " -T${CMAKE_CURRENT_SOURCE_DIR}/../ram_assert.ld")
set_property(TARGET hackrf_usb_ram.elf APPEND PROPERTY LINK_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/../ram_assert.ld")
