# The interface's components (phase 2.2b, docs/reports/gui/PHASE_2_2B_REPORT.md): theme, layout, text metrics,
# context (state by id, layers, focus, input routing), components, icons. Draws through ui::Canvas: the overlay of
# render::MapRenderer in the game, a recording in the tests (no OpenGL needed there). No SDL: ui/sdl_input.hpp is
# header-only for the executables that have it.
add_library(aeternum_ui STATIC
    layout.cpp
    theme.cpp
    fonts.cpp
    icons.cpp
    canvas.cpp
    context.cpp
    components.cpp
    toast.cpp
    shortcuts.cpp
    scale.cpp
    frame.cpp)
target_include_directories(aeternum_ui PUBLIC "${PROJECT_SOURCE_DIR}/src")
target_link_libraries(aeternum_ui PUBLIC aeternum_render PRIVATE nlohmann_json::nlohmann_json)
aeternum_set_warnings(aeternum_ui)
