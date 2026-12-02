# Phase 2.2 UI prototypes (docs/reports/gui/PHASE_2_2_ARCHITECTURE_DECISION.md): the same three views (top bar, panel,
# confirmation modal) built twice, with native components over the game's overlay renderer and with RmlUi, on the same
# map, data, strings, fonts and input script. A separate CMake project: it adds AETERNUM as a subdirectory and builds
# only what it links, so the game, its targets and its build folders are untouched.
#   cmake -S prototype/ui22 -B build/ui22 -G Ninja -DCMAKE_BUILD_TYPE=Release (see prototype/ui22/README.md)
cmake_minimum_required(VERSION 3.25)
project(aeternum_ui22 LANGUAGES C CXX)

set(AETERNUM_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." CACHE PATH "AETERNUM repository")
if(MINGW)
    add_link_options(-static)  # self-contained executables, as the game's (AETERNUM's CMakeLists applies it to its own folder only)
endif()
set(AETERNUM_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(AETERNUM_WITH_RMLUI ON CACHE BOOL "" FORCE)
add_subdirectory("${AETERNUM_ROOT}" aeternum EXCLUDE_FROM_ALL)

# What both prototypes share: window, map, model, strings, input script, measures.
add_library(ui22_common STATIC common/shell.cpp common/i18n.cpp)
target_include_directories(ui22_common PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" "${AETERNUM_ROOT}/src" "${AETERNUM_ROOT}/third_party/stb")
target_link_libraries(ui22_common PUBLIC aeternum_render aeternum_world aeternum_heraldry nlohmann_json::nlohmann_json SDL3::SDL3)
target_compile_features(ui22_common PUBLIC cxx_std_20)
if(WIN32)
    target_link_libraries(ui22_common PUBLIC psapi)
endif()

# A: native components. Since phase 2.2b on the game's interface layer (src/ui, target aeternum_ui); the 2.2 version,
# with its own theme, text and context (native/theme.cpp, text.cpp, ui.cpp), stays as ui22_native_v22 for comparison.
add_executable(ui22_native native/main_ui.cpp)
target_link_libraries(ui22_native PRIVATE ui22_common aeternum_ui)
add_executable(ui22_native_v22 native/main_native.cpp native/theme.cpp native/text.cpp native/ui.cpp)
target_link_libraries(ui22_native_v22 PRIVATE ui22_common)

# B: RmlUi 6.3 with the official SDL platform and OpenGL 3 renderer the game already builds.
add_executable(ui22_rmlui rml/main_rml.cpp)
target_link_libraries(ui22_rmlui PRIVATE ui22_common aeternum_rmlui_backend RmlUi::Core)

set_target_properties(ui22_native ui22_native_v22 ui22_rmlui PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
