include_guard(GLOBAL)

# Common M0 link and ELF note for the three applications. Payload/linker layout
# remain in each application's directory; no runtime linker or custom container.
function(portaos_add_app name)
    set(PORTAOS_APP_CMAKE_DIR "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    set(app_out "${CMAKE_CURRENT_BINARY_DIR}")
    add_custom_command(OUTPUT ${app_out}/kernel-build-id.bin
        COMMAND ${CMAKE_OBJCOPY} -O binary --only-section=.build_id
            $<TARGET_FILE:portaos> ${app_out}/kernel-build-id.bin
        COMMAND ${CMAKE_COMMAND} -DNOTE=${app_out}/kernel-build-id.bin
            -P ${PORTAOS_APP_CMAKE_DIR}/app-note.cmake
        DEPENDS portaos ${PORTAOS_APP_CMAKE_DIR}/app-note.cmake VERBATIM)
    configure_file(${PORTAOS_APP_CMAKE_DIR}/app-note.S.in ${app_out}/note.S @ONLY)
    set_source_files_properties(${app_out}/note.S PROPERTIES
        OBJECT_DEPENDS ${app_out}/kernel-build-id.bin)

    add_executable(${name}_elf ${ARGN} ${app_out}/note.S)
    target_include_directories(${name}_elf PRIVATE
        ${PROJECT_SOURCE_DIR} ${PROJECT_SOURCE_DIR}/lacon/src ${PROJECT_SOURCE_DIR}/lacon/extra)
    target_compile_definitions(${name}_elf PRIVATE LACON_USE_FREETYPE=0 LACON_USE_PNG=0)
    target_compile_options(${name}_elf PRIVATE ${m0_flags} -Os -ffreestanding
        -ffunction-sections -fdata-sections -fno-unwind-tables -fno-asynchronous-unwind-tables
        $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions;-fno-rtti;-Wall;-Wextra;-Wpedantic>)
    target_link_options(${name}_elf PRIVATE ${m0_flags} -nostdlib
        -L${app_out} -T${CMAKE_CURRENT_SOURCE_DIR}/app.ld
        -Wl,--just-symbols=$<TARGET_FILE:portaos>,--gc-sections,-z,noexecstack,-z,max-page-size=8
        -Wl,-Map=${app_out}/${name}.map)
    target_link_libraries(${name}_elf PRIVATE gcc)
    set_target_properties(${name}_elf PROPERTIES OUTPUT_NAME ${name} SUFFIX .elf
        LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/app.ld;$<TARGET_FILE:portaos>")

    add_custom_command(OUTPUT ${app_out}/../${name}.app
        COMMAND ${CMAKE_OBJCOPY} --strip-all $<TARGET_FILE:${name}_elf> ${app_out}/../${name}.app
        COMMAND ${CMAKE_SIZE} -A $<TARGET_FILE:${name}_elf>
        DEPENDS ${name}_elf VERBATIM)
    add_custom_target(${name} DEPENDS ${app_out}/../${name}.app)
    add_dependencies(apps ${name})
endfunction()
