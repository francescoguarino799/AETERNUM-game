add_executable(aeternum_tests
    test_antimeridian.cpp
    test_armies_occupation.cpp
    test_hud.cpp
    test_diplomacy.cpp
    test_miniatures.cpp
    test_dynasty.cpp
    test_map_modes.cpp
    test_rulers.cpp
    test_politics.cpp
    test_camera.cpp
    test_campaign.cpp
    test_currency.cpp
    test_economy.cpp
    test_economy_balance.cpp
    test_economy_integration.cpp
    test_embargo.cpp
    test_goods.cpp
    test_trade.cpp
    test_editor.cpp
    test_gameplay.cpp
    test_geojson.cpp
    test_geometry.cpp
    test_heraldry.cpp
    test_heraldry_symbols.cpp
    test_main_menu.cpp
    test_merchants.cpp
    test_military.cpp
    test_history.cpp
    test_land_warfare.cpp
    test_layer_builder.cpp
    test_map_query.cpp
    test_options.cpp
    test_picking.cpp
    test_policy.cpp
    test_political.cpp
    test_projection.cpp
    test_province_model.cpp
    test_province_system.cpp
    test_provinces.cpp
    test_real_data.cpp
    test_sources.cpp
    test_seas.cpp
    test_save.cpp
    test_sim_engine.cpp
    test_simulation.cpp
    test_start_screen.cpp
    test_text.cpp
    test_topology.cpp
    test_validation.cpp
    test_world.cpp
    test_world_map_io.cpp
    "${PROJECT_SOURCE_DIR}/src/app/options.cpp")
target_include_directories(aeternum_tests PRIVATE "${PROJECT_SOURCE_DIR}/src")
target_link_libraries(aeternum_tests PRIVATE aeternum_game aeternum_heraldry aeternum_sim aeternum_history aeternum_importer_lib aeternum_sources aeternum_provinces aeternum_editor
    nlohmann_json::nlohmann_json GTest::gtest_main)
target_compile_definitions(aeternum_tests PRIVATE AETERNUM_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
aeternum_set_warnings(aeternum_tests)
# RmlUi prototype (docs/rmlui-evaluation.md): only when it is built.
if(AETERNUM_WITH_RMLUI)
    target_sources(aeternum_tests PRIVATE test_rmlui.cpp)
    target_link_libraries(aeternum_tests PRIVATE aeternum_ui_rml)
endif()

include(GoogleTest)
gtest_discover_tests(aeternum_tests DISCOVERY_TIMEOUT 60)
