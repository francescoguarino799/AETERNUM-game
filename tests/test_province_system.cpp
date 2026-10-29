// Official province system: format, validator, adjacency, coverage,
// draft generation, edit/review protection and source integration.

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>
#include <sstream>

#include "geo/geometry.hpp"
#include "geodata/geodata.hpp"
#include "provinces/checks.hpp"
#include "provinces/edit.hpp"
#include "provinces/generate.hpp"
#include "provinces/io.hpp"
#include "sources/parse.hpp"
#include "test_support.hpp"

using namespace aeternum;
using namespace aeternum::provinces;
using sources::ReviewStatus;

namespace {

constexpr const char* kToday = "2026-10-23";

geo::Ring closed(geo::Ring r) {
    r.push_back(r.front());
    return r;
}

// A province whose raw rings are closed, as they are in a file.
Province make_province(const std::string& id, geo::MultiPolygon open_geometry,
                       GenerationMethod method = GenerationMethod::Manual) {
    Province p;
    p.id = id;
    p.name = "Name " + id;
    p.continent_id = "europe";
    p.generation_method = method;
    p.geometry_source = method == GenerationMethod::Automatic ? GeometrySource::GeneratedDraft : GeometrySource::GameplayApproximation;
    p.notes = "test geometry";
    p.source_refs.push_back({"natural_earth_5_1_2", "test coastline", "", "", "5.1.2"});
    p.geometry = open_geometry;
    p.raw_geometry = closed_rings(open_geometry);
    p.geometry_type = "MultiPolygon";
    p.revision.geometry_hash = geometry_hash(p.geometry);
    p.revision.history.push_back({kToday, "github:author", HistoryAction::Edit, std::nullopt, std::nullopt, "drawn",
                                  p.revision.geometry_hash, {}});
    derive_dates(p);
    return p;
}

Dataset make_dataset(std::vector<Province> provinces, Coverage coverage = Coverage::Partial) {
    Dataset d;
    d.set.id = "test_set";
    d.set.name = "Test";
    d.set.coverage = coverage;
    d.set.extent = {test::square(-10, -10, 60)};
    d.provinces = std::move(provinces);
    return d;
}

std::size_t count(const Report& r, const std::string& code) { return r.count(code); }

Report integrity(const Dataset& d) {
    Report r;
    check_integrity(d, r);
    return r;
}

Report revisions(const Dataset& d) {
    Report r;
    check_revisions(d, kToday, r);
    return r;
}

sources::Registry test_registry() {
    geo::IssueLog log;
    auto registry = sources::load_registry(test::source_dir() / "data/sources/registry.json", log);
    EXPECT_TRUE(registry.has_value());
    return registry.value_or(sources::Registry{});
}

}  // namespace

// --- format -------------------------------------------------------------------

TEST(ProvinceFormat, SaveAndLoadRoundTrip) {
    Province a = make_province("alpha", {test::square_with_hole(0, 0, 4, 1), test::square(10, 0, 1)});
    a.region_id = "north";
    a.area_km2 = geo::area_km2(a.geometry);
    a.revision.history.push_back({kToday, "github:reviewer", HistoryAction::Review, ReviewStatus::Draft,
                                  ReviewStatus::InReview, "please check", a.revision.geometry_hash, {}});
    a.boundary_status = ReviewStatus::InReview;
    const std::string text = provinces_to_geojson("test_set", {a});
    Report report;
    const auto loaded = parse_provinces(text, "roundtrip", "test_set", report);
    ASSERT_TRUE(loaded.has_value());
    EXPECT_EQ(report.issues().size(), 0u);
    ASSERT_EQ(loaded->size(), 1u);
    const Province& b = loaded->front();
    EXPECT_EQ(b.id, "alpha");
    EXPECT_EQ(b.region_id, "north");
    EXPECT_EQ(b.boundary_status, ReviewStatus::InReview);
    EXPECT_EQ(b.generation_method, GenerationMethod::Manual);
    ASSERT_EQ(b.geometry.size(), 2u);
    EXPECT_EQ(b.geometry[0].holes.size(), 1u);
    EXPECT_EQ(b.raw_geometry[0].outer.front(), b.raw_geometry[0].outer.back()) << "rings are written closed";
    EXPECT_EQ(geometry_hash(b.geometry), a.revision.geometry_hash) << "geometry survives the round trip exactly";
    ASSERT_EQ(b.revision.history.size(), 2u);
    EXPECT_EQ(b.revision.history[1].to, ReviewStatus::InReview);
    EXPECT_EQ(b.source_refs.front().source, "natural_earth_5_1_2");
    EXPECT_EQ(provinces_to_geojson("test_set", *loaded), text) << "writing is canonical and stable";
}

TEST(ProvinceFormat, HashIgnoresCosmeticDifferences) {
    const geo::MultiPolygon base{test::square(0, 0, 2), test::square(5, 5, 1)};
    geo::MultiPolygon rotated = base;
    std::rotate(rotated[0].outer.begin(), rotated[0].outer.begin() + 2, rotated[0].outer.end());
    geo::MultiPolygon reversed = base;
    std::reverse(reversed[1].outer.begin(), reversed[1].outer.end());
    const geo::MultiPolygon reordered{base[1], base[0]};
    geo::MultiPolygon noisy = base;
    noisy[0].outer[1].lon += 1e-9;
    EXPECT_EQ(geometry_hash(base), geometry_hash(rotated));
    EXPECT_EQ(geometry_hash(base), geometry_hash(reversed));
    EXPECT_EQ(geometry_hash(base), geometry_hash(reordered));
    EXPECT_EQ(geometry_hash(base), geometry_hash(noisy)) << "below 1e-7 degrees";
    geo::MultiPolygon moved = base;
    moved[0].outer[1].lon += 0.001;
    EXPECT_NE(geometry_hash(base), geometry_hash(moved));
    EXPECT_EQ(geometry_hash(base).rfind("sha256:", 0), 0u);
}

TEST(ProvinceFormat, SetFileIsParsedAndChecked) {
    Report report;
    const auto set = parse_set(R"({
        "schema": "aeternum-province-set/2", "id": "demo", "name": "Demo", "coverage": "complete_land",
        "extent": [[0,0],[10,0],[10,10],[0,10]],
        "regions": [{"id": "north", "name": "North"}],
        "generation": {"method": "voronoi_land", "seeds": [{"id": "a", "seed": [2,2]}, {"id": "b", "seed": [20,20]}]},
        "links": [{"a": "a", "b": "b", "type": "strait", "note": "test"}],
        "exceptions": [{"code": "coverage.gap", "note": "lagoon"}]
    })", "set.json", report);
    ASSERT_TRUE(set.has_value());
    EXPECT_EQ(report.issues().size(), 0u);
    EXPECT_EQ(set->coverage, Coverage::CompleteLand);
    EXPECT_EQ(set->seeds.size(), 2u);
    EXPECT_EQ(set->links.front().type, LinkType::Strait);
    Dataset d = make_dataset({make_province("a", {test::square(1, 1, 2)})});
    d.set = *set;
    d.set.extent = {test::square(0, 0, 10)};
    const Report checks = integrity(d);
    EXPECT_EQ(count(checks, "seed.outside_extent"), 1u);
    EXPECT_EQ(count(checks, "seed.without_province"), 1u);
    EXPECT_EQ(count(checks, "links.unknown_province"), 1u);
}

TEST(ProvinceFormat, SchemaErrorsAreReported) {
    Report report;
    (void)parse_set(R"({"schema": "aeternum-province-set/1", "id": "x", "name": "X", "coverage": "everything",
                        "extent": [[0,0],[1,0]]})", "set.json", report);
    EXPECT_EQ(count(report, "schema.version"), 1u);
    EXPECT_EQ(count(report, "schema.enum"), 1u);
    EXPECT_EQ(count(report, "schema.extent"), 1u);
    Report features;
    (void)parse_provinces(R"({"type":"FeatureCollection","aeternum_schema":"aeternum-provinces/1","set":"x","features":[
        {"type":"Feature","properties":{"id":"a","name":"A","boundary_status":"approved","generation_method":"automatic",
         "geometry_source":"generated_draft"},"geometry":{"type":"Polygon","coordinates":[[[0,0],[1,0],[1,1],[0,0]]]}}]})",
                          "p.geojson", "x", features);
    EXPECT_EQ(count(features, "schema.enum"), 1u) << "unknown boundary_status";
    EXPECT_EQ(count(features, "schema.required"), 1u) << "missing revision";
}

TEST(ProvinceFormat, IdsMustBeValidAndUnique) {
    Dataset d = make_dataset({make_province("alpha", {test::square(0, 0, 1)}), make_province("alpha", {test::square(3, 0, 1)}),
                              make_province("Bad Id", {test::square(6, 0, 1)})});
    d.provinces[0].region_id = "nowhere";
    d.provinces[1].continent_id = "atlantis";
    const Report r = integrity(d);
    EXPECT_EQ(count(r, "schema.duplicate_id"), 1u);
    EXPECT_EQ(count(r, "schema.bad_id"), 1u);
    EXPECT_EQ(count(r, "schema.unknown_region"), 1u);
    EXPECT_EQ(count(r, "schema.unknown_continent"), 1u);
}

// --- geometry integrity --------------------------------------------------------------

TEST(ProvinceGeometry, ValidPolygonHasNoIssues) {
    const Report r = integrity(make_dataset({make_province("ok", {test::square_with_hole(0, 0, 4, 1)})}));
    EXPECT_EQ(r.issues().size(), 0u);
}

TEST(ProvinceGeometry, RingProblemsAreLocated) {
    Province p = make_province("bad", {test::square(0, 0, 4)});
    p.raw_geometry[0].outer.pop_back();  // unclosed
    p.raw_geometry.push_back(geo::Polygon{{{10, 10}, {11, 10}, {10, 10}}, {}});  // too short
    p.raw_geometry.push_back(geo::Polygon{closed({{20, 0}, {21, 0}, {21, 0}, {21, 1}, {20, 1}}), {}});  // duplicate
    p.raw_geometry.push_back(geo::Polygon{closed({{30, 0}, {30, 1}, {31, 1}, {31, 0}}), {}});  // clockwise
    p.raw_geometry.push_back(geo::Polygon{closed({{40, 0}, {41, 0}, {42, 0}}), {}});  // degenerate
    p.raw_geometry.push_back(geo::Polygon{closed({{0, 95}, {1, 95}, {1, 96}}), {}});  // out of range
    p.geometry = open_rings(p.raw_geometry);
    const Report r = integrity(make_dataset({p}));
    EXPECT_EQ(count(r, "geometry.ring_unclosed"), 1u);
    EXPECT_EQ(count(r, "geometry.ring_too_short"), 1u);
    EXPECT_EQ(count(r, "geometry.duplicate_vertex"), 1u);
    EXPECT_EQ(count(r, "geometry.orientation"), 1u);
    EXPECT_EQ(count(r, "geometry.degenerate_ring"), 1u);
    EXPECT_GE(count(r, "geometry.out_of_range"), 1u);
    for (const Issue& i : r.issues()) {
        if (i.code == "geometry.duplicate_vertex") {
            EXPECT_EQ(i.polygon, 2);
            EXPECT_EQ(i.vertex, 2);
        }
    }
}

TEST(ProvinceGeometry, SelfIntersectionIsAnErrorWithItsLocation) {
    Province p = make_province("bow", {geo::Polygon{{{0, 0}, {2, 2}, {2, 0}, {0, 2}}, {}}});
    const Report r = integrity(make_dataset({p}));
    ASSERT_EQ(count(r, "geometry.self_intersection"), 1u);
    for (const Issue& i : r.issues()) {
        if (i.code != "geometry.self_intersection") continue;
        ASSERT_TRUE(i.at.has_value());
        EXPECT_NEAR(i.at->lon, 1.0, 1e-9);
        EXPECT_NEAR(i.at->lat, 1.0, 1e-9);
    }
}

TEST(ProvinceGeometry, HolesMustBeInsideAndApart) {
    geo::Polygon outside = test::square(0, 0, 4);
    outside.holes.push_back({{10, 10}, {10, 11}, {11, 11}, {11, 10}});
    geo::Polygon crossing = test::square(20, 0, 4);
    crossing.holes.push_back({{23, 1}, {23, 2}, {25, 2}, {25, 1}});
    geo::Polygon overlapping = test::square(40, 0, 10);
    overlapping.holes.push_back({{41, 1}, {41, 4}, {44, 4}, {44, 1}});
    overlapping.holes.push_back({{43, 3}, {43, 6}, {46, 6}, {46, 3}});
    const Report r = integrity(make_dataset({make_province("a", {outside}), make_province("b", {crossing}),
                                             make_province("c", {overlapping})}));
    EXPECT_EQ(count(r, "geometry.hole_outside"), 1u);
    EXPECT_EQ(count(r, "geometry.hole_crosses_outer"), 1u);
    EXPECT_EQ(count(r, "geometry.holes_overlap"), 1u);
}

TEST(ProvinceGeometry, MultipolygonPartsMustNotOverlap) {
    const Report r = integrity(make_dataset({make_province("m", {test::square(0, 0, 2), test::square(1, 1, 2)})}));
    EXPECT_EQ(count(r, "geometry.parts_overlap"), 1u);
    const Report islands = integrity(make_dataset({make_province("i", {test::square(0, 0, 1), test::square(3, 0, 1)})}));
    EXPECT_EQ(count(islands, "geometry.parts_overlap"), 0u) << "separate islands are fine";
}

TEST(ProvinceGeometry, AntimeridianRules) {
    Province crossing = make_province("x", {geo::Polygon{{{179, 0}, {-179, 0}, {-179, 1}, {179, 1}}, {}}});
    EXPECT_GE(count(integrity(make_dataset({crossing})), "geometry.antimeridian_crossing"), 1u);
    // Split correctly at +/-180: two valid parts touching the line.
    Province split = make_province("y", {geo::Polygon{{{179, 0}, {180, 0}, {180, 1}, {179, 1}}, {}},
                                         geo::Polygon{{{-180, 0}, {-179, 0}, {-179, 1}, {-180, 1}}, {}}});
    EXPECT_EQ(integrity(make_dataset({split})).count(Level::Error), 0u);
}

TEST(ProvinceGeometry, StoredAreaMustMatch) {
    Province p = make_province("a", {test::square(0, 0, 1)});
    p.area_km2 = 5.0;
    EXPECT_EQ(count(integrity(make_dataset({p})), "metadata.area_mismatch"), 1u);
}

// --- adjacency and coverage ------------------------------------------------------------

TEST(ProvinceAdjacency, TypesFromGeometry) {
    const geo::MultiPolygon land{test::square(0, 0, 10), test::square(10.05, 0, 3)};
    Dataset d = make_dataset({
        make_province("west", {geo::Polygon{{{0, 0}, {5, 0}, {5, 10}, {0, 10}}, {}}}),
        make_province("east", {geo::Polygon{{{5, 0}, {10, 0}, {10, 10}, {5, 10}}, {}}}),
        make_province("island", {test::square(10.05, 0, 3)}),
    });
    const auto adjacency = compute_adjacency(d, Tolerances{}, &land);
    auto type_of = [&](const std::string& a, const std::string& b) -> std::optional<AdjacencyType> {
        for (const Adjacency& x : adjacency) {
            if ((x.a == a && x.b == b) || (x.a == b && x.b == a)) return x.type;
        }
        return std::nullopt;
    };
    EXPECT_EQ(type_of("west", "east"), AdjacencyType::LandBorder);
    EXPECT_EQ(type_of("east", "island"), AdjacencyType::StraitCandidate) << "about 5 km of sea";
    EXPECT_FALSE(type_of("west", "island").has_value()) << "land lies between: not a strait";

    d.set.links.push_back({"east", "island", LinkType::Strait, "declared"});
    const auto declared = compute_adjacency(d, Tolerances{}, &land);
    bool strait = false;
    for (const Adjacency& x : declared) strait = strait || x.type == AdjacencyType::Strait;
    EXPECT_TRUE(strait);
    Report r;
    check_adjacency(d, declared, r);
    EXPECT_EQ(r.count(Level::Error), 0u);
}

TEST(ProvinceAdjacency, PointContactIsNotABorder) {
    const geo::MultiPolygon land{test::square(0, 0, 10)};
    Dataset d = make_dataset({make_province("a", {test::square(0, 0, 2)}), make_province("b", {test::square(2, 2, 2)})});
    const auto adjacency = compute_adjacency(d, Tolerances{}, &land);
    ASSERT_EQ(adjacency.size(), 1u);
    EXPECT_EQ(adjacency[0].type, AdjacencyType::PointContact);
    Report r;
    check_adjacency(d, adjacency, r);
    EXPECT_EQ(r.count(Level::Review), 1u) << "flagged for a person, not an error";
}

TEST(ProvinceAdjacency, BorderOverWaterIsAnError) {
    // Two provinces drawn into the sea that meet only offshore.
    const geo::MultiPolygon land{test::square(0, 0, 4), test::square(6, 0, 4)};
    Dataset d = make_dataset({make_province("a", {geo::Polygon{{{0, 0}, {5, 0}, {5, 4}, {0, 4}}, {}}}),
                              make_province("b", {geo::Polygon{{{5, 0}, {10, 0}, {10, 4}, {5, 4}}, {}}})});
    const auto adjacency = compute_adjacency(d, Tolerances{}, &land);
    ASSERT_EQ(adjacency.size(), 1u);
    EXPECT_EQ(adjacency[0].type, AdjacencyType::SeaContact);
    Report r;
    check_adjacency(d, adjacency, r);
    EXPECT_EQ(count(r, "adjacency.over_sea"), 1u);
}

TEST(ProvinceCoverage, OverlapsGapsIslandsSeaAndExtent) {
    const geo::MultiPolygon land{test::square(0, 0, 10), test::square(20, 0, 1)};
    Dataset d = make_dataset({
        make_province("a", {geo::Polygon{{{0, 0}, {6, 0}, {6, 10}, {0, 10}}, {}}}),
        make_province("b", {geo::Polygon{{{5, 0}, {9, 0}, {9, 10}, {5, 10}}, {}}}),   // overlaps a, leaves a gap 9..10
        make_province("c", {geo::Polygon{{{30, 0}, {32, 0}, {32, 2}, {30, 2}}, {}}}), // all sea
        make_province("d", {geo::Polygon{{{48, 0}, {55, 0}, {55, 2}, {48, 2}}, {}}}), // beyond the extent (x > 50)
    }, Coverage::CompleteLand);
    Report r;
    const CoverageSummary summary = check_coverage(d, land, Tolerances{}, r);
    EXPECT_EQ(count(r, "relations.overlap"), 1u);
    EXPECT_EQ(count(r, "coverage.gap"), 1u);
    EXPECT_EQ(count(r, "coverage.unassigned_island"), 1u);
    EXPECT_GE(count(r, "coverage.over_sea"), 1u);
    EXPECT_EQ(count(r, "coverage.outside_extent"), 1u);
    EXPECT_GT(summary.gap_km2, 0.0);
    for (const Issue& i : r.issues()) {
        if (i.code == "coverage.gap") EXPECT_EQ(i.level, Level::Error) << "complete_land: a gap is an error";
    }
    Dataset partial = d;
    partial.set.coverage = Coverage::Partial;
    Report pr;
    (void)check_coverage(partial, land, Tolerances{}, pr);
    for (const Issue& i : pr.issues()) {
        if (i.code == "coverage.gap" || i.code == "coverage.unassigned_island") EXPECT_EQ(i.level, Level::Warning);
    }
}

TEST(ProvinceCoverage, SharedBordersAreNotOverlaps) {
    const geo::MultiPolygon land{test::square(0, 0, 10)};
    Dataset d = make_dataset({make_province("a", {geo::Polygon{{{0, 0}, {5, 0}, {5, 10}, {0, 10}}, {}}}),
                              make_province("b", {geo::Polygon{{{5, 0}, {10, 0}, {10, 10}, {5, 10}}, {}}})},
                             Coverage::CompleteLand);
    d.set.extent = {test::square(0, 0, 10)};
    Report r;
    const CoverageSummary summary = check_coverage(d, land, Tolerances{}, r);
    EXPECT_EQ(r.count(Level::Error), 0u);
    EXPECT_NEAR(summary.covered_km2, summary.land_km2, 1.0);
}

TEST(ProvinceCoverage, DocumentedExceptionsAreAcceptedButReported) {
    const geo::MultiPolygon land{test::square(0, 0, 10)};
    Dataset d = make_dataset({make_province("a", {test::square(0, 0, 5)})}, Coverage::CompleteLand);
    d.set.extent = {test::square(0, 0, 10)};
    d.set.exceptions.push_back({"coverage.gap", "", "area intentionally left for a future set"});
    CheckOptions options;
    options.land = &land;
    const ValidationResult result = validate_dataset(d, options);
    EXPECT_EQ(result.report.count(Level::Error), 0u);
    EXPECT_EQ(result.report.count(Level::Exception), 1u);
}

// --- revision protection --------------------------------------------------------------

TEST(ProvinceRevision, UnrecordedEditsAreDetected) {
    Dataset d = make_dataset({make_province("a", {test::square(0, 0, 2)})});
    d.provinces[0].geometry[0].outer[1].lon = 2.5;
    EXPECT_EQ(count(revisions(d), "geometry.unrecorded_edit"), 1u);
}

TEST(ProvinceRevision, VerifiedGeometriesAreProtected) {
    Dataset d = make_dataset({make_province("a", {test::square(0, 0, 2)})});
    Report clean;
    ASSERT_EQ(apply_review(d, "a", ReviewStatus::InReview, "github:author", "ready", kToday, clean), "");
    ASSERT_EQ(apply_review(d, "a", ReviewStatus::Verified, "github:reviewer", "checked", kToday, clean), "");
    EXPECT_EQ(revisions(d).count(Level::Error), 0u);
    EXPECT_EQ(d.provinces[0].revision.verified_geometry_hash, d.provinces[0].revision.geometry_hash);

    d.provinces[0].geometry[0].outer[2].lat = 2.4;  // someone edits the approved shape
    EXPECT_EQ(count(revisions(d), "geometry.verified_modified"), 1u);

    std::vector<EditRecord> edited;
    ASSERT_EQ(record_edits(d, "github:editor", "moved the north-east corner", kToday, edited), "");
    ASSERT_EQ(edited.size(), 1u);
    EXPECT_EQ(edited[0].previous_status, "verified");
    EXPECT_EQ(d.provinces[0].boundary_status, ReviewStatus::NeedsRevision) << "a changed geometry is no longer approved";
    EXPECT_EQ(revisions(d).count(Level::Error), 0u);
    EXPECT_EQ(d.provinces[0].id, "a") << "identity never changes with the geometry";
}

TEST(ProvinceRevision, AutomaticDraftBecomesManualCorrectedWhenEdited) {
    Dataset d = make_dataset({make_province("a", {test::square(0, 0, 2)}, GenerationMethod::Automatic)});
    d.provinces[0].geometry[0].outer[1].lon = 2.2;
    std::vector<EditRecord> edited;
    ASSERT_EQ(record_edits(d, "github:editor", "follow the river", kToday, edited), "");
    EXPECT_EQ(d.provinces[0].generation_method, GenerationMethod::ManualCorrected);
    EXPECT_EQ(d.provinces[0].geometry_source, GeometrySource::GameplayApproximation);
    EXPECT_EQ(d.provinces[0].revision.history.back().note, "follow the river");
    EXPECT_NE(record_edits(d, "", "x", kToday, edited), "") << "an author is required";
    EXPECT_NE(record_edits(d, "github:x", "", kToday, edited), "") << "a reason is required";
}

TEST(ProvinceRevision, ReviewRules) {
    Dataset d = make_dataset({make_province("a", {test::square(0, 0, 2)}, GenerationMethod::Automatic)});
    Report clean;
    EXPECT_NE(apply_review(d, "a", ReviewStatus::Verified, "github:reviewer", "x", kToday, clean), "") << "draft -> verified skips review";
    ASSERT_EQ(apply_review(d, "a", ReviewStatus::InReview, "github:author", "", kToday, clean), "");
    EXPECT_NE(apply_review(d, "a", ReviewStatus::Verified, "assistant:claude", "ok", kToday, clean), "") << "only people verify";
    EXPECT_NE(apply_review(d, "a", ReviewStatus::Verified, "github:reviewer", "", kToday, clean), "")
        << "automatic geometry needs a reviewer note";
    Report errors;
    errors.add(Level::Error, "relations.overlap", "test_set", "a", "overlap");
    EXPECT_NE(apply_review(d, "a", ReviewStatus::Verified, "github:reviewer", "ok", kToday, errors), "")
        << "blocking validator errors prevent verification";
    EXPECT_NE(apply_review(d, "a", ReviewStatus::Verified, "github:author", "ok", kToday, clean), "")
        << "the author of the geometry cannot verify it";
    EXPECT_EQ(apply_review(d, "a", ReviewStatus::Verified, "github:reviewer", "compared with the coast", kToday, clean), "");
    EXPECT_EQ(revisions(d).count(Level::Error), 0u);
}

TEST(ProvinceRevision, HistoryMustBeConsistent) {
    Dataset d = make_dataset({make_province("a", {test::square(0, 0, 2)})});
    d.provinces[0].boundary_status = ReviewStatus::Verified;  // claimed without any review
    const Report r = revisions(d);
    EXPECT_EQ(count(r, "revision.status_mismatch"), 1u);
    EXPECT_EQ(count(r, "revision.verified_without_review"), 1u);
}

// --- sources --------------------------------------------------------------------------

TEST(ProvinceSources, ReferencesUseTheRegistry) {
    const sources::Registry registry = test_registry();
    Province unknown = make_province("a", {test::square(0, 0, 1)});
    unknown.source_refs = {{"atlas_that_does_not_exist", "p. 3", "", "", ""}};
    Province historical = make_province("b", {test::square(3, 0, 1)});
    historical.geometry_source = GeometrySource::HistoricalReconstruction;  // only Natural Earth cited
    Province excluded = make_province("c", {test::square(6, 0, 1)});
    excluded.source_refs.push_back({"euratlas_periodis", "map 1444", "", "", ""});
    Report r;
    check_sources(make_dataset({unknown, historical, excluded}), registry, r);
    EXPECT_EQ(count(r, "sources.unknown"), 1u);
    EXPECT_EQ(count(r, "sources.historical_missing"), 1u);
    EXPECT_EQ(count(r, "sources.incompatible"), 1u);
}

TEST(ProvinceSources, VerifiedGeometriesNeedVerifiedLicences) {
    const sources::Registry registry = test_registry();
    Province p = make_province("a", {test::square(0, 0, 1)});
    p.source_refs.push_back({"openhistoricalmap", "way 123", "", "", ""});  // licence pending_review
    p.boundary_status = ReviewStatus::Verified;
    Report r;
    check_sources(make_dataset({p}), registry, r);
    EXPECT_EQ(count(r, "sources.unverified_licence"), 1u);
}

// --- generation --------------------------------------------------------------------------

TEST(ProvinceGeneration, CreatesDraftsAndPreservesManualGeometry) {
    const geo::MultiPolygon land{test::square(0, 0, 10), test::square(20, 0, 1)};
    Dataset d = make_dataset({});
    d.set.continent_id = "europe";
    d.set.seeds = {{"west", {2, 5}, "test", "West", ""}, {"east", {8, 5}, "test", "East", ""}};
    GenerateOptions options;
    options.today = kToday;
    GenerateResult first = generate_drafts(d, land, options);
    ASSERT_EQ(first.created.size(), 2u);
    const Province* west = first.dataset.find("west");
    ASSERT_NE(west, nullptr);
    EXPECT_EQ(west->boundary_status, ReviewStatus::Draft);
    EXPECT_EQ(west->generation_method, GenerationMethod::Automatic);
    EXPECT_EQ(west->geometry_source, GeometrySource::GeneratedDraft);
    EXPECT_TRUE(geo::point_in_multipolygon({20.5, 0.5}, first.dataset.find("east")->geometry)) << "seedless island to nearest";
    EXPECT_EQ(revisions(first.dataset).count(Level::Error), 0u);
    EXPECT_EQ(integrity(first.dataset).count(Level::Error), 0u) << "drafts are written with closed rings";

    // Running again changes nothing.
    GenerateResult second = generate_drafts(first.dataset, land, options);
    EXPECT_EQ(second.unchanged.size(), 2u);
    EXPECT_TRUE(second.created.empty());

    // A contributor redraws "west"; regeneration must keep it and route around it.
    Dataset edited = first.dataset;
    Province* w = edited.find("west");
    w->geometry = {test::square(0, 0, 3)};
    std::vector<EditRecord> records;
    ASSERT_EQ(record_edits(edited, "github:editor", "smaller west", kToday, records), "");
    GenerateResult third = generate_drafts(edited, land, options);
    EXPECT_EQ(third.preserved, std::vector<std::string>{"west"});
    EXPECT_EQ(geometry_hash(third.dataset.find("west")->geometry), geometry_hash(geo::MultiPolygon{test::square(0, 0, 3)}))
        << "the manual geometry is not overwritten";
    Report coverage;
    (void)check_coverage(third.dataset, land, Tolerances{}, coverage);
    EXPECT_EQ(count(coverage, "relations.overlap"), 0u) << "drafts never overlap preserved geometry";
}

TEST(ProvinceGeneration, VerifiedProvincesAreNeverRegenerated) {
    const geo::MultiPolygon land{test::square(0, 0, 10)};
    Dataset d = make_dataset({});
    d.set.seeds = {{"west", {2, 5}, "", "West", ""}, {"east", {8, 5}, "", "East", ""}};
    GenerateOptions options;
    options.today = kToday;
    Dataset drafted = generate_drafts(d, land, options).dataset;
    Report clean;
    ASSERT_EQ(apply_review(drafted, "west", ReviewStatus::InReview, "github:a", "", kToday, clean), "");
    ASSERT_EQ(apply_review(drafted, "west", ReviewStatus::Verified, "github:b", "matches the coast", kToday, clean), "");
    const std::string approved = drafted.find("west")->revision.verified_geometry_hash;
    GenerateResult again = generate_drafts(drafted, land, options);
    EXPECT_EQ(again.dataset.find("west")->revision.geometry_hash, approved);
    EXPECT_EQ(again.dataset.find("west")->boundary_status, ReviewStatus::Verified);
    EXPECT_EQ(again.preserved, std::vector<std::string>{"west"});
    EXPECT_EQ(again.unchanged, std::vector<std::string>{"east"}) << "west's seed still competes, so east keeps its cell";
}

// --- report -------------------------------------------------------------------------------

TEST(ProvinceReport, TextJsonAndAnnotations) {
    Report r;
    Issue& i = r.add(Level::Error, "geometry.self_intersection", "s", "p", "edges cross");
    i.at = geo::LonLat{1.5, 2.5};
    i.vertex = 3;
    r.add(Level::Review, "adjacency.strait_candidate", "s", "p", "close island");
    r.note("summary line");
    std::ostringstream text, json, github;
    r.write_text(text);
    r.write_json(json);
    r.write_github(github);
    EXPECT_NE(text.str().find("s/p vertex 3 at [1.50000, 2.50000]: edges cross"), std::string::npos);
    EXPECT_NE(text.str().find("1 errors, 0 warnings, 1 for human review"), std::string::npos);
    const auto parsed = nlohmann::json::parse(json.str());
    EXPECT_EQ(parsed["errors"], 1);
    EXPECT_EQ(parsed["issues"][0]["vertex"], 3);
    EXPECT_NE(github.str().find("::error title=geometry.self_intersection"), std::string::npos);
    EXPECT_NE(github.str().find("::notice title=adjacency.strait_candidate"), std::string::npos);
}

// --- the real pilot set ------------------------------------------------------------------------

TEST(ProvincePilot, ItalyPilotValidates) {
    Report load;
    const auto d = load_dataset(test::source_dir() / "data/world/provinces/italia_pilota", load);
    ASSERT_TRUE(d.has_value());
    ASSERT_EQ(d->provinces.size(), 46u);
    EXPECT_EQ(load.issues().size(), 0u);
    for (const Province& p : d->provinces) {
        EXPECT_NE(p.boundary_status, ReviewStatus::Verified) << p.id << ": nothing has been approved by a person";
        EXPECT_EQ(p.continent_id, "europe");
    }
    geodata::Paths paths{test::source_dir()};
    geo::IssueLog log;
    const geo::Bounds box = geo::bounds_of(d->set.extent).expanded(1.0);
    const auto land = geodata::load_fine_land(paths, log, &box);
    if (!land) GTEST_SKIP() << "Natural Earth not downloaded: run scripts/fetch_natural_earth";
    const sources::Registry registry = test_registry();
    CheckOptions options;
    options.today = kToday;
    options.land = &*land;
    options.registry = &registry;
    const ValidationResult result = validate_dataset(*d, options);
    for (const Issue& i : result.report.issues()) {
        if (i.level == Level::Error) ADD_FAILURE() << i.code << " " << i.province << ": " << i.message;
    }
    ASSERT_TRUE(result.coverage.has_value());
    EXPECT_FALSE(result.coverage->fully_verified) << "drafts are not a verified region";
    EXPECT_LT(result.coverage->gap_km2, 0.05);
    std::size_t straits = 0, land_borders = 0;
    for (const Adjacency& a : result.adjacency) {
        straits += a.type == AdjacencyType::Strait;
        land_borders += a.type == AdjacencyType::LandBorder;
    }
    EXPECT_EQ(straits, 2u) << "Messina and Bonifacio are declared";
    EXPECT_GT(land_borders, 80u);
}
