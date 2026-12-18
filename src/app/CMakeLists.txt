# Console subsystem on Windows so logs and --help are visible; a GUI-only
# release build can be added later with WIN32_EXECUTABLE.
add_executable(aeternum
    main.cpp
    application.cpp
    army_ui.cpp
    atlas_ui.cpp
    editor_mode.cpp
    menu_ui.cpp
    options.cpp
    politics_ui.cpp
    rml_prototype.cpp
    start_ui.cpp save_ui.cpp hud_ui.cpp province_ui.cpp chronicle_ui.cpp panel_ui.cpp miniature_ui.cpp thematic_ui.cpp
    sea_ui.cpp war_ui.cpp left_panels.cpp ui_components.cpp process_memory.cpp commands.cpp shell.cpp preferences.cpp audio_device.cpp)
# The version shown in the game comes from project(VERSION): generated once here.
configure_file(version.hpp.in "${CMAKE_CURRENT_BINARY_DIR}/generated/app/version.hpp" @ONLY)
target_include_directories(aeternum PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(aeternum PRIVATE aeternum_render aeternum_ui aeternum_game aeternum_editor aeternum_importer_lib aeternum_audio nlohmann_json::nlohmann_json SDL3::SDL3)
aeternum_set_warnings(aeternum)
# RmlUi prototype (docs/rmlui-evaluation.md): only with AETERNUM_WITH_RMLUI.
if(AETERNUM_WITH_RMLUI)
    target_link_libraries(aeternum PRIVATE aeternum_ui_rml aeternum_rmlui_backend aeternum_heraldry)
else()
    target_compile_definitions(aeternum PRIVATE AETERNUM_WITH_RMLUI=0)
endif()
