add_library(aeternum_render STATIC
    gl.cpp
    gpu_timer.cpp
    map_renderer.cpp
    font.cpp
    kerning.cpp
    clip.cpp
    offscreen.cpp
    miniature_renderer.cpp)
target_include_directories(aeternum_render PUBLIC "${PROJECT_SOURCE_DIR}/src")
target_link_libraries(aeternum_render PUBLIC aeternum_world aeternum_map PRIVATE aeternum_stb)
aeternum_set_warnings(aeternum_render)
