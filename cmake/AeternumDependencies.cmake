# Third-party libraries, pinned by version and SHA-256 (see THIRD_PARTY.md).
# Each is fetched at configure time; an installed SDL3 is preferred if present.
include(FetchContent)
set(FETCHCONTENT_QUIET ON)

# --- Geometry -----------------------------------------------------------------

# Clipper2 (Boost Software License 1.0): polygon boolean operations.
set(CLIPPER2_UTILS OFF CACHE BOOL "" FORCE)
set(CLIPPER2_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CLIPPER2_TESTS OFF CACHE BOOL "" FORCE)
set(CLIPPER2_USINGZ "OFF" CACHE STRING "" FORCE)
FetchContent_Declare(clipper2
    URL https://github.com/AngusJohnson/Clipper2/archive/refs/tags/Clipper2_1.5.4.tar.gz
    URL_HASH SHA256=9d8a35a29d04cd1b7b45f542c0ba48015feece1210036ea9e4efaad3140af4b0
    SOURCE_SUBDIR CPP
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)

# earcut.hpp (ISC): polygon triangulation with holes. Header only; its own
# CMakeLists builds demos, so it is not added (SOURCE_SUBDIR points nowhere).
FetchContent_Declare(earcut
    URL https://github.com/mapbox/earcut.hpp/archive/refs/tags/v2.2.4.tar.gz
    URL_HASH SHA256=fcfa6a47a52d4c94dc960bdb747f17e077609235517b0bb5ce8097d6b747695a
    SOURCE_SUBDIR do-not-build
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)

# nlohmann/json (MIT): GeoJSON and data file parsing.
FetchContent_Declare(nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
    URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)

FetchContent_MakeAvailable(clipper2 earcut nlohmann_json)

# --- Graphs ---------------------------------------------------------------------

# Boost Graph Library (Boost Software License 1.0): shortest paths for army
# movement (docs/military.md). The official CMake archive of Boost 1.89.0
# (August 2025; SHA-256 as published in the release metadata) is large
# (~102 MB): it is downloaded once into .deps/ (not in git, cached by the CI),
# checked against its hash, and only Boost.Graph and the libraries it needs are
# configured. SYSTEM keeps our strict warnings out of Boost's headers.
set(BOOST_INCLUDE_LIBRARIES graph CACHE STRING "" FORCE)
set(BOOST_ENABLE_CMAKE ON CACHE BOOL "" FORCE)
FetchContent_Declare(boost
    URL https://github.com/boostorg/boost/releases/download/boost-1.89.0/boost-1.89.0-cmake.tar.xz
    URL_HASH SHA256=67acec02d0d118b5de9eb441f5fb707b3a1cdd884be00ca24b9a73c995511f74
    DOWNLOAD_DIR "${PROJECT_SOURCE_DIR}/.deps"
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SYSTEM
    EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(boost)

# The game uses only header algorithms of Boost.Graph (adjacency_list,
# dijkstra_shortest_paths, astar_search, filtered_graph). Boost::graph itself is
# a compiled library (GraphML and Graphviz readers, needing Regex) with compiled
# dependencies (Serialization, Random): linking it would build them all. So
# aeternum_boost_graph collects only the include directories of Boost.Graph and,
# recursively, of everything it depends on; no Boost library is compiled.
function(aeternum_collect_boost_includes root out_var)
    set(_todo ${root})
    set(_seen "")
    set(_includes "")
    while(_todo)
        list(POP_FRONT _todo _target)
        if(_target IN_LIST _seen OR NOT TARGET ${_target})
            continue()
        endif()
        list(APPEND _seen ${_target})
        get_target_property(_real ${_target} ALIASED_TARGET)
        if(NOT _real)
            set(_real ${_target})
        endif()
        get_target_property(_dirs ${_real} INTERFACE_INCLUDE_DIRECTORIES)
        if(_dirs)
            list(APPEND _includes ${_dirs})
        endif()
        # Private dependencies of the compiled part (Regex) are not needed by the headers.
        get_target_property(_links ${_real} INTERFACE_LINK_LIBRARIES)
        foreach(_dep IN LISTS _links)
            if(_dep MATCHES "^Boost::")
                list(APPEND _todo ${_dep})
            endif()
        endforeach()
    endwhile()
    list(REMOVE_DUPLICATES _includes)
    set(${out_var} "${_includes}" PARENT_SCOPE)
endfunction()
aeternum_collect_boost_includes(Boost::graph _boost_graph_includes)
add_library(aeternum_boost_graph INTERFACE)
target_include_directories(aeternum_boost_graph SYSTEM INTERFACE ${_boost_graph_includes})
list(LENGTH _boost_graph_includes _boost_graph_count)
message(STATUS "Boost.Graph 1.89.0: header only, ${_boost_graph_count} include directories")

add_library(aeternum_earcut INTERFACE)
target_include_directories(aeternum_earcut SYSTEM INTERFACE "${earcut_SOURCE_DIR}/include")

if(TARGET Clipper2)
    # Treat Clipper2 headers as system headers so our strict warnings skip them.
    get_target_property(_clipper_includes Clipper2 INTERFACE_INCLUDE_DIRECTORIES)
    set_target_properties(Clipper2 PROPERTIES INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${_clipper_includes}")
    # Clipper2 1.5.4 uses std::back_inserter without including <iterator>;
    # recent libc++ no longer pulls it in transitively. Force the include.
    if(MSVC)
        target_compile_options(Clipper2 PRIVATE /FIiterator)
    else()
        target_compile_options(Clipper2 PRIVATE -include iterator)
    endif()
endif()

add_library(aeternum_stb INTERFACE)
target_include_directories(aeternum_stb SYSTEM INTERFACE "${PROJECT_SOURCE_DIR}/third_party/stb")

# Lua 5.4.9 (MIT, lua.org) for the court events (docs/scripting.md): the C sources
# of the release are downloaded once into .deps/ (hash checked) and built as a
# static library without the interpreter and the compiler programs. sol2 3.3.0
# (MIT, third_party/sol2, one documented fix in PATCH.md) binds it to C++.
FetchContent_Declare(lua
    URL https://www.lua.org/ftp/lua-5.4.9.tar.gz
    URL_HASH SHA256=2335b6c582a52654f94612bf10d2f4672805d05329aa6568b1d8cd9e5c6fb8e6
    DOWNLOAD_DIR "${PROJECT_SOURCE_DIR}/.deps"
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(lua)
file(GLOB _lua_sources "${lua_SOURCE_DIR}/src/*.c")
list(REMOVE_ITEM _lua_sources "${lua_SOURCE_DIR}/src/lua.c" "${lua_SOURCE_DIR}/src/luac.c")
add_library(aeternum_lua STATIC ${_lua_sources})
target_include_directories(aeternum_lua SYSTEM PUBLIC "${lua_SOURCE_DIR}/src")
if(UNIX)
    target_compile_definitions(aeternum_lua PRIVATE LUA_USE_POSIX)
endif()
add_library(aeternum_sol2 INTERFACE)
target_include_directories(aeternum_sol2 SYSTEM INTERFACE "${PROJECT_SOURCE_DIR}/third_party/sol2")
target_link_libraries(aeternum_sol2 INTERFACE aeternum_lua)

# cgltf 1.15 (MIT, third_party/cgltf/cgltf.h, SHA-256 e378a21c...11c6ec): reads the glTF/GLB
# models of the armies (docs/miniatures.md). Header only; the implementation is in game/miniatures.cpp.
add_library(aeternum_cgltf INTERFACE)
target_include_directories(aeternum_cgltf SYSTEM INTERFACE "${PROJECT_SOURCE_DIR}/third_party/cgltf")

# --- Platform (game executable only) -------------------------------------------

if(AETERNUM_BUILD_APP)
    find_package(SDL3 3.2 CONFIG QUIET)
    if(NOT SDL3_FOUND)
        # SDL3 (zlib license), built statically from the release archive.
        set(SDL_SHARED OFF CACHE BOOL "" FORCE)
        set(SDL_STATIC ON CACHE BOOL "" FORCE)
        set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
        set(SDL_TESTS OFF CACHE BOOL "" FORCE)
        set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(SDL3
            URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.18/SDL3-3.4.18.tar.gz
            URL_HASH SHA256=9c75cf16330322c217dedd2e0609f1124f1b54b8633e763467b4684d0f4334a3
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
        FetchContent_MakeAvailable(SDL3)
    endif()
    find_package(OpenGL REQUIRED)
endif()

# --- RmlUi prototype (docs/rmlui-evaluation.md) ---------------------------------

# Only for the game and the tests: the validator-only builds of the CI skip it.
if(AETERNUM_WITH_RMLUI AND (AETERNUM_BUILD_APP OR AETERNUM_BUILD_TESTS))
    # FreeType 2.13.3 (FreeType License, BSD-style with credit; GPLv2 as the
    # alternative): the font engine RmlUi builds with. Official release archive;
    # SHA-256 computed on the download from download.savannah.gnu.org. Only
    # TrueType fonts of the project are read: zlib, bzip2, PNG, HarfBuzz and
    # Brotli support stay off, so nothing else is needed.
    set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
    set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
    set(FT_DISABLE_PNG ON CACHE BOOL "" FORCE)
    set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
    set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)
    set(SKIP_INSTALL_ALL ON CACHE BOOL "" FORCE)
    FetchContent_Declare(freetype
        URL https://download.savannah.gnu.org/releases/freetype/freetype-2.13.3.tar.xz
        URL_HASH SHA256=0550350666d427c74daeb85d5ac7bb353acba5f76956395995311a9c6f063289
        DOWNLOAD_DIR "${PROJECT_SOURCE_DIR}/.deps"
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        SYSTEM
        EXCLUDE_FROM_ALL)
    # Its CMakeLists.txt asks for policies of CMake 3.0...3.5, which CMake 4 reports
    # as deprecated on stderr (scripts/build.ps1 stops on stderr). FreeType's own
    # files are configured with the policies of 3.10, the minimum CMake 4 still
    # accepts silently; nothing else changes (CMake < 4 ignores the variable).
    set(CMAKE_POLICY_VERSION_MINIMUM 3.10)
    FetchContent_MakeAvailable(freetype)
    unset(CMAKE_POLICY_VERSION_MINIMUM)
    if(NOT TARGET Freetype::Freetype)
        add_library(Freetype::Freetype ALIAS freetype)
    endif()
    # RmlUi looks for FreeType with find_package first: this one, not a system copy.
    set(CMAKE_DISABLE_FIND_PACKAGE_Freetype TRUE)

    # RmlUi 6.3 (MIT, 22 August 2026): tag archive from GitHub; SHA-256 computed
    # on the download. Static, no samples, no Lua, no plugins.
    set(BUILD_SHARED_LIBS OFF)
    set(RMLUI_SAMPLES OFF CACHE BOOL "" FORCE)
    set(RMLUI_FONT_ENGINE "freetype" CACHE STRING "" FORCE)
    set(RMLUI_LUA_BINDINGS OFF CACHE BOOL "" FORCE)
    set(RMLUI_PRECOMPILED_HEADERS OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(rmlui
        URL https://github.com/mikke89/RmlUi/archive/refs/tags/6.3.tar.gz
        URL_HASH SHA256=d977298bb6147610e5984d5db85ddf284020d655a8713913f6982074f1dbdede
        DOWNLOAD_DIR "${PROJECT_SOURCE_DIR}/.deps"
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        SYSTEM
        EXCLUDE_FROM_ALL)
    FetchContent_MakeAvailable(rmlui)
    message(STATUS "RmlUi 6.3 with FreeType 2.13.3: prototype enabled")

    if(AETERNUM_BUILD_APP)
        # The official SDL platform and OpenGL 3 renderer of RmlUi, built from the
        # archive with one adaptation: at the end of a frame the renderer composes
        # into framebuffer 0, the window; AETERNUM also renders into an offscreen
        # target (screenshots), so it composes into the framebuffer that was bound
        # when the frame began. The patched copy goes into the build tree; the
        # configure step fails if the line is not found (a new RmlUi version).
        set(_gl3_in "${rmlui_SOURCE_DIR}/Backends/RmlUi_Renderer_GL3.cpp")
        set(_gl3_out "${CMAKE_BINARY_DIR}/generated/rmlui/RmlUi_Renderer_GL3.cpp")
        file(READ "${_gl3_in}" _gl3)
        set(_gl3_from "\t// Draw to backbuffer\n\tglBindFramebuffer(GL_FRAMEBUFFER, 0);")
        set(_gl3_to "\t// Draw to backbuffer (AETERNUM: the framebuffer bound when the frame began)\n\tglBindFramebuffer(GL_FRAMEBUFFER, aeternum_rmlui_output_framebuffer());")
        string(FIND "${_gl3}" "${_gl3_from}" _gl3_at)
        if(_gl3_at EQUAL -1)
            message(FATAL_ERROR "RmlUi_Renderer_GL3.cpp: the line to adapt was not found (see docs/rmlui-evaluation.md)")
        endif()
        string(REPLACE "${_gl3_from}" "${_gl3_to}" _gl3 "${_gl3}")
        set(_gl3 "// Generated by cmake/AeternumDependencies.cmake from RmlUi 6.3 (MIT); one line changed.\nunsigned int aeternum_rmlui_output_framebuffer();\n${_gl3}")
        file(WRITE "${_gl3_out}.new" "${_gl3}")
        configure_file("${_gl3_out}.new" "${_gl3_out}" COPYONLY)  # rewritten only when different
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_gl3_in}")

        add_library(aeternum_rmlui_backend STATIC
            "${rmlui_SOURCE_DIR}/Backends/RmlUi_Platform_SDL.cpp"
            "${_gl3_out}")
        target_include_directories(aeternum_rmlui_backend SYSTEM PUBLIC "${rmlui_SOURCE_DIR}/Backends")
        target_compile_definitions(aeternum_rmlui_backend PUBLIC RMLUI_SDL_VERSION_MAJOR=3)
        target_link_libraries(aeternum_rmlui_backend PUBLIC RmlUi::Core SDL3::SDL3)
        target_compile_features(aeternum_rmlui_backend PUBLIC cxx_std_17)
    endif()
endif()

# --- Tests ----------------------------------------------------------------------

if(AETERNUM_BUILD_TESTS)
    # GoogleTest (BSD-3-Clause).
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_Declare(googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.17.0.tar.gz
        URL_HASH SHA256=65fab701d9829d38cb77c14acdc431d2108bfdbf8979e40eb8ae567edf10b27c
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(googletest)
endif()
