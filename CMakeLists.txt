cmake_minimum_required(VERSION 3.25)

project(aeternum
    VERSION 0.2.0
    DESCRIPTION "AETERNUM - open source historical grand strategy, 1444-1821"
    LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(AETERNUM_BUILD_APP "Build the SDL3/OpenGL game executable" ON)
option(AETERNUM_BUILD_TESTS "Build the GoogleTest unit tests" ON)
option(AETERNUM_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
# Phase UI-1 (docs/rmlui-evaluation.md): an isolated prototype, kept as a reference after phase 2.2 chose native
# components (docs/reports/gui/PHASE_2_2_ARCHITECTURE_DECISION.md). OFF by default since phase 2.2b: the game is
# built without RmlUi and FreeType. ON builds it for developers (--developer --rmlui, key F7). An existing build
# folder keeps the value in its cache until it is set again.
option(AETERNUM_WITH_RMLUI "Build the RmlUi interface prototype (RmlUi 6.3 + FreeType), developer only" OFF)

if(MINGW)
    # Self-contained executables: link libc++/libunwind statically. The
    # Universal CRT they use is part of Windows 10 and later.
    add_link_options(-static)
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(AeternumWarnings)
include(AeternumDependencies)

# Executables land in one folder so the app and the importer find each other.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

add_subdirectory(src)

if(AETERNUM_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# Regenerates data/geo/build/world.aegeo from data/geo/raw (see docs/geodata.md).
add_custom_target(import_world
    COMMAND aeternum_import --root "${CMAKE_CURRENT_SOURCE_DIR}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    DEPENDS aeternum_import
    USES_TERMINAL
    COMMENT "Importing Natural Earth data into data/geo/build/world.aegeo")
