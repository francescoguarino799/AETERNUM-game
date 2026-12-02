# Libraries, from the bottom of the dependency graph up:
#   aeternum_geo    geographic types, projection, GeoJSON, validation, triangulation
#   aeternum_map    camera, level of detail, picking            (no graphics API)
#   aeternum_world  provinces, partition, campaign, binary cache
#   aeternum_geodata  manifest and cleaned land shared by tools
#   aeternum_provinces  official provinces: format, validator, drafts, review
#   aeternum_importer_lib  the import pipeline
#   aeternum_render OpenGL renderer                            (needs a GL context)
#   aeternum_ui     interface components over the renderer's overlay (metrics and tests without GL)
#   aeternum_editor  province editing session and reference layers (no GL)
#   aeternum_history  historical dataset, territorial rules, campaign build
#   aeternum_sim    campaign simulation: state, calendar, systems, events (no GL)
#   aeternum_heraldry  coats of arms, flags and seals of the entities (no GL)
# Executables: aeternum_import, aeternum_validate, aeternum_provinces, aeternum_history, aeternum_heraldry, aeternum_sim (CLIs), aeternum (game).

add_library(aeternum_geo STATIC
    geo/antimeridian.cpp
    geo/clip.cpp
    geo/geojson.cpp
    geo/geometry.cpp
    geo/layer_builder.cpp
    geo/projection.cpp
    geo/transverse_mercator.cpp
    geo/validation.cpp)
target_include_directories(aeternum_geo PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(aeternum_geo PRIVATE Clipper2 aeternum_earcut nlohmann_json::nlohmann_json)
aeternum_set_warnings(aeternum_geo)

add_library(aeternum_map STATIC
    map/camera.cpp
    map/line_lod.cpp
    map/picking.cpp
    map/text.cpp)
target_link_libraries(aeternum_map PUBLIC aeternum_geo)
aeternum_set_warnings(aeternum_map)

add_library(aeternum_world STATIC
    world/campaign.cpp
    world/climate.cpp
    world/climate_history.cpp
    world/environment.cpp
    world/partition.cpp
    world/seasonal_climate.cpp
    world/world_map_io.cpp)
target_link_libraries(aeternum_world PUBLIC aeternum_geo PRIVATE nlohmann_json::nlohmann_json)
aeternum_set_warnings(aeternum_world)

# Source registry, provenance and review rules (no graphics, no geometry).
add_library(aeternum_sources STATIC
    sources/model.cpp
    sources/parse.cpp
    sources/validator.cpp)
target_include_directories(aeternum_sources PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(aeternum_sources PUBLIC aeternum_geo PRIVATE nlohmann_json::nlohmann_json)
aeternum_set_warnings(aeternum_sources)

add_executable(aeternum_validate sources/main.cpp)
target_link_libraries(aeternum_validate PRIVATE aeternum_sources)
aeternum_set_warnings(aeternum_validate)

# Historical dataset (data/history): model, validation, territorial rules, campaign build.
add_library(aeternum_history STATIC history/history.cpp history/validate.cpp history/build.cpp)
target_link_libraries(aeternum_history PUBLIC aeternum_world aeternum_sources PRIVATE nlohmann_json::nlohmann_json)
aeternum_set_warnings(aeternum_history)

add_executable(aeternum_history_cli history/main.cpp)
set_target_properties(aeternum_history_cli PROPERTIES OUTPUT_NAME aeternum_history)
target_link_libraries(aeternum_history_cli PRIVATE aeternum_history)
aeternum_set_warnings(aeternum_history_cli)

# Campaign simulation (docs/simulation.md): state of the world, calendar, systems, events, seed.
# SHA-256, for province geometries and for the fingerprints of the experiments (no other dependency).
# Sound (GUI phase 2.14, docs/reports/gui/PHASE_2_14_AUDIO.md): WAV clips and the mixer, without SDL (the device is the game's).
add_library(aeternum_audio STATIC audio/audio.cpp)
target_include_directories(aeternum_audio PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(aeternum_audio PRIVATE nlohmann_json::nlohmann_json)
aeternum_set_warnings(aeternum_audio)

add_library(aeternum_sha256 STATIC provinces/sha256.cpp)
target_include_directories(aeternum_sha256 PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
aeternum_set_warnings(aeternum_sha256)

add_library(aeternum_sim STATIC sim/engine.cpp sim/experiment.cpp sim/lab.cpp sim/world_activity.cpp sim/ai.cpp sim/army_campaign.cpp sim/campaign_diagnostics.cpp sim/war_rules.cpp sim/war_peace.cpp sim/war_city.cpp sim/war_crown.cpp sim/war_save.cpp sim/war_stats.cpp sim/decision_telemetry.cpp sim/logistics_stats.cpp sim/war_goals.cpp sim/succession.cpp sim/army_fatigue.cpp sim/climate_exposure.cpp sim/diplomacy.cpp sim/dynasty.cpp sim/electoral.cpp sim/politics.cpp sim/court_events.cpp sim/clock.cpp sim/date.cpp sim/currency.cpp sim/economy.cpp sim/economy_study.cpp sim/crises.cpp sim/goods.cpp sim/merchants.cpp sim/policy.cpp sim/trade.cpp sim/journal.cpp sim/military.cpp
    sim/invariants.cpp sim/military_report.cpp sim/money_report.cpp sim/movement_environment.cpp sim/movement_graph.cpp sim/random.cpp sim/save.cpp sim/simulation.cpp)
target_include_directories(aeternum_sim PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
# Boost.Graph stays private: only sim/movement_graph.cpp includes it (docs/military.md).
target_link_libraries(aeternum_sim PUBLIC aeternum_world PRIVATE aeternum_boost_graph nlohmann_json::nlohmann_json aeternum_sol2 aeternum_sha256)
if(WIN32)
    target_link_libraries(aeternum_sim PRIVATE psapi)  # the memory of a run
endif()
set_source_files_properties(sim/experiment.cpp PROPERTIES COMPILE_DEFINITIONS
    "AETERNUM_BUILD_TYPE=\"${CMAKE_BUILD_TYPE}\";AETERNUM_CXX_FLAGS=\"${CMAKE_CXX_FLAGS} ${CMAKE_CXX_FLAGS_RELEASE}\";AETERNUM_COMPILER_ID=\"${CMAKE_CXX_COMPILER_ID}\"")
aeternum_set_warnings(aeternum_sim)

add_executable(aeternum_sim_cli sim/main.cpp)
set_target_properties(aeternum_sim_cli PROPERTIES OUTPUT_NAME aeternum_sim)
target_link_libraries(aeternum_sim_cli PRIVATE aeternum_sim aeternum_world)
if(WIN32)
    target_link_libraries(aeternum_sim_cli PRIVATE psapi)  # process memory for `aeternum_sim paths`
endif()
aeternum_set_warnings(aeternum_sim_cli)

# Heraldic registry (data/heraldry): model, image decoding (stb_image), quality check.
add_library(aeternum_heraldry STATIC heraldry/heraldry.cpp)
target_link_libraries(aeternum_heraldry PUBLIC aeternum_geo PRIVATE aeternum_provinces aeternum_stb nlohmann_json::nlohmann_json)
aeternum_set_warnings(aeternum_heraldry)

add_executable(aeternum_heraldry_cli heraldry/main.cpp)
set_target_properties(aeternum_heraldry_cli PROPERTIES OUTPUT_NAME aeternum_heraldry)
target_link_libraries(aeternum_heraldry_cli PRIVATE aeternum_heraldry nlohmann_json::nlohmann_json)
aeternum_set_warnings(aeternum_heraldry_cli)

add_library(aeternum_game STATIC game/cartography.cpp game/diagnostics.cpp game/economy_card.cpp game/war_card.cpp game/trade_policy_card.cpp game/emblems.cpp game/main_menu.cpp game/map_query.cpp game/politics.cpp game/start_screen.cpp game/army_sprites.cpp game/hud.cpp game/hud_chrome.cpp game/messages.cpp game/place_names.cpp game/war_overview.cpp game/province_view.cpp game/diplomacy_card.cpp game/miniatures.cpp game/war_scene.cpp game/map_legibility.cpp game/court_view.cpp
    game/political_map.cpp game/seas.cpp game/state_card.cpp game/state_labels.cpp game/thematic.cpp game/market_map.cpp game/ruler_identity.cpp game/politics_card.cpp game/save_catalog.cpp)
target_link_libraries(aeternum_game PUBLIC aeternum_world aeternum_map aeternum_heraldry aeternum_sim PRIVATE nlohmann_json::nlohmann_json aeternum_cgltf aeternum_stb aeternum_sha256)

# Army miniatures (docs/miniatures.md): writes assets/armies/models/*.glb and reads them back.
add_executable(aeternum_models game/models_main.cpp)
target_link_libraries(aeternum_models PRIVATE aeternum_game)
aeternum_set_warnings(aeternum_models)
aeternum_set_warnings(aeternum_game)

# RmlUi prototype (docs/rmlui-evaluation.md): the manager and the view of the
# campaign it shows; no SDL, no OpenGL (the game adds them in app/rml_prototype.cpp).
if(TARGET RmlUi::Core)  # AETERNUM_WITH_RMLUI, with the game or the tests
    add_library(aeternum_ui_rml STATIC ui_rml/hud_view.cpp ui_rml/rml_ui.cpp)
    target_include_directories(aeternum_ui_rml PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(aeternum_ui_rml PUBLIC aeternum_sim RmlUi::Core)
    target_compile_definitions(aeternum_ui_rml PUBLIC AETERNUM_WITH_RMLUI=1)
    aeternum_set_warnings(aeternum_ui_rml)
endif()

# Shared access to downloaded geographic data (manifest, cleaned 1:10m land).
add_library(aeternum_geodata STATIC geodata/geodata.cpp geodata/raster.cpp geodata/shapefile.cpp geodata/geotiff.cpp geodata/grib.cpp geodata/inflate.cpp geodata/netcdf.cpp)
target_link_libraries(aeternum_geodata PUBLIC aeternum_geo PRIVATE nlohmann_json::nlohmann_json aeternum_stb)
aeternum_set_warnings(aeternum_geodata)

# Official provinces: format, validator, draft generator, edit and review.
add_library(aeternum_provinces STATIC
    provinces/admin_units.cpp
    provinces/checks.cpp
    provinces/edit.cpp
    provinces/generate.cpp
    provinces/generate_admin.cpp
    provinces/maritime.cpp
    provinces/seas.cpp
    provinces/io.cpp
    provinces/model.cpp
    provinces/provenance.cpp
    provinces/repair.cpp
    provinces/report.cpp
    provinces/topology.cpp)
target_link_libraries(aeternum_provinces PUBLIC aeternum_world aeternum_sources aeternum_geodata aeternum_sha256
    PRIVATE nlohmann_json::nlohmann_json)
aeternum_set_warnings(aeternum_provinces)

add_executable(aeternum_provinces_cli provinces/main.cpp)
set_target_properties(aeternum_provinces_cli PROPERTIES OUTPUT_NAME aeternum_provinces)
target_link_libraries(aeternum_provinces_cli PRIVATE aeternum_provinces aeternum_editor aeternum_importer_lib nlohmann_json::nlohmann_json)
aeternum_set_warnings(aeternum_provinces_cli)

add_library(aeternum_importer_lib STATIC importer/pipeline.cpp importer/environment.cpp importer/climate.cpp importer/climate_history.cpp importer/climate_validation.cpp)
target_link_libraries(aeternum_importer_lib PUBLIC aeternum_world aeternum_map aeternum_geodata aeternum_provinces
    PRIVATE nlohmann_json::nlohmann_json)
aeternum_set_warnings(aeternum_importer_lib)

# Province editing session and reference layers (pure logic, used by the game).
add_library(aeternum_editor STATIC editor/reference.cpp editor/session.cpp)
target_link_libraries(aeternum_editor PUBLIC aeternum_provinces aeternum_geodata PRIVATE nlohmann_json::nlohmann_json)
aeternum_set_warnings(aeternum_editor)

add_executable(aeternum_import importer/main.cpp)
target_link_libraries(aeternum_import PRIVATE aeternum_importer_lib)
aeternum_set_warnings(aeternum_import)

if(AETERNUM_BUILD_APP)
    add_subdirectory(render)
    add_subdirectory(ui)
    add_subdirectory(app)
endif()

# Data of a region for the Godot 4 rendering prototype (prototype/godot4-render, docs/godot4-evaluation.md).
add_executable(aeternum_export export/main.cpp)
target_link_libraries(aeternum_export PRIVATE aeternum_game nlohmann_json::nlohmann_json)
aeternum_set_warnings(aeternum_export)

