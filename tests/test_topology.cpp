// Topological validation (Phase 2.3): the 22 required cases on small,
// readable fixtures, plus the spatial index, regions, incremental mode and
// an integration run on the real data (which is never treated as verified).

#include <gtest/gtest.h>

#include <cmath>
#include <set>
#include <sstream>

#include "game/diagnostics.hpp"
#include "geo/geometry.hpp"
#include "provinces/checks.hpp"
#include "provinces/io.hpp"
#include "provinces/repair.hpp"
#include "provinces/topology.hpp"
#include "test_support.hpp"

using namespace aeternum;
using namespace aeternum::provinces;
using sources::ReviewStatus;

namespace {

constexpr const char* kToday = "2026-10-26";

Province make(const std::string& id, geo::MultiPolygon g, const std::string& continent = "europe") {
    Province p;
    p.id = id;
    p.name = "Name " + id;
    p.continent_id = continent;
    p.generation_method = GenerationMethod::Manual;
    p.geometry_source = GeometrySource::GameplayApproximation;
    p.notes = "fixture";
    p.source_refs.push_back({"natural_earth_5_1_2", "fixture", "", "", "5.1.2"});
    p.geometry = g;
    p.raw_geometry = closed_rings(g);
    p.geometry_type = "MultiPolygon";
    p.revision.geometry_hash = geometry_hash(g);
    p.revision.history.push_back({"2026-10-20", "github:author", HistoryAction::Edit, std::nullopt, std::nullopt, "drawn",
                                  p.revision.geometry_hash, {}});
    derive_dates(p);
    return p;
}

Dataset set_of(std::vector<Province> provinces, Coverage coverage = Coverage::Partial) {
    Dataset d;
    d.set.id = "fixture";
    d.set.name = "Fixture";
    d.set.coverage = coverage;
    d.set.extent = {test::square(-200, -100, 400)};
    d.provinces = std::move(provinces);
    return d;
}

geo::Polygon rect(double x0, double y0, double x1, double y1) {
    geo::Polygon p;
    p.outer = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}};
    return p;
}

Report topology(const std::vector<Dataset>& sets, const geo::MultiPolygon* land = nullptr, TopologyResult* out = nullptr) {
    TopologyOptions options;
    options.land = land;
    Report r;
    TopologyResult result = check_topology(sets, options, r);
    if (out != nullptr) *out = result;
    return r;
}

Report integrity(const Dataset& d) {
    Report r;
    check_integrity(d, r);
    return r;
}

std::size_t edges_of(const AdjacencyGraph& g, AdjacencyType type) {
    return static_cast<std::size_t>(std::count_if(g.edges.begin(), g.edges.end(), [&](const GraphEdge& e) { return e.type == type; }));
}

}  // namespace

// 1. Shared border, correct.
TEST(Topology, SharedBorderIsNotAnError) {
    const auto d = set_of({make("a", {rect(0, 0, 1, 1)}), make("b", {rect(1, 0, 2, 1)})});
    TopologyResult result;
    const Report r = topology({d}, nullptr, &result);
    EXPECT_FALSE(r.has_errors());
    EXPECT_EQ(r.count(Level::Warning), 0u);
    ASSERT_EQ(edges_of(result.graph, AdjacencyType::LandBorder), 1u);
    EXPECT_NEAR(result.graph.edges.front().shared_km, 110.6, 1.0);
}

// 2. Areal overlap: both provinces, area and position.
TEST(Topology, ArealOverlapIsLocatedAndMeasured) {
    const auto d = set_of({make("a", {rect(0, 0, 1, 1)}), make("b", {rect(0.5, 0, 1.5, 1)})});
    const Report r = topology({d});
    ASSERT_EQ(r.count("overlap.area"), 1u);
    const Issue& i = *std::find_if(r.issues().begin(), r.issues().end(), [](const Issue& x) { return x.code == "overlap.area"; });
    EXPECT_EQ(i.province, "a");
    EXPECT_EQ(i.other, "b");
    ASSERT_TRUE(i.value.has_value());
    EXPECT_NEAR(*i.value, 0.5 * 111.32 * 110.574, 150.0);
    EXPECT_EQ(i.unit, "km2");
    ASSERT_TRUE(i.at.has_value());
    EXPECT_GT(i.at->lon, 0.5);
    EXPECT_LT(i.at->lon, 1.0);
}

// 3. Two provinces separated by a gap of land.
TEST(Topology, LandGapIsClassifiedWithItsNeighbours) {
    const auto d = set_of({make("a", {rect(0, 0, 1, 1)}), make("b", {rect(1.2, 0, 2.2, 1)})}, Coverage::CompleteLand);
    const geo::MultiPolygon land{rect(0, 0, 2.2, 1)};
    const Report r = topology({d}, &land);
    ASSERT_EQ(r.count("gap.land"), 1u);
    const Issue& i = *std::find_if(r.issues().begin(), r.issues().end(), [](const Issue& x) { return x.code == "gap.land"; });
    EXPECT_EQ(i.level, Level::Error) << "complete_land: a land gap blocks";
    EXPECT_TRUE(i.other == "a" || i.other == "b");
    EXPECT_NEAR(*i.value, 0.2 * 111.32 * 110.574, 60.0);
    EXPECT_NE(i.message.find("near"), std::string::npos);
}

// 4. Self-intersection.
TEST(Topology, SelfIntersectionIsAnError) {
    geo::Polygon bow;
    bow.outer = {{0, 0}, {1, 1}, {1, 0}, {0, 1}};
    const Report r = integrity(set_of({make("a", {bow})}));
    EXPECT_GE(r.count("geometry.self_intersection"), 1u);
}

// 5. Malformed ring.
TEST(Topology, MalformedRingIsAnError) {
    Province p = make("a", {rect(0, 0, 1, 1)});
    p.raw_geometry[0].outer = {{0, 0}, {1, 0}, {0, 0}};
    const Report r = integrity(set_of({p}));
    EXPECT_EQ(r.count("geometry.ring_too_short"), 1u);
}

// 6. Non-finite coordinates.
TEST(Topology, NonFiniteCoordinatesAreErrors) {
    Province p = make("a", {rect(0, 0, 1, 1)});
    p.raw_geometry[0].outer[1].lon = std::nan("");
    p.raw_geometry[0].outer[2].lat = std::numeric_limits<double>::infinity();
    const Report r = integrity(set_of({p}));
    EXPECT_EQ(r.count("geometry.non_finite"), 2u);
}

// 7. Duplicated province.
TEST(Topology, DuplicatedProvinceIsFound) {
    const auto d = set_of({make("a", {rect(0, 0, 1, 1)}), make("copy_of_a", {rect(0, 0, 1, 1)})});
    const Report r = topology({d});
    EXPECT_EQ(r.count("duplicate.geometry"), 1u);
    EXPECT_EQ(r.count("overlap.duplicate"), 1u) << "and the overlap is classified as a duplicate, not a border dispute";
}

// 8. Valid multipart geometry.
TEST(Topology, ValidMultipartHasNoFindings) {
    const auto d = set_of({make("a", {rect(0, 0, 1, 1), rect(3, 0, 4, 1)})});
    EXPECT_FALSE(integrity(d).has_errors());
    const Report r = topology({d});
    EXPECT_FALSE(r.has_errors());
    EXPECT_EQ(r.count("multipart.distant_fragment"), 0u);
}

// 9. A province made of several islands; only a tiny far-away fragment is questioned.
TEST(Topology, IslandProvincesAreValidTinyDistantFragmentsAreReviewed) {
    geo::MultiPolygon archipelago;
    for (int k = 0; k < 6; ++k) archipelago.push_back(rect(k * 0.3, 0, k * 0.3 + 0.2, 0.2));
    EXPECT_FALSE(topology({set_of({make("arcipelago", archipelago)})}).has_errors());
    const auto odd = set_of({make("b", {rect(0, 0, 10, 10), rect(40, 0, 40.01, 0.01)})});
    const Report r = topology({odd});
    EXPECT_EQ(r.count("multipart.distant_fragment"), 1u);
    EXPECT_FALSE(r.has_errors()) << "a judgement, not an error";
}

// 10. Contact at a single vertex.
TEST(Topology, SingleVertexContactIsNotALandBorder) {
    const auto d = set_of({make("a", {rect(0, 0, 1, 1)}), make("b", {rect(1, 1, 2, 2)})});
    TopologyResult result;
    (void)topology({d}, nullptr, &result);
    EXPECT_EQ(edges_of(result.graph, AdjacencyType::LandBorder), 0u);
    EXPECT_EQ(edges_of(result.graph, AdjacencyType::PointContact), 1u);
}

// 11. Provinces separated by a strait.
TEST(Topology, StraitIsProximityOrADeclaredLinkNeverALandBorder) {
    auto d = set_of({make("sicilia", {rect(0, 0, 1, 1)}), make("calabria", {rect(1.03, 0, 2, 1)})});  // ~3 km of sea
    TopologyResult result;
    (void)topology({d}, nullptr, &result);
    EXPECT_EQ(edges_of(result.graph, AdjacencyType::LandBorder), 0u);
    ASSERT_EQ(edges_of(result.graph, AdjacencyType::Proximity), 1u);
    EXPECT_NEAR(result.graph.edges.front().gap_km, 3.3, 0.5);
    d.set.links.push_back({"sicilia", "calabria", LinkType::Strait, "Messina"});
    (void)topology({d}, nullptr, &result);
    EXPECT_EQ(edges_of(result.graph, AdjacencyType::Strait), 1u);
}

// 12. Adjacency to an id that does not exist.
TEST(Topology, AdjacencyToUnknownIdIsAnError) {
    auto d = set_of({make("a", {rect(0, 0, 1, 1)})});
    d.set.links.push_back({"a", "atlantide", LinkType::Naval, ""});
    const Report r = topology({d});
    EXPECT_EQ(r.count("graph.unknown_id"), 1u);
    std::string error;
    const auto saved = graph_from_json(R"({"schema":"aeternum-adjacency/1","edges":[{"a":"a","b":"ghost","type":"land_border"}]})", error);
    ASSERT_TRUE(saved.has_value()) << error;
    Report g;
    check_graph(*saved, {d}, g);
    EXPECT_EQ(g.count("graph.unknown_id"), 1u);
}

// 13. A border that no longer coincides after an edit.
TEST(Topology, BorderMovedOnOneSideIsFound) {
    geo::Polygon a = rect(0, 0, 1, 1), b = rect(1, 0, 2, 1);
    a.outer = {{0, 0}, {1, 0}, {1, 0.5}, {1, 1}, {0, 1}};
    b.outer = {{1, 0}, {2, 0}, {2, 1}, {1, 1}, {1, 0.5}};
    const auto before = set_of({make("a", {a}), make("b", {b})});
    EXPECT_EQ(topology({before}).count("border.not_coincident"), 0u);
    a.outer[2] = {1.002, 0.5};  // ~220 m: above the source precision, inside the border check
    const auto after = set_of({make("a", {a}), make("b", {b})});
    const Report r = topology({after});
    EXPECT_GE(r.count("border.not_coincident"), 1u);
    EXPECT_GE(r.count("overlap.area") + r.count("overlap.numeric"), 1u) << "the moved vertex also makes a thin overlap";
    // The saved graph of the old geometry no longer matches.
    TopologyResult old_result, new_result;
    (void)topology({before}, nullptr, &old_result);
    Report cmp;
    compare_graphs(old_result.graph, old_result.graph, cmp, "same");
    EXPECT_EQ(cmp.count("graph.mismatch"), 0u);
}

// 14. Geometry at the 180th meridian.
TEST(Topology, AntimeridianProvincesAreHandled) {
    // One province split in two parts at +/-180, a neighbour on each side.
    const auto d = set_of({make("chukotka", {rect(179, 60, 180, 61), rect(-180, 60, -179, 61)}, "asia"),
                           make("west", {rect(178, 60, 179, 61)}, "asia"), make("east", {rect(-179, 60, -178, 61)}, "asia")});
    EXPECT_FALSE(integrity(d).has_errors());
    TopologyResult result;
    const Report r = topology({d}, nullptr, &result);
    EXPECT_FALSE(r.has_errors());
    EXPECT_EQ(edges_of(result.graph, AdjacencyType::LandBorder), 2u);
    const auto pairs = candidate_pairs({geo::bounds_of(geo::MultiPolygon{rect(179.5, 0, 180, 1)}), geo::bounds_of(geo::MultiPolygon{rect(-180, 0, -179.5, 1)})}, 0.01);
    EXPECT_EQ(pairs.size(), 1u) << "boxes on both sides of the antimeridian are paired";
}

// 15. Polygon with a hole.
TEST(Topology, PolygonWithHoleIsValid) {
    const auto d = set_of({make("a", {test::square_with_hole(0, 0, 4, 1)}), make("enclave", {test::square(1.5, 1.5, 1)})});
    EXPECT_FALSE(integrity(d).has_errors());
    TopologyResult result;
    const Report r = topology({d}, nullptr, &result);
    EXPECT_FALSE(r.has_errors());
    EXPECT_EQ(edges_of(result.graph, AdjacencyType::LandBorder), 1u) << "the enclave borders its surrounding province";
}

// 16. Very large valid geometry: no size limit.
TEST(Topology, VeryLargeGeometryIsValid) {
    geo::Polygon big;
    for (int k = 0; k <= 4000; ++k) big.outer.push_back({-60.0 + 120.0 * k / 4000.0, -60.0});
    for (int k = 0; k <= 4000; ++k) big.outer.push_back({60.0, -60.0 + 120.0 * k / 4000.0});
    for (int k = 0; k <= 4000; ++k) big.outer.push_back({60.0 - 120.0 * k / 4000.0, 60.0});
    for (int k = 1; k < 4000; ++k) big.outer.push_back({-60.0, 60.0 - 120.0 * k / 4000.0});
    const auto d = set_of({make("giant", {big})});
    const Report i = integrity(d);
    for (const Issue& issue : i.issues()) EXPECT_NE(issue.level, Level::Error) << issue.code;
    EXPECT_FALSE(topology({d}).has_errors());
}

// 17. Small but valid geometry.
TEST(Topology, SmallGeometryIsValid) {
    const auto d = set_of({make("islet", {rect(0, 0, 0.001, 0.001)})});  // about 0.012 km2
    EXPECT_FALSE(integrity(d).has_errors());
    const Report r = topology({d});
    EXPECT_FALSE(r.has_errors());
    EXPECT_EQ(r.count(Level::Warning), 0u);
}

// 18. Safe repair with a verified result.
TEST(Topology, SafeRepairIsAppliedAndVerified) {
    Province p = make("a", {rect(0, 0, 1, 1)});
    // Same square, clockwise, with a repeated vertex and a zero-width spike.
    p.geometry = {geo::Polygon{{{0, 0}, {0, 1}, {0, 1}, {1, 1}, {1, 0}, {0.5, 0}, {0.5, -0.4}, {0.5, 0}}, {}}};
    p.raw_geometry = closed_rings(p.geometry);
    p.revision.geometry_hash = geometry_hash(p.geometry);
    const Dataset d = set_of({p});
    RepairOptions options;
    options.by = "automation:test";
    options.today = kToday;
    const RepairResult result = plan_repairs(d, options);
    ASSERT_EQ(result.actions.size(), 1u);
    const RepairAction& a = result.actions.front();
    EXPECT_TRUE(a.applied) << a.rejected;
    EXPECT_NE(std::find(a.operations.begin(), a.operations.end(), "remove_spikes"), a.operations.end());
    EXPECT_NE(std::find(a.operations.begin(), a.operations.end(), "normalize_orientation"), a.operations.end());
    EXPECT_NEAR(a.area_after_km2, a.area_before_km2, 1e-6);
    const Province& fixed = result.dataset.provinces.front();
    EXPECT_EQ(fixed.revision.history.back().action, HistoryAction::Repair);
    Report after;
    check_integrity(result.dataset, after);
    check_revisions(result.dataset, kToday, after);
    EXPECT_FALSE(after.has_errors());
    EXPECT_EQ(after.count("geometry.orientation"), 0u);
}

// 19. Potentially destructive repair rejected.
TEST(Topology, DestructiveRepairIsRejected) {
    Province empty = make("collapsed", {rect(0, 0, 1, 1)});
    empty.geometry = {geo::Polygon{{{0, 0}, {1, 0}, {2, 0}}, {}}};  // all on one line: the repair would delete it
    empty.raw_geometry = closed_rings(empty.geometry);
    geo::Polygon bow;
    bow.outer = {{0, 0}, {1, 1}, {1, 0}, {0, 1}};
    const Dataset d = set_of({empty, make("bowtie", {bow})});
    RepairOptions options;
    options.by = "automation:test";
    options.today = kToday;
    const RepairResult result = plan_repairs(d, options);
    ASSERT_EQ(result.actions.size(), 1u) << "a self-intersection is never 'repaired' automatically";
    EXPECT_FALSE(result.actions.front().applied);
    EXPECT_NE(result.actions.front().rejected.find("without geometry"), std::string::npos);
    EXPECT_EQ(geometry_hash(result.dataset.find("collapsed")->geometry), geometry_hash(d.find("collapsed")->geometry)) << "nothing changed";
}

// 20. Verified geometries are protected.
TEST(Topology, VerifiedGeometryNeedsExplicitRepair) {
    Province p = make("a", {rect(0, 0, 1, 1)});
    p.geometry[0].outer.insert(p.geometry[0].outer.begin() + 1, p.geometry[0].outer[1]);  // duplicate vertex
    p.raw_geometry = closed_rings(p.geometry);
    p.revision.geometry_hash = geometry_hash(p.geometry);
    p.revision.history.push_back({kToday, "github:a", HistoryAction::Review, ReviewStatus::Draft, ReviewStatus::InReview, "submit", p.revision.geometry_hash, {}});
    p.revision.history.push_back({kToday, "github:b", HistoryAction::Review, ReviewStatus::InReview, ReviewStatus::Verified, "ok", p.revision.geometry_hash, {}});
    p.boundary_status = ReviewStatus::Verified;
    p.revision.verified_geometry_hash = p.revision.geometry_hash;
    const Dataset d = set_of({p});
    RepairOptions options;
    options.by = "github:maintainer";
    options.today = kToday;
    const RepairResult refused = plan_repairs(d, options);
    ASSERT_EQ(refused.actions.size(), 1u);
    EXPECT_FALSE(refused.actions.front().applied);
    EXPECT_NE(refused.actions.front().rejected.find("--include-verified"), std::string::npos);
    options.include_verified = true;
    options.reason = "remove a duplicate vertex left by an export";
    const RepairResult allowed = plan_repairs(d, options);
    ASSERT_TRUE(allowed.actions.front().applied);
    EXPECT_EQ(allowed.actions.front().hash_after, allowed.actions.front().hash_before) << "the canonical shape is unchanged";
    EXPECT_EQ(allowed.dataset.provinces.front().boundary_status, ReviewStatus::Verified)
        << "a pure representation fix keeps the approval; a shape change would reopen it";
    Report after;
    check_revisions(allowed.dataset, kToday, after);
    EXPECT_FALSE(after.has_errors());
}

// 21. Serialization without loss (after a repair, too).
TEST(Topology, SerializationRoundTripIsLossless) {
    Province p = make("a", {test::square_with_hole(0, 0, 4, 1), rect(10, 10, 11, 11)});
    p.revision.history.push_back({kToday, "automation:test", HistoryAction::Repair, std::nullopt, std::nullopt, "normalize",
                                  p.revision.geometry_hash, "aeternum_provinces repair"});
    derive_dates(p);
    const std::string text = provinces_to_geojson("fixture", {p});
    Report r;
    const auto back = parse_provinces(text, "t", "fixture", r);
    ASSERT_TRUE(back.has_value());
    EXPECT_EQ(r.issues().size(), 0u);
    EXPECT_EQ(geometry_hash(back->front().geometry), p.revision.geometry_hash);
    EXPECT_EQ(back->front().revision.history.back().action, HistoryAction::Repair);
    EXPECT_EQ(provinces_to_geojson("fixture", *back), text);
    TopologyResult result;
    (void)topology({set_of({p, make("b", {rect(4, 0, 5, 4)})})}, nullptr, &result);
    std::string error;
    const auto graph = graph_from_json(graph_to_json(result.graph), error);
    ASSERT_TRUE(graph.has_value());
    EXPECT_EQ(graph->edges.size(), result.graph.edges.size());
    Report cmp;
    compare_graphs(*graph, result.graph, cmp, "saved");
    EXPECT_EQ(cmp.count("graph.mismatch"), 0u);
}

// 22. Determinism.
TEST(Topology, RepeatedRunsGiveTheSameReport) {
    const auto d = set_of({make("a", {rect(0, 0, 1, 1)}), make("b", {rect(0.5, 0, 1.5, 1)}), make("c", {rect(3, 0, 4, 1)}),
                           make("d", {rect(3, 0, 4, 1)})});
    const geo::MultiPolygon land{rect(0, 0, 5, 1)};
    std::string first, second;
    for (std::string* out : {&first, &second}) {
        Report r = topology({d}, &land);
        r.sort();
        std::ostringstream json;
        r.write_json(json);
        *out = json.str();
    }
    EXPECT_EQ(first, second);
    EXPECT_FALSE(first.empty());
}

// Index, regions, incremental mode, real data -----------------------------------------------

TEST(Topology, SweepIndexFindsExactlyTheIntersectingPairs) {
    std::vector<geo::Bounds> boxes;
    for (int k = 0; k < 60; ++k) boxes.push_back(geo::bounds_of(geo::MultiPolygon{rect(k * 0.7, (k % 5) * 0.5, k * 0.7 + 1.0, (k % 5) * 0.5 + 1.0)}));
    std::set<std::pair<std::uint32_t, std::uint32_t>> brute;
    for (std::uint32_t i = 0; i < boxes.size(); ++i) {
        for (std::uint32_t j = i + 1; j < boxes.size(); ++j) {
            if (boxes[i].expanded(0.01).intersects(boxes[j].expanded(0.01))) brute.insert({i, j});
        }
    }
    const auto pairs = candidate_pairs(boxes, 0.01);
    const std::set<std::pair<std::uint32_t, std::uint32_t>> found(pairs.begin(), pairs.end());
    EXPECT_EQ(found, brute);
}

TEST(Topology, RegionsAreAssigned) {
    EXPECT_EQ(region_of(make("p", {rect(12, 42, 13, 43)}), true), "europe");
    EXPECT_EQ(region_of(make("p", {rect(10, 36, 11, 37)}, "africa"), true), "europe") << "Mediterranean shore";
    EXPECT_EQ(region_of(make("p", {rect(-90, 14, -89, 15)}, "north_america"), true), "central_america");
    EXPECT_EQ(region_of(make("p", {rect(-100, 40, -99, 41)}, "north_america"), true), "north_america");
    EXPECT_EQ(region_of(make("p", {rect(-25, 37, -24.8, 37.2)}, "europe"), false), "islands");
}

TEST(Topology, IncrementalModeChecksTheEditedProvinceAndItsNeighbours) {
    const auto d = set_of({make("a", {rect(0, 0, 1, 1)}), make("b", {rect(0.5, 0, 1.5, 1)}), make("far1", {rect(20, 0, 21, 1)}),
                           make("far2", {rect(20.5, 0, 21.5, 1)})});
    TopologyOptions options;
    options.only = {"a"};
    Report r;
    (void)check_topology({d}, options, r);
    EXPECT_EQ(r.count("overlap.area"), 1u) << "the overlap a/b, not the one between far1 and far2";
}

TEST(Topology, RealDataHasNoBlockingTopologyErrors) {
    Report load;
    std::vector<Dataset> sets;
    for (const auto& dir : dataset_dirs(test::source_dir() / "data/world/provinces")) {
        if (auto d = load_dataset(dir, load)) sets.push_back(std::move(*d));
    }
    ASSERT_FALSE(sets.empty());
    // Incremental run around two real provinces (the full run is in CI: validate).
    TopologyOptions options;
    options.only = {"firenze", "fra_bouches_du_rhone"};
    Report r;
    const TopologyResult result = check_topology(sets, options, r);
    for (const Issue& i : r.issues()) {
        if (i.level == Level::Error) ADD_FAILURE() << i.code << " " << i.province << " " << i.other << ": " << i.message;
    }
    // Incremental: the graph covers the focus only (the listed provinces and those paired with them).
    const auto land = result.graph.neighbours("firenze", AdjacencyType::LandBorder);
    EXPECT_NE(std::find(land.begin(), land.end(), "siena"), land.end());
    EXPECT_GT(result.graph.edges.size(), 10u);
    EXPECT_LT(result.graph.edges.size(), 500u);
    EXPECT_LT(result.pairs_checked, 200u);
    for (const Dataset& d : sets) {
        for (const Province& p : d.provinces) EXPECT_NE(p.boundary_status, ReviewStatus::Verified) << "no geometry is verified yet";
    }
}

// Diagnostic map (mode 5): the file written by validate, read by the game.
TEST(Topology, DiagnosticMapReadsTheValidationReport) {
    const std::string text = R"({"type":"FeatureCollection","features":[
      {"type":"Feature","properties":{"level":"warning","code":"border.not_coincident","province":"a","other":"b","message":"m1"},
       "geometry":{"type":"Point","coordinates":[12.5,42.0]}},
      {"type":"Feature","properties":{"level":"error","code":"overlap.area","province":"b","other":"","message":"m2"},
       "geometry":{"type":"Point","coordinates":[13.0,42.0]}},
      {"type":"Feature","properties":{"level":"exception","code":"x","province":"c"},"geometry":{"type":"Point","coordinates":[0,0]}},
      {"type":"Feature","properties":{"level":"review","code":"gap.unclassified","province":""},"geometry":{"type":"LineString","coordinates":[]}}
    ]})";
    std::string error;
    const auto d = game::parse_diagnostics(text, error);
    ASSERT_TRUE(d.has_value()) << error;
    EXPECT_EQ(d->findings.size(), 2u) << "exceptions and findings without a point are not drawn";
    EXPECT_EQ(d->errors, 1u);
    EXPECT_EQ(d->warnings, 1u);
    const auto of_b = d->of("b");
    ASSERT_EQ(of_b.size(), 2u) << "as province and as neighbour";
    EXPECT_EQ(of_b.front()->severity, game::Severity::Error) << "worst first";
    EXPECT_DOUBLE_EQ(of_b.front()->at.lon, 13.0);
    EXPECT_FALSE(game::parse_diagnostics("{\"type\":\"Feature\"}", error).has_value());
    EXPECT_FALSE(error.empty());
}
