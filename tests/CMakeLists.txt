add_executable(aeternum_tests
    test_antimeridian.cpp
    test_army_campaign.cpp
    test_war45.cpp
    test_war451.cpp
    test_war452.cpp
    test_simulation_lab.cpp
    test_army_fatigue.cpp
    test_armies_occupation.cpp
    test_climate_exposure.cpp
    test_climate_history.cpp
    test_climate_model.cpp
    test_control_diagnostics.cpp
    test_environment.cpp
    test_hud.cpp
    test_hud_chrome.cpp
    test_card_parts.cpp
    test_gpu_timer.cpp
    test_province_view.cpp
    test_diplomacy.cpp
    test_miniatures.cpp
    test_map_legibility.cpp
    test_dynasty.cpp
    test_map_modes.cpp
    test_rulers.cpp
    test_politics.cpp
    test_statehood.cpp
    test_rebellion.cpp
    test_state_formation.cpp
    test_heraldry_evolution.cpp
    test_territory.cpp
    test_diplomacy_ed36.cpp test_chronicle.cpp test_continuity.cpp
    test_strategy.cpp
    bench_rebellion.cpp
    bench_state_formation.cpp
    bench_heraldry.cpp
    bench_territory.cpp
    bench_diplomacy.cpp
    bench_chronicle.cpp
    bench_strategy.cpp
    bench_rebellion_balance.cpp
    test_camera.cpp
    test_campaign.cpp
    test_currency.cpp
    test_economy.cpp
    test_economy_balance.cpp
    test_economy_integration.cpp
    test_embargo.cpp
    test_goods.cpp
    test_private_economy.cpp
    test_robustness.cpp
    test_sieges.cpp
    test_peace_occupations.cpp
    test_forced_return.cpp
    test_liberation.cpp
    test_ai_capitals.cpp
    test_logistics.cpp
    test_regional_supply.cpp
    test_stuck_armies.cpp
    test_field_battles.cpp
    test_battles_sieges.cpp
    test_siege_balance.cpp
    test_merchant_cash.cpp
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
    test_movement_environment.cpp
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
    test_save_system.cpp
    test_save_foundation.cpp
    test_save_compatibility.cpp
    test_save_management.cpp
    test_autosave.cpp
    test_scenario.cpp
    test_scenario_catalog.cpp
    test_country_selection.cpp
    test_campaign_identity.cpp
    test_integration_p49.cpp
    test_save_safety_p49b.cpp
    test_historical_research_p51.cpp
    test_province_census_p52.cpp
    test_political_organizations_p53.cpp
    test_stabilization_p53b.cpp
    test_sim_engine.cpp
    test_simulation.cpp
    test_start_screen.cpp
    test_text.cpp
    test_topology.cpp
    test_validation.cpp
    test_world.cpp
    test_world_map_io.cpp
    test_shell.cpp
    test_map_view.cpp
    "${PROJECT_SOURCE_DIR}/src/app/options.cpp"
    "${PROJECT_SOURCE_DIR}/src/app/shell.cpp"
    "${PROJECT_SOURCE_DIR}/src/app/preferences.cpp")
target_include_directories(aeternum_tests PRIVATE "${PROJECT_SOURCE_DIR}/src")
target_link_libraries(aeternum_tests PRIVATE aeternum_game aeternum_heraldry aeternum_sim aeternum_history aeternum_importer_lib aeternum_sources aeternum_provinces aeternum_editor aeternum_audio
    nlohmann_json::nlohmann_json GTest::gtest_main)
target_compile_definitions(aeternum_tests PRIVATE AETERNUM_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
aeternum_set_warnings(aeternum_tests)
# Interface components (phase 2.2b): built with the game.
if(TARGET aeternum_ui)
    target_sources(aeternum_tests PRIVATE test_ui.cpp test_ui_components.cpp test_save_catalog.cpp test_phase214.cpp "${PROJECT_SOURCE_DIR}/src/app/commands.cpp")
    target_link_libraries(aeternum_tests PRIVATE aeternum_ui)
endif()
# RmlUi prototype (docs/rmlui-evaluation.md): only when it is built.
if(AETERNUM_WITH_RMLUI)
    target_sources(aeternum_tests PRIVATE test_rmlui.cpp)
    target_link_libraries(aeternum_tests PRIVATE aeternum_ui_rml)
endif()

include(GoogleTest)
gtest_discover_tests(aeternum_tests DISCOVERY_TIMEOUT 60)
