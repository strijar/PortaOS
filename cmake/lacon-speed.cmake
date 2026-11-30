# Keep the core size-optimized; optimize only measured render/style hot paths.
option(PORTAOS_FAST_RENDER "Optimize bitmap decode, RGB565 blending and style lookup for speed" ON)
if(PORTAOS_FAST_RENDER)
    set_source_files_properties(
        "${CMAKE_CURRENT_LIST_DIR}/../lacon/src/font/bitmap_font.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/../lacon/src/draw/draw_blend_rgb565.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/../lacon/src/core/style.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/../lacon/src/core/object_style.cpp"
        DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/../lacon"
        PROPERTIES COMPILE_OPTIONS "-O2")
endif()
