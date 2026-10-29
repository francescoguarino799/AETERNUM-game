// Sea zones, navigation network and land-sea links (Phase 2.4, docs/seas.md).
// Small fixtures with explicit expected results, then the real data.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <set>
#include <sstream>

#include "geo/clip.hpp"
#include "geo/geometry.hpp"
#include "geo/layer_builder.hpp"
#include "provinces/checks.hpp"
#include "provinces/io.hpp"
#include "provinces/maritime.hpp"
#include "provinces/seas.hpp"
#include "provinces/topology.hpp"
#include "test_support.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;
using namespace aeternum::provinces;

namespace {

constexpr const char* kToday = "2026-10-26";

geo::Polygon rect(double x0, double y0, double x1, double y1) {
    geo::Polygon p;
    p.outer = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}};
    return p;
}

Province zone_of(const std::string& id, geo::MultiPolygon g, SeaCategory category = SeaCategory::Sea, bool isolated = false) {
    Province p;
    p.id = id;
    p.name = "Zona " + id;
    p.kind = ProvinceKind::Sea;
    p.sea = SeaInfo{category, {}, isolated, isolated ? "fixture: closed basin" : ""};
    p.generation_method = GenerationMethod::Automatic;
    p.geometry_source = GeometrySource::GeneratedDraft;
    p.notes = "fixture";
    p.source_refs.push_back({"natural_earth_5_1_2", "fixture", "", "", "5.1.2"});
    p.geometry = g;
    p.raw_geometry = closed_rings(g);
    p.geometry_type = "MultiPolygon";
    p.revision.geometry_hash = geometry_hash(g);
    p.revision.history.push_back({"2026-10-20", "automation:test", HistoryAction::Generated, std::nullopt, std::nullopt, "fixture",
                                  p.revision.geometry_hash, {}});
    derive_dates(p);
    return p;
}

Province land_of(const std::string& id, geo::MultiPolygon g) {
    Province p = zone_of(id, std::move(g));
    p.kind = ProvinceKind::Land;
    p.sea.reset();
    p.continent_id = "europe";
    return p;
}

Dataset set_of(const std::string& id, std::vector<Province> provinces, std::vector<Strait> straits = {}) {
    Dataset d;
    d.set.id = id;
    d.set.name = id;
    d.set.extent = {test::square(-200, -100, 400)};
    d.set.straits = std::move(straits);
    if (id == "mari") d.set.generation_method = "sea_zones";
    d.provinces = std::move(provinces);
    return d;
}

const NavEdge* edge(const NavigationGraph& g, const std::string& a, const std::string& b) {
    for (const NavEdge& e : g.edges) {
        if (e.a == std::min(a, b) && e.b == std::max(a, b)) return &e;
    }
    return nullptr;
}

const LandCoast* coast(const NavigationGraph& g, const std::string& province) {
    for (const LandCoast& c : g.coasts) {
        if (c.province == province) return &c;
    }
    return nullptr;
}

Report maritime(const std::vector<Dataset>& sets, const NavigationGraph& g, const geo::MultiPolygon* land = nullptr,
                const NavigationGraph* saved = nullptr) {
    MaritimeCheckOptions options;
    options.land = land;
    options.saved = saved;
    Report r;
    (void)check_maritime(sets, g, options, r);
    return r;
}

// Two basins joined by a channel 0.1 degrees wide at x = 1 (land north and south of it).
struct Channel {
    geo::MultiPolygon land{rect(0.9, 0.55, 1.1, 1.5), rect(0.9, -0.5, 1.1, 0.45)};
    geo::MultiPolygon west = geo::clip_difference({rect(0, -0.5, 1, 1.5)}, land);
    geo::MultiPolygon east = geo::clip_difference({rect(1, -0.5, 2, 1.5)}, land);
};

}  // namespace

// 1. An ocean split into zones that tile it and are connected.
TEST(Seas, OceanSplitIntoConnectedZones) {
    const geo::MultiPolygon ocean{rect(0, 0, 30, 20)};
    const auto cells = voronoi_split(ocean, {{5, 10}, {15, 10}, {25, 10}});
    ASSERT_EQ(cells.size(), 3u);
    double total = 0;
    for (const auto& c : cells) total += geo::area_km2(c);
    EXPECT_NEAR(total, geo::area_km2(ocean), geo::area_km2(ocean) * 1e-9) << "cells tile the ocean";
    EXPECT_LT(geo::area_km2(geo::clip_intersection(cells[0], cells[1])), 1e-6) << "cells do not overlap";
    const auto sets = std::vector<Dataset>{set_of("mari", {zone_of("a", cells[0], SeaCategory::Ocean), zone_of("b", cells[1], SeaCategory::Ocean),
                                                          zone_of("c", cells[2], SeaCategory::Ocean)})};
    const NavigationGraph g = build_navigation(sets, nullptr);
    ASSERT_NE(edge(g, "a", "b"), nullptr);
    ASSERT_NE(edge(g, "b", "c"), nullptr);
    EXPECT_EQ(edge(g, "a", "c"), nullptr) << "a and c do not touch";
    EXPECT_EQ(edge(g, "a", "b")->type, PassageType::OpenSea);
    EXPECT_NEAR(edge(g, "a", "b")->passage_km, 20 * 110.574, 30.0);
    EXPECT_EQ(g.components().size(), 1u);
    EXPECT_EQ(g.route("a", "c"), (std::vector<std::string>{"a", "b", "c"}));
}

// 2. Two seas separated by land: no link, no route.
TEST(Seas, SeasSeparatedByLandAreNotLinked) {
    const auto sets = std::vector<Dataset>{set_of("mari", {zone_of("west", {rect(0, 0, 1, 1)}), zone_of("east", {rect(2, 0, 3, 1)})}),
                                           set_of("terra", {land_of("istmo", {rect(1, 0, 2, 1)})})};
    const NavigationGraph g = build_navigation(sets, nullptr);
    EXPECT_EQ(edge(g, "west", "east"), nullptr);
    EXPECT_TRUE(g.route("west", "east").empty());
    EXPECT_EQ(g.components().size(), 2u);
    const Report r = maritime(sets, g);
    EXPECT_EQ(r.count("sea.isolated"), 2u) << "zones without passage are reported";
}

// 3. A valid passage through a declared strait, with its width.
TEST(Seas, StraitConnectsTwoSeas) {
    const Channel c;
    Strait s;
    s.id = "canale";
    s.name = "Canale";
    s.at = {0.98, 0.5};  // in the channel, west of the boundary between the zones
    s.position_source = "manual";
    s.zones = {"west", "east"};
    const auto sets = std::vector<Dataset>{set_of("mari", {zone_of("west", c.west), zone_of("east", c.east)}, {s}),
                                           set_of("terra", {land_of("nord", {rect(0.9, 0.55, 1.1, 1.5)}), land_of("sud", {rect(0.9, -0.5, 1.1, 0.45)})})};
    const NavigationGraph g = build_navigation(sets, &c.land);
    const NavEdge* e = edge(g, "west", "east");
    ASSERT_NE(e, nullptr);
    EXPECT_EQ(e->type, PassageType::Strait);
    EXPECT_EQ(e->strait, "canale");
    EXPECT_NEAR(e->passage_km, 0.1 * 110.574, 1.0) << "the passage is the width of the channel";
    ASSERT_EQ(g.straits.size(), 1u);
    EXPECT_TRUE(g.straits[0].in_water);
    EXPECT_TRUE(g.straits[0].connected);
    ASSERT_TRUE(g.straits[0].width_km.has_value());
    EXPECT_NEAR(*g.straits[0].width_km, 0.1 * 110.574, 1.0);
    EXPECT_EQ(g.straits[0].shores, (std::vector<std::string>{"nord", "sud"}));
    EXPECT_FALSE(maritime(sets, g, &c.land).has_errors());
}

// 4. A passage closed by land: the declared strait is reported, not invented.
TEST(Seas, PassageInterruptedByLand) {
    const geo::MultiPolygon land{rect(0.9, -0.5, 1.1, 1.5)};
    const geo::MultiPolygon west = geo::clip_difference({rect(0, -0.5, 1, 1.5)}, land);
    const geo::MultiPolygon east = geo::clip_difference({rect(1, -0.5, 2, 1.5)}, land);
    Strait s{"chiuso", "Chiuso", "", {1.0, 0.5}, "manual", {"west", "east"}, "open", sources::ReviewStatus::Draft, ""};
    const auto sets = std::vector<Dataset>{set_of("mari", {zone_of("west", west), zone_of("east", east)}, {s})};
    const NavigationGraph g = build_navigation(sets, &land);
    EXPECT_EQ(edge(g, "west", "east"), nullptr);
    const Report r = maritime(sets, g, &land);
    EXPECT_EQ(r.count("sea.strait_not_connected"), 1u);
    EXPECT_EQ(r.count("sea.strait_on_land"), 1u) << "the point lies on the land bridge";
}

// 5. A coastal province with its sea zone.
TEST(Seas, CoastalProvinceFacesItsZone) {
    // The coastal province has an inland neighbour: mainland, not an island.
    const auto sets = std::vector<Dataset>{set_of("mari", {zone_of("mare", {rect(0, 0, 1, 1)})}),
                                           set_of("terra", {land_of("costa", {rect(1, 0, 2, 1)}), land_of("entroterra", {rect(2, 0, 3, 1)})})};
    const NavigationGraph g = build_navigation(sets, nullptr);
    const LandCoast* c = coast(g, "costa");
    ASSERT_NE(c, nullptr);
    ASSERT_EQ(c->zones.size(), 1u);
    EXPECT_EQ(c->zones[0].zone, "mare");
    EXPECT_NEAR(c->zones[0].coast_km, 110.574, 3.0) << "the shared edge, plus a sample at each corner";
    EXPECT_EQ(c->island_parts, 0u) << "a stretch of mainland coast, not an island";
}

// 6. An interior province has no direct access to the sea.
TEST(Seas, InteriorProvinceHasNoCoast) {
    const auto sets = std::vector<Dataset>{set_of("mari", {zone_of("mare", {rect(0, 0, 1, 1)})}),
                                           set_of("terra", {land_of("costa", {rect(1, 0, 2, 1)}), land_of("interno", {rect(2, 0, 3, 1)})})};
    const NavigationGraph g = build_navigation(sets, nullptr);
    EXPECT_NE(coast(g, "costa"), nullptr);
    EXPECT_EQ(coast(g, "interno"), nullptr) << "touching a coastal province does not make it coastal";
}

// 7. An island surrounded by the sea.
TEST(Seas, IslandSurroundedBySea) {
    const auto sets = std::vector<Dataset>{set_of("mari", {zone_of("mare", {test::square_with_hole(0, 0, 3, 1)})}),
                                           set_of("terra", {land_of("isola", {test::square(1, 1, 1)})})};
    const NavigationGraph g = build_navigation(sets, nullptr);
    const LandCoast* c = coast(g, "isola");
    ASSERT_NE(c, nullptr);
    EXPECT_EQ(c->island_parts, 1u);
    EXPECT_NEAR(c->coast_km, 2 * 111.32 * std::cos(1.5 * 3.14159265 / 180) + 2 * 110.574, 5.0) << "the whole perimeter is coast";
}

// 8. An archipelago: islands stay separate provinces, no land border over water.
TEST(Seas, ArchipelagoIslandsStaySeparate) {
    geo::Polygon sea = rect(0, 0, 10, 3);
    for (const double x : {1.0, 4.0, 7.0}) sea.holes.push_back({{x, 1}, {x, 2}, {x + 1, 2}, {x + 1, 1}});
    const auto sets = std::vector<Dataset>{set_of("mari", {zone_of("mare", {sea})}),
                                           set_of("terra", {land_of("a", {test::square(1, 1, 1)}), land_of("b", {test::square(4, 1, 1)}),
                                                            land_of("c", {test::square(7, 1, 1)})})};
    const NavigationGraph g = build_navigation(sets, nullptr);
    for (const char* id : {"a", "b", "c"}) {
        ASSERT_NE(coast(g, id), nullptr) << id;
        EXPECT_EQ(coast(g, id)->island_parts, 1u) << id;
    }
    const AdjacencyGraph land = build_graph(sets, TopologyTolerances{});
    EXPECT_TRUE(std::none_of(land.edges.begin(), land.edges.end(), [](const GraphEdge& e) { return e.type == AdjacencyType::LandBorder; }))
        << "no land border across the water";
}

// 9. A multipart province with coasts on two islands.
TEST(Seas, MultipartProvinceHasSeveralCoasts) {
    geo::Polygon sea = rect(0, 0, 6, 3);
    sea.holes.push_back({{1, 1}, {1, 2}, {2, 2}, {2, 1}});
    sea.holes.push_back({{4, 1}, {4, 2}, {5, 2}, {5, 1}});
    const auto sets = std::vector<Dataset>{set_of("mari", {zone_of("mare", {sea})}),
                                           set_of("terra", {land_of("arcipelago", {test::square(1, 1, 1), test::square(4, 1, 1)})})};
    const NavigationGraph g = build_navigation(sets, nullptr);
    const LandCoast* c = coast(g, "arcipelago");
    ASSERT_NE(c, nullptr);
    EXPECT_EQ(c->island_parts, 2u);
    EXPECT_GT(c->coast_km, 800.0) << "both islands count";
}

// 10. A province on two seas.
TEST(Seas, ProvinceOnTwoSeas) {
    const auto sets = std::vector<Dataset>{set_of("mari", {zone_of("ovest", {rect(0, 0, 1, 2)}), zone_of("est", {rect(2, 0, 3, 2)})}),
                                           set_of("terra", {land_of("istmo", {rect(1, 0, 2, 2)})})};
    const NavigationGraph g = build_navigation(sets, nullptr);
    const LandCoast* c = coast(g, "istmo");
    ASSERT_NE(c, nullptr);
    ASSERT_EQ(c->zones.size(), 2u);
    EXPECT_EQ(c->zones[0].zone, "est");
    EXPECT_EQ(c->zones[1].zone, "ovest");
    EXPECT_EQ(edge(g, "ovest", "est"), nullptr) << "a coast on both sides is not a passage between them";
}

// 11. Two sea zones overlapping.
TEST(Seas, OverlappingZonesAreReported) {
    const auto sets = std::vector<Dataset>{set_of("mari", {zone_of("a", {rect(0, 0, 1, 1)}), zone_of("b", {rect(0.5, 0, 1.5, 1)})})};
    const Report r = maritime(sets, build_navigation(sets, nullptr));
    ASSERT_EQ(r.count("sea.overlap"), 1u);
    EXPECT_TRUE(r.has_errors());
}

// 12. Water no zone covers.
TEST(Seas, CoverageGapIsReported) {
    // World land everywhere except two seas and a strip of water between them.
    const geo::MultiPolygon land = geo::clip_difference(geo::rectangle(-180, -90, 180, 90), {rect(0, 0, 3, 1)});
    const auto sets = std::vector<Dataset>{set_of("mari", {zone_of("a", {rect(0, 0, 1, 1)}), zone_of("b", {rect(2, 0, 3, 1)})})};
    MaritimeCheckOptions options;
    options.land = &land;
    Report r;
    const MaritimeResult result = check_maritime(sets, build_navigation(sets, &land), options, r);
    ASSERT_GE(r.count("sea.gap"), 1u);
    EXPECT_NEAR(result.gap_km2, 111.32 * 110.574, 150.0);
    EXPECT_EQ(r.count("sea.on_land"), 0u);
}

// 13. A sea zone with an invalid geometry.
TEST(Seas, InvalidZoneGeometryIsAnError) {
    geo::Polygon bow;
    bow.outer = {{0, 0}, {1, 1}, {1, 0}, {0, 1}};
    const Dataset d = set_of("mari", {zone_of("farfalla", {bow})});
    Report r;
    check_integrity(d, r);
    EXPECT_GE(r.count("geometry.self_intersection"), 1u);
}

// 14. Links and straits that point to zones that do not exist.
TEST(Seas, LinkToUnknownZoneIsAnError) {
    Strait s{"fantasma", "Fantasma", "", {0.5, 0.5}, "manual", {"a", "nessuna"}, "open", sources::ReviewStatus::Draft, ""};
    const auto sets = std::vector<Dataset>{set_of("mari", {zone_of("a", {rect(0, 0, 1, 1)}), zone_of("b", {rect(1, 0, 2, 1)})}, {s})};
    NavigationGraph g = build_navigation(sets, nullptr);
    g.edges.push_back({"a", "zz_inesistente", PassageType::OpenSea, 100, {1, 0.5}, ""});
    const Report r = maritime(sets, g);
    EXPECT_EQ(r.count("sea.unknown_zone"), 1u);
    EXPECT_EQ(r.count("sea.strait_unknown_zone"), 1u);
}

// 15. Duplicate ids between zones, provinces and straits.
TEST(Seas, DuplicateIdsAreErrors) {
    Strait s{"a", "Doppione", "", {0.5, 0.5}, "manual", {"a", "b"}, "open", sources::ReviewStatus::Draft, ""};
    const auto sets = std::vector<Dataset>{set_of("mari", {zone_of("a", {rect(0, 0, 1, 1)}), zone_of("b", {rect(1, 0, 2, 1)})}, {s}),
                                           set_of("terra", {land_of("b", {rect(5, 0, 6, 1)})})};
    Report across;
    check_across_sets(sets, across);
    EXPECT_EQ(across.count("schema.duplicate_id"), 1u) << "zone b and province b";
    EXPECT_EQ(maritime(sets, build_navigation(sets, nullptr)).count("sea.strait_duplicate_id"), 1u);
}

// 16. Ids survive a regeneration, and a second run changes nothing.
TEST(Seas, IdsAreStableAcrossRegeneration) {
    Dataset d = set_of("mari", {});
    d.set.sea_zones = {{"golfo_a", "Golfo A", "Gulf A", SeaCategory::Gulf, "", {"Gulf A"}, std::nullopt, false, ""},
                       {"oceano_ovest", "Oceano ovest", "", SeaCategory::Ocean, "", {"Ocean"}, geo::LonLat{-20, 0}, false, ""},
                       {"oceano_est", "Oceano est", "", SeaCategory::Ocean, "", {"Ocean"}, geo::LonLat{20, 0}, false, ""}};
    const std::vector<MarineFeature> features = {{"Ocean", "ocean", {rect(-40, -10, 40, 10)}}, {"Gulf A", "gulf", {rect(-5, 8, 5, 10)}},
                                                 {"Tiny bay", "bay", {rect(30, 8, 31, 10)}}};
    const geo::MultiPolygon land{rect(-40, 9, 40, 30), rect(-40, -30, 40, -9)};
    GenerateOptions options;
    options.today = kToday;
    options.by = "automation:test";
    const GenerateResult first = generate_sea_zones(d, land, features, {}, options);
    EXPECT_FALSE(first.report.has_errors());
    EXPECT_EQ(first.created.size(), 3u);
    const Province* gulf = first.dataset.find("golfo_a");
    ASSERT_NE(gulf, nullptr);
    // Exact on the sphere: R^2 dlon (sin 9 - sin 8), the water between the land at 9 N and the ocean below 8 N.
    const double rad = 3.14159265358979 / 180;
    EXPECT_NEAR(*gulf->area_km2, 6371.0088 * 6371.0088 * 10 * rad * (std::sin(9 * rad) - std::sin(8 * rad)), 50.0) << "the gulf keeps its own water";
    const GenerateResult second = generate_sea_zones(first.dataset, land, features, {}, options);
    EXPECT_EQ(second.unchanged.size(), 3u);
    EXPECT_TRUE(second.created.empty() && second.updated.empty() && second.retired.empty());
    // The unlisted bay joined the zone it touches; the ocean was split by the seeds.
    const Province* east = second.dataset.find("oceano_est");
    ASSERT_NE(east, nullptr);
    EXPECT_TRUE(geo::point_in_multipolygon({30.5, 8.5}, east->geometry));
    EXPECT_TRUE(geo::point_in_multipolygon({10, 0}, east->geometry));
    EXPECT_FALSE(geo::point_in_multipolygon({-10, 0}, east->geometry));
    // A zone removed from set.json is retired, never reused.
    Dataset fewer = second.dataset;
    fewer.set.sea_zones.pop_back();
    const GenerateResult third = generate_sea_zones(fewer, land, features, {}, options);
    EXPECT_EQ(third.retired, (std::vector<std::string>{"oceano_est"}));
    EXPECT_NE(third.dataset.find_retired("oceano_est"), nullptr);
}

// 17. The graph and the sea zones survive saving and loading.
TEST(Seas, SerializationRoundTrip) {
    const Channel c;
    Strait s{"canale", "Canale", "Channel", {0.98, 0.5}, "manual", {"west", "east"}, "open", sources::ReviewStatus::Draft, ""};
    const auto sets = std::vector<Dataset>{set_of("mari", {zone_of("west", c.west), zone_of("east", c.east, SeaCategory::Gulf)}, {s}),
                                           set_of("terra", {land_of("nord", {rect(0.9, 0.55, 1.1, 1.5)})})};
    const NavigationGraph g = build_navigation(sets, &c.land);
    const std::string text = navigation_to_json(g);
    std::string error;
    const auto back = navigation_from_json(text, error);
    ASSERT_TRUE(back.has_value()) << error;
    EXPECT_EQ(navigation_to_json(*back), text);
    // Sea attributes in provinces.geojson.
    Report r;
    const auto loaded = parse_provinces(provinces_to_geojson("mari", sets[0].provinces, {}), "test", "mari", r, nullptr);
    ASSERT_TRUE(loaded.has_value());
    const auto east = std::find_if(loaded->begin(), loaded->end(), [](const Province& p) { return p.id == "east"; });
    ASSERT_NE(east, loaded->end());
    EXPECT_EQ(east->kind, ProvinceKind::Sea);
    ASSERT_TRUE(east->sea.has_value());
    EXPECT_EQ(east->sea->category, SeaCategory::Gulf);
    // And in the game map.
    world::WorldMap map;
    geo::IssueLog log;
    geo::LayerBuilder provinces_layer("provinces", geo::LayerKind::Fill);
    provinces_layer.add_polygons("nord", "Nord", "set", {rect(0.9, 0.55, 1.1, 1.5)}, log);
    map.layers.push_back(provinces_layer.finish());
    geo::LayerBuilder seas_layer("sea_zones", geo::LayerKind::Fill);
    seas_layer.add_polygons("west", "West", "sea", c.west, log);
    seas_layer.add_polygons("east", "East", "gulf", c.east, log);
    map.layers.push_back(seas_layer.finish());
    world::ProvinceRecord nord;
    nord.id = "nord";
    nord.area_km2 = 1;
    nord.label_point = {1.0, 1.0};
    nord.sea_zones = {0, 1};
    map.provinces = {nord};
    map.sea_zones = {{"west", "West", "sea", "Basin", "draft", false, {0.5, 0.5}, 10, 0, {{1, "strait", 11.1, {1, 0.5}, "canale"}}, {0}},
                     {"east", "East", "gulf", "Basin", "draft", false, {1.5, 0.5}, 10, 1, {{0, "strait", 11.1, {1, 0.5}, "canale"}}, {0}}};
    map.straits = {{"canale", "Canale", {1.0, 0.5}, 0, 1, 11.06, "manual", {0}}};
    const auto path = test::temp_dir("seas") / "seas.aegeo";
    ASSERT_EQ(world::write_world_map(path, map), "");
    const auto read = world::read_world_map(path, error);
    ASSERT_TRUE(read.has_value()) << error;
    ASSERT_EQ(read->sea_zones.size(), 2u);
    EXPECT_EQ(read->sea_zones[1].links[0].strait, "canale");
    EXPECT_EQ(read->provinces[0].sea_zones, (std::vector<std::uint32_t>{0, 1}));
    EXPECT_DOUBLE_EQ(read->straits[0].width_km, 11.06);
    EXPECT_TRUE(world::world_map_warnings(*read).empty());
    // A link to a zone that is not there stops the load.
    map.sea_zones[0].links[0].zone = 7;
    ASSERT_EQ(world::write_world_map(path, map), "");
    EXPECT_FALSE(world::read_world_map(path, error).has_value());
}

// 18. The saved graph is checked against the geometries.
TEST(Seas, SavedGraphMustMatchTheGeometries) {
    const auto sets = std::vector<Dataset>{set_of("mari", {zone_of("a", {rect(0, 0, 1, 1)}), zone_of("b", {rect(1, 0, 2, 1)}), zone_of("c", {rect(3, 0, 4, 1)}, SeaCategory::Sea, true)})};
    const NavigationGraph g = build_navigation(sets, nullptr);
    EXPECT_EQ(maritime(sets, g, nullptr, &g).count("sea.graph_mismatch"), 0u);
    NavigationGraph stale = g;
    stale.edges.push_back({"b", "c", PassageType::OpenSea, 50, {2.5, 0.5}, ""});
    EXPECT_EQ(maritime(sets, g, nullptr, &stale).count("sea.graph_mismatch"), 1u) << "b - c is not in the geometries";
    const Report r = maritime(sets, g);
    EXPECT_EQ(r.count(Level::Exception), 1u) << "c is isolated as declared";
    EXPECT_FALSE(r.has_errors());
}

// 19. Passages across the 180th meridian.
TEST(Seas, PassageAcrossTheAntimeridian) {
    const auto sets = std::vector<Dataset>{set_of("mari", {zone_of("est", {rect(170, 0, 180, 10)}), zone_of("ovest", {rect(-180, 0, -170, 10)})})};
    const NavigationGraph g = build_navigation(sets, nullptr);
    const NavEdge* e = edge(g, "est", "ovest");
    ASSERT_NE(e, nullptr) << "zones split at 180 degrees still share their boundary";
    EXPECT_NEAR(e->passage_km, 10 * 110.574, 15.0);
    // A Voronoi split of an area across the antimeridian keeps all of it.
    const geo::MultiPolygon pacific{rect(150, -10, 180, 10), rect(-180, -10, -150, 10)};
    const auto cells = voronoi_split(pacific, {{165, 0}, {-165, 0}});
    ASSERT_EQ(cells.size(), 2u);
    EXPECT_NEAR(geo::area_km2(cells[0]) + geo::area_km2(cells[1]), geo::area_km2(pacific), 1.0);
    EXPECT_TRUE(geo::point_in_multipolygon({-170, 0}, cells[1]));
    EXPECT_TRUE(geo::point_in_multipolygon({179, 0}, cells[0]));
}

// 20. Same data, same results.
TEST(Seas, ResultsAreRepeatable) {
    const Channel c;
    Strait s{"canale", "Canale", "", {0.98, 0.5}, "manual", {"west", "east"}, "open", sources::ReviewStatus::Draft, ""};
    const auto sets = std::vector<Dataset>{set_of("mari", {zone_of("west", c.west), zone_of("east", c.east)}, {s}),
                                           set_of("terra", {land_of("nord", {rect(0.9, 0.55, 1.1, 1.5)}), land_of("sud", {rect(0.9, -0.5, 1.1, 0.45)})})};
    EXPECT_EQ(navigation_to_json(build_navigation(sets, &c.land)), navigation_to_json(build_navigation(sets, &c.land)));
    Report a = maritime(sets, build_navigation(sets, &c.land), &c.land);
    Report b = maritime(sets, build_navigation(sets, &c.land), &c.land);
    a.sort();
    b.sort();
    std::ostringstream ta, tb;
    a.write_json(ta);
    b.write_json(tb);
    EXPECT_EQ(ta.str(), tb.str());
}

// Integration: the real sea set, its saved network and the land provinces.
TEST(Seas, RealSeaZonesAndNavigation) {
    Report load;
    std::vector<Dataset> sets;
    for (const auto& dir : dataset_dirs(test::source_dir() / "data/world/provinces")) {
        if (auto d = load_dataset(dir, load)) sets.push_back(std::move(*d));
    }
    const auto sea = std::find_if(sets.begin(), sets.end(), [](const Dataset& d) { return d.set.generation_method == "sea_zones"; });
    ASSERT_NE(sea, sets.end());
    EXPECT_GE(sea->provinces.size(), 100u);
    Report integrity;
    check_integrity(*sea, integrity);
    EXPECT_FALSE(integrity.has_errors());
    std::ifstream in(sea->dir / "navigation.json", std::ios::binary);
    ASSERT_TRUE(in.good()) << "run aeternum_provinces navigation --write";
    std::ostringstream text;
    text << in.rdbuf();
    std::string error;
    const auto saved = navigation_from_json(text.str(), error);
    ASSERT_TRUE(saved.has_value()) << error;
    // The saved network is what the geometries give (no land needed for links and coasts).
    const NavigationGraph now = build_navigation(sets, nullptr);
    MaritimeCheckOptions options;
    options.saved = &*saved;
    options.check_overlaps = false;  // ocean-sized zones: aeternum_provinces validate checks them
    Report r;
    (void)check_maritime(sets, now, options, r);
    for (const Issue& i : r.issues()) {
        if (i.level == Level::Error) ADD_FAILURE() << i.code << " " << i.province << ": " << i.message;
    }
    // Every zone but the declared inland seas reaches every other.
    const auto groups = saved->components();
    ASSERT_GE(groups.size(), 1u);
    for (std::size_t k = 1; k < groups.size(); ++k) {
        for (const std::string& id : groups[k]) EXPECT_TRUE(saved->zone(id) != nullptr && saved->zone(id)->isolated) << id;
    }
    for (const auto& [a, b] : std::vector<std::pair<std::string, std::string>>{{"atlantico_iberico", "mare_di_alboran"},
                                                                               {"mar_di_marmara", "mar_nero_occidentale"},
                                                                               {"mar_egeo", "mar_di_marmara"},
                                                                               {"la_manica", "mare_del_nord"},
                                                                               {"golfo_persico", "golfo_di_oman"},
                                                                               {"mar_rosso_meridionale", "golfo_di_aden"},
                                                                               {"mare_delle_andamane", "mar_cinese_meridionale_sud"}}) {
        EXPECT_NE(edge(*saved, a, b), nullptr) << a << " - " << b;
    }
    for (const StraitInfo& s : saved->straits) {
        EXPECT_TRUE(s.in_water) << s.id;
        EXPECT_TRUE(s.connected) << s.id;
    }
    EXPECT_FALSE(saved->route("mar_tirreno", "pacifico_giapponese").empty()) << "from the Tyrrhenian to Japan by sea";
    EXPECT_TRUE(saved->route("mar_tirreno", "mar_caspio").empty()) << "the Caspian is closed";
    EXPECT_GT(saved->coasts.size(), 1000u);
    for (const Province& p : sea->provinces) {
        EXPECT_NE(p.boundary_status, sources::ReviewStatus::Verified) << p.id << ": nothing is approved yet";
        EXPECT_TRUE(p.sea.has_value()) << p.id;
    }
}
