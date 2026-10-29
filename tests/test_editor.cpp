// Geometry editor (Phase 2.2): editing session, persistence with backups,
// protection of verified geometries, provenance, reference data import
// (shapefile + Transverse Mercator) and the modern / historical distinction.

#include <gtest/gtest.h>

#include <cmath>
#include <cstring>
#include <fstream>

#include "editor/reference.hpp"
#include "editor/session.hpp"
#include "geo/geometry.hpp"
#include "geo/transverse_mercator.hpp"
#include "geodata/shapefile.hpp"
#include "provinces/checks.hpp"
#include "provinces/io.hpp"
#include "provinces/provenance.hpp"
#include "sources/parse.hpp"
#include "test_support.hpp"

using namespace aeternum;
using namespace aeternum::editor;
using provinces::Province;
using sources::ReviewStatus;

namespace {

constexpr const char* kToday = "2026-10-23";

Province make(const std::string& id, geo::MultiPolygon shape, ReviewStatus status = ReviewStatus::Draft) {
    Province p;
    p.id = id;
    p.name = "Name " + id;
    p.continent_id = "europe";
    p.generation_method = provinces::GenerationMethod::Automatic;
    p.geometry_source = provinces::GeometrySource::GeneratedDraft;
    p.source_refs.push_back({"natural_earth_5_1_2", "ne_10m_land", "", "", "5.1.2"});
    p.geometry = std::move(shape);
    p.raw_geometry = provinces::closed_rings(p.geometry);
    p.geometry_type = "MultiPolygon";
    p.revision.geometry_hash = provinces::geometry_hash(p.geometry);
    p.revision.history.push_back({"2026-10-01", "automation:aeternum_provinces", provinces::HistoryAction::Generated,
                                  std::nullopt, std::nullopt, "draft", p.revision.geometry_hash, {}});
    if (status == ReviewStatus::Verified) {
        p.generation_method = provinces::GenerationMethod::Manual;
        p.geometry_source = provinces::GeometrySource::GameplayApproximation;
        p.revision.history.push_back({"2026-10-02", "github:a", provinces::HistoryAction::Review, ReviewStatus::Draft,
                                      ReviewStatus::InReview, "submit", p.revision.geometry_hash, {}});
        p.revision.history.push_back({"2026-10-03", "github:b", provinces::HistoryAction::Review, ReviewStatus::InReview,
                                      ReviewStatus::Verified, "checked", p.revision.geometry_hash, {}});
        p.revision.verified_geometry_hash = p.revision.geometry_hash;
    }
    p.boundary_status = status;
    provinces::derive_dates(p);
    return p;
}

// Two squares sharing the edge x = 1, written to a fresh set directory.
provinces::Dataset write_set(const std::string& name, ReviewStatus west_status = ReviewStatus::Draft) {
    const auto dir = test::temp_dir("editor") / name;
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    test::write_file(dir / "set.json",
                     R"({"schema":"aeternum-province-set/2","id":")" + name +
                         R"(","name":"T","coverage":"partial","continent_id":"europe","extent":[[-5,-5],[10,-5],[10,10],[-5,10]]})");
    provinces::Dataset d;
    d.dir = dir;
    d.set.id = name;
    d.provinces = {make("west", {test::square(0, 0, 1)}, west_status), make("east", {test::square(1, 0, 1)})};
    d.file_schema = std::string(provinces::kProvincesSchema);
    EXPECT_EQ(provinces::save_provinces(d), "");
    provinces::Report report;
    auto loaded = provinces::load_dataset(dir, report);
    EXPECT_TRUE(loaded.has_value());
    return *loaded;
}

std::string read(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

ReferenceLayer reference_layer() {
    ReferenceLayer layer;
    layer.name = "regioni";
    layer.dataset = "istat_test";
    layer.source = "istat_confini_2026_g";
    layer.dataset_version = "2026-01-01 generalizzata";
    ReferenceFeature f;
    f.id = "2";
    f.name = "Valle";
    f.geometry = {test::square(0.2, 0.2, 0.6)};
    f.bounds = geo::bounds_of(f.geometry);
    layer.features.push_back(f);
    return layer;
}

}  // namespace

// 3. Vertices: insert, move, delete; undo and redo ----------------------------------------

TEST(Editor, InsertMoveAndDeleteVertices) {
    EditSession s(write_set("vertices"), "github:editor", kToday);
    std::string error;
    ASSERT_TRUE(s.begin("west", error)) << error;
    // The west square: (0,0) (1,0) (1,1) (0,1).
    const auto inserted = s.insert_vertex({0.5, -0.01}, 0.05, true, error);
    ASSERT_TRUE(inserted.has_value()) << error;
    EXPECT_EQ(s.current()->geometry[0].outer.size(), 5u);
    EXPECT_EQ(*s.vertex_position(*inserted), (geo::LonLat{0.5, 0.0}));

    ASSERT_TRUE(s.move_vertex(*inserted, {0.5, -0.3}, true, error)) << error;
    EXPECT_EQ(s.current()->geometry[0].outer[1], (geo::LonLat{0.5, -0.3}));
    ASSERT_TRUE(s.delete_vertex(*inserted, true, error)) << error;
    EXPECT_EQ(s.current()->geometry[0].outer.size(), 4u);
    EXPECT_EQ(s.unsaved_changes(), 3u);

    ASSERT_TRUE(s.undo());
    EXPECT_EQ(s.current()->geometry[0].outer.size(), 5u) << "undo brings the vertex back";
    ASSERT_TRUE(s.redo());
    EXPECT_EQ(s.current()->geometry[0].outer.size(), 4u);

    // A triangle cannot lose a vertex.
    const auto v = s.pick_vertex({0, 1}, 0.01);
    ASSERT_TRUE(v.has_value());
    ASSERT_TRUE(s.delete_vertex(*v, false, error));
    EXPECT_FALSE(s.delete_vertex(VertexRef{0, 0, 0}, false, error));
    EXPECT_NE(error.find("at least 3"), std::string::npos);
}

TEST(Editor, SharedBordersMoveTogether) {
    EditSession s(write_set("shared"), "github:editor", kToday);
    std::string error;
    ASSERT_TRUE(s.begin("west", error));
    const auto corner = s.pick_vertex({1.0, 1.0}, 0.01);  // shared with east
    ASSERT_TRUE(corner.has_value());
    ASSERT_TRUE(s.move_vertex(*corner, {1.2, 1.1}, true, error)) << error;
    const auto& east = s.dataset().find("east")->geometry[0].outer;
    EXPECT_NE(std::find(east.begin(), east.end(), geo::LonLat{1.2, 1.1}), east.end()) << "the neighbour follows";

    // A new vertex on the shared edge appears in both provinces.
    ASSERT_TRUE(s.insert_vertex({1.09, 0.5}, 0.05, true, error).has_value()) << error;  // on (1,0)-(1.2,1.1)
    EXPECT_EQ(s.dataset().find("east")->geometry[0].outer.size(), 5u);

    // Alt: only the edited province moves.
    const auto low = s.pick_vertex({1.0, 0.0}, 0.01);
    ASSERT_TRUE(s.move_vertex(*low, {0.9, 0.0}, false, error));
    const auto& east2 = s.dataset().find("east")->geometry[0].outer;
    EXPECT_NE(std::find(east2.begin(), east2.end(), geo::LonLat{1.0, 0.0}), east2.end());
}

// 4. Invalid coordinates ------------------------------------------------------------------

TEST(Editor, InvalidCoordinatesAreRefused) {
    EditSession s(write_set("coords"), "github:editor", kToday);
    std::string error;
    ASSERT_TRUE(s.begin("west", error));
    const auto v = s.pick_vertex({0, 0}, 0.01);
    ASSERT_TRUE(v.has_value());
    EXPECT_FALSE(s.move_vertex(*v, {200.0, 0.0}, false, error));
    EXPECT_FALSE(s.move_vertex(*v, {std::nan(""), 0.0}, false, error));
    EXPECT_FALSE(s.add_part({{0, 0}, {1, 0}}, error)) << "too few vertices";
    EXPECT_FALSE(s.add_part({{0, 0}, {1, 0}, {1, 95}}, error)) << "latitude out of range";
    EXPECT_FALSE(s.create_province("Bad Id", "X", {{3, 3}, {4, 3}, {4, 4}}, error));
    EXPECT_FALSE(s.create_province("west", "X", {{3, 3}, {4, 3}, {4, 4}}, error)) << "duplicate id";
    EXPECT_EQ(s.unsaved_changes(), 0u) << "refused operations change nothing";
}

// 1, 2, 7, 8. Save, reload, stable ids and provenance ------------------------------------

TEST(Editor, SaveReloadKeepsIdsProvenanceAndBacksUp) {
    provinces::Dataset d = write_set("save");
    const std::string before = read(d.provinces_file());
    EditSession s(d, "github:editor", kToday);
    std::string error;
    ASSERT_TRUE(s.begin("west", error));
    ASSERT_TRUE(s.insert_vertex({0.0, 0.5}, 0.05, true, error).has_value());
    const auto v = s.selected();
    ASSERT_TRUE(s.move_vertex(*v, {-0.25, 0.5}, true, error));
    const SaveResult saved = s.save("bulge west to follow the river");
    ASSERT_TRUE(saved.ok) << saved.message;
    EXPECT_EQ(s.unsaved_changes(), 0u);
    ASSERT_FALSE(saved.backup.empty());
    EXPECT_EQ(read(saved.backup), before) << "the previous file is kept byte for byte";

    EditSession again(d, "github:editor", kToday);
    ASSERT_TRUE(again.reload(error)) << error;
    const Province* west = again.dataset().find("west");
    ASSERT_NE(west, nullptr) << "same id after save and reload";
    EXPECT_EQ(west->geometry[0].outer.size(), 5u);
    EXPECT_EQ(west->source_refs.front().source, "natural_earth_5_1_2") << "provenance survives the edit";
    EXPECT_EQ(west->generation_method, provinces::GenerationMethod::ManualCorrected);
    EXPECT_EQ(west->geometry_source, provinces::GeometrySource::GameplayApproximation);
    EXPECT_EQ(west->revision.history.back().by, "github:editor");
    EXPECT_EQ(west->revision.history.back().note, "bulge west to follow the river");
    EXPECT_EQ(west->revision.history.back().tool, "aeternum editor");
    EXPECT_EQ(west->revision.modified_at, kToday);
    EXPECT_EQ(again.dataset().find("east")->revision.geometry_hash, d.find("east")->revision.geometry_hash)
        << "an untouched neighbour is unchanged";

    provinces::Report r;
    provinces::check_revisions(again.dataset(), kToday, r);
    EXPECT_FALSE(r.has_errors()) << "the saved file is consistent with the review workflow";

    // Restore the previous version: the current one is backed up first.
    ASSERT_TRUE(restore_backup(again.dataset(), saved.backup, error)) << error;
    EXPECT_EQ(read(d.provinces_file()), before);
    EXPECT_EQ(list_backups(d).size(), 2u);
}

TEST(Editor, NothingIsWrittenWithoutAnAuthorOrWithErrors) {
    provinces::Dataset d = write_set("noauthor");
    const std::string before = read(d.provinces_file());
    EditSession s(d, "", kToday);
    std::string error;
    ASSERT_TRUE(s.begin("west", error));
    ASSERT_TRUE(s.insert_vertex({0.5, 0.0}, 0.05, false, error).has_value());
    EXPECT_FALSE(s.save("x").ok);
    EXPECT_EQ(read(d.provinces_file()), before);
    EXPECT_TRUE(list_backups(d).empty());
}

// 5, 6. Protection of verified geometries and review status ------------------------------

TEST(Editor, VerifiedGeometryNeedsUnlockAndReturnsToRevision) {
    provinces::Dataset d = write_set("verified", ReviewStatus::Verified);
    EditSession s(d, "github:editor", kToday);
    std::string error;
    EXPECT_FALSE(s.begin("west", error)) << "verified: locked";
    ASSERT_TRUE(s.begin("east", error));
    const auto shared = s.pick_vertex({1.0, 1.0}, 0.01);
    EXPECT_FALSE(s.move_vertex(*shared, {1.1, 1.1}, true, error)) << "the shared vertex belongs to a verified province";
    EXPECT_TRUE(s.move_vertex(*shared, {1.1, 1.1}, false, error)) << "Alt: only the draft moves";
    ASSERT_TRUE(s.undo());

    s.unlock("west");
    ASSERT_TRUE(s.begin("west", error)) << error;
    const auto v = s.pick_vertex({0, 0}, 0.01);
    ASSERT_TRUE(s.move_vertex(*v, {-0.2, -0.2}, true, error));
    const SaveResult saved = s.save("moved after new evidence");
    ASSERT_TRUE(saved.ok) << saved.message;
    const Province* west = s.dataset().find("west");
    EXPECT_EQ(west->boundary_status, ReviewStatus::NeedsRevision) << "a changed verified geometry goes back to review";
    EXPECT_NE(read(saved.backup).find(d.find("west")->revision.verified_geometry_hash), std::string::npos)
        << "the approved version stays recoverable";
}

// 9. Missing and corrupt files --------------------------------------------------------------

TEST(Editor, MissingOrCorruptFilesGiveClearErrors) {
    provinces::Dataset d = write_set("corrupt");
    EditSession s(d, "github:editor", kToday);
    test::write_file(d.provinces_file(), "{\"type\": \"FeatureCollection\", \"features\": [");
    std::string error;
    EXPECT_FALSE(s.reload(error));
    EXPECT_FALSE(error.empty());
    EXPECT_NE(s.dataset().find("west"), nullptr) << "a failed reload keeps the session";

    const auto bad = test::temp_dir("editor") / "bad_backup.geojson.bak";
    test::write_file(bad, "not json");
    EXPECT_FALSE(restore_backup(d, bad, error));
    EXPECT_FALSE(restore_backup(d, test::temp_dir("editor") / "missing.bak", error));

    const auto no_header = test::temp_dir("editor") / "plain.geojson";
    test::write_file(no_header, R"({"type":"FeatureCollection","features":[]})");
    EXPECT_FALSE(load_reference(no_header, error).has_value());
    EXPECT_NE(error.find("aeternum_reference"), std::string::npos);
    EXPECT_FALSE(geodata::read_shapefile(test::temp_dir("editor") / "nothing.shp", error).has_value());
}

// 10. Multipolygons and holes ---------------------------------------------------------------

TEST(Editor, PartsAndHolesArePreserved) {
    provinces::Dataset d = write_set("parts");
    d.find("east")->geometry = {test::square_with_hole(1, 0, 1, 0.4)};
    d.find("east")->raw_geometry = provinces::closed_rings(d.find("east")->geometry);
    EditSession s(d, "github:editor", kToday);
    std::string error;
    ASSERT_TRUE(s.begin("east", error));
    const auto hole_vertex = s.pick_vertex({1.3, 0.3}, 0.01);
    ASSERT_TRUE(hole_vertex.has_value());
    EXPECT_EQ(hole_vertex->ring, 1u) << "hole vertices are editable";
    ASSERT_TRUE(s.move_vertex(*hole_vertex, {1.25, 0.25}, false, error));
    ASSERT_TRUE(s.add_part({{5, 5}, {5.5, 5}, {5.5, 5.5}}, error)) << "island";
    EXPECT_GT(geo::signed_area_deg2(s.current()->geometry[1].outer), 0.0) << "outer rings are counter-clockwise";
    ASSERT_TRUE(s.save("island and enclave").ok);
    ASSERT_TRUE(s.reload(error));
    const Province* east = s.dataset().find("east");
    ASSERT_EQ(east->geometry.size(), 2u);
    EXPECT_EQ(east->geometry[0].holes.size(), 1u);
    ASSERT_TRUE(s.begin("east", error));
    ASSERT_TRUE(s.remove_part(1, error));
    EXPECT_FALSE(s.remove_part(0, error)) << "the last part cannot go";
}

// 11. Modern reference versus historical reconstruction ------------------------------------

TEST(Editor, AdoptedReferenceIsModernNeverHistorical) {
    provinces::Dataset d = write_set("modern");
    EditSession s(d, "github:editor", kToday);
    std::string error;
    ASSERT_TRUE(s.begin("west", error));
    const ReferenceLayer layer = reference_layer();
    ASSERT_TRUE(s.adopt_reference(layer, layer.features[0], nullptr, error)) << error;
    const Province* p = s.current();
    EXPECT_EQ(p->geometry_source, provinces::GeometrySource::ModernReference);
    EXPECT_EQ(p->generation_method, provinces::GenerationMethod::Manual);
    ASSERT_EQ(p->source_refs.size(), 2u) << "the original coastline reference is kept";
    EXPECT_EQ(p->source_refs[1].source, "istat_confini_2026_g");
    EXPECT_EQ(p->source_refs[1].dataset_version, "2026-01-01 generalizzata");
    EXPECT_NE(p->notes.find("not a 1444 border"), std::string::npos);
    EXPECT_NEAR(geo::area_km2(p->geometry), geo::area_km2(layer.features[0].geometry), 1.0);

    geo::IssueLog log;
    auto registry = sources::load_registry(test::source_dir() / "data/sources/registry.json", log);
    ASSERT_TRUE(registry.has_value());
    const auto view = provinces::provenance_of(*p, *registry, nullptr);
    EXPECT_FALSE(view.historically_verified);
    provinces::Report r;
    provinces::check_sources(s.dataset(), *registry, r);
    EXPECT_EQ(r.count("sources.modern_missing"), 0u);

    Province fake = *p;
    fake.source_refs = {{"natural_earth_5_1_2", "x", "", "", ""}};  // Natural Earth is modern too
    fake.geometry_source = provinces::GeometrySource::HistoricalReconstruction;
    provinces::Dataset one = s.dataset();
    one.provinces = {fake};
    provinces::Report h;
    provinces::check_sources(one, *registry, h);
    EXPECT_EQ(h.count("sources.historical_missing"), 1u) << "modern data cannot back a historical reconstruction";

    EXPECT_EQ(provinces::parse_geometry_source("manual_drawing"), provinces::GeometrySource::GameplayApproximation)
        << "older files keep loading";
}

TEST(Editor, NewProvinceIsADraftProposal) {
    EditSession s(write_set("create"), "github:editor", kToday);
    std::string error;
    ASSERT_TRUE(s.create_province("isola_nuova", "Isola nuova", {{5, 5}, {5, 6}, {6, 6}}, error)) << error;
    EXPECT_EQ(s.current_id(), "isola_nuova");
    EXPECT_GT(geo::signed_area_deg2(s.current()->geometry[0].outer), 0.0);
    ASSERT_TRUE(s.save("new island").ok);
    const Province* p = s.dataset().find("isola_nuova");
    ASSERT_NE(p, nullptr);
    EXPECT_EQ(p->boundary_status, ReviewStatus::Draft);
    EXPECT_EQ(p->generation_method, provinces::GenerationMethod::Manual);
    EXPECT_EQ(p->revision.history.size(), 1u);
    EXPECT_FALSE(p->revision.geometry_hash.empty());
}

// 12. The real pilot loads into the editor ------------------------------------------------

TEST(Editor, PilotSetOpensWithoutIssues) {
    provinces::Report report;
    auto d = provinces::load_dataset(test::source_dir() / "data/world/provinces/italia_pilota", report);
    ASSERT_TRUE(d.has_value());
    EditSession s(*d, "github:editor", kToday);
    for (const Message& m : s.check()) EXPECT_NE(m.severity, Severity::Error) << m.text;
    std::string error;
    ASSERT_TRUE(s.begin("aosta", error)) << error;
    EXPECT_GE(s.current()->geometry[0].outer.size(), 3u);
}

// Reference data: Transverse Mercator and shapefiles ----------------------------------------

TEST(ReferenceData, TransverseMercatorMatchesKnownUtmValues) {
    const auto utm32 = geo::TransverseMercator::utm(32, true);
    EXPECT_DOUBLE_EQ(utm32.central_meridian, 9.0);
    // 45°N on the central meridian: 4 982 950.40 m (UTM tables).
    const geo::Vec2 p = utm32.to_projected({9.0, 45.0});
    EXPECT_NEAR(p.x, 500000.0, 1e-6);
    EXPECT_NEAR(p.y, 4982950.40, 0.01);
    for (const geo::LonLat q : {geo::LonLat{7.3155, 45.7372}, geo::LonLat{12.4964, 41.9028}, geo::LonLat{15.0873, 37.5079}}) {
        const geo::Vec2 en = utm32.to_projected(q);
        const geo::LonLat back = utm32.to_lonlat(en.x, en.y);
        EXPECT_NEAR(back.lon, q.lon, 1e-9);
        EXPECT_NEAR(back.lat, q.lat, 1e-9);
    }
    std::string error;
    const auto cs = geo::parse_prj(
        R"(PROJCS["WGS_1984_UTM_Zone_32N",GEOGCS["GCS_WGS_1984",DATUM["D_WGS_1984",SPHEROID["WGS_1984",6378137.0,298.257223563]],PRIMEM["Greenwich",0.0],UNIT["Degree",0.0174532925199433]],PROJECTION["Transverse_Mercator"],PARAMETER["False_Easting",500000.0],PARAMETER["False_Northing",0.0],PARAMETER["Central_Meridian",9.0],PARAMETER["Scale_Factor",0.9996],PARAMETER["Latitude_Of_Origin",0.0],UNIT["Meter",1.0]])",
        error);
    ASSERT_TRUE(cs.has_value()) << error;
    EXPECT_FALSE(cs->geographic);
    EXPECT_DOUBLE_EQ(cs->tm.central_meridian, 9.0);
    EXPECT_FALSE(geo::parse_prj(R"(PROJCS["ED_1950_UTM_Zone_32N",GEOGCS["GCS_European_1950",DATUM["D_European_1950",SPHEROID["International_1924",6378388.0,297.0]]]])", error))
        << "another datum is never reprojected by guesswork";
}

namespace {

void put32be(std::string& s, std::uint32_t v) {
    for (int i = 3; i >= 0; --i) s += static_cast<char>((v >> (8 * i)) & 0xFF);
}
void put32le(std::string& s, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) s += static_cast<char>((v >> (8 * i)) & 0xFF);
}
void putd(std::string& s, double d) {
    std::uint64_t bits = 0;
    std::memcpy(&bits, &d, sizeof d);
    for (int i = 0; i < 8; ++i) s += static_cast<char>((bits >> (8 * i)) & 0xFF);
}

}  // namespace

TEST(ReferenceData, ShapefileWithHoleIsReadAndConverted) {
    // One polygon in UTM 32N: a 10 km square with a 2 km hole (clockwise outer, counter-clockwise hole).
    const double e0 = 500000, n0 = 4980000;
    const std::vector<std::pair<double, double>> outer = {{e0, n0}, {e0, n0 + 10000}, {e0 + 10000, n0 + 10000}, {e0 + 10000, n0}, {e0, n0}};
    const std::vector<std::pair<double, double>> hole = {{e0 + 4000, n0 + 4000}, {e0 + 6000, n0 + 4000}, {e0 + 6000, n0 + 6000}, {e0 + 4000, n0 + 6000}, {e0 + 4000, n0 + 4000}};
    std::string content;
    put32le(content, 5);
    for (double v : {e0, n0, e0 + 10000, n0 + 10000}) putd(content, v);
    put32le(content, 2);
    put32le(content, 10);
    put32le(content, 0);
    put32le(content, 5);
    for (const auto& [x, y] : outer) { putd(content, x); putd(content, y); }
    for (const auto& [x, y] : hole) { putd(content, x); putd(content, y); }
    std::string shp;
    put32be(shp, 9994);
    shp.append(20, '\0');
    put32be(shp, static_cast<std::uint32_t>((100 + 8 + content.size()) / 2));
    put32le(shp, 1000);
    put32le(shp, 5);
    shp.append(64, '\0');
    put32be(shp, 1);
    put32be(shp, static_cast<std::uint32_t>(content.size() / 2));
    shp += content;

    std::string dbf(32, '\0');
    dbf[0] = 3;
    dbf[4] = 1;  // one record
    const std::uint16_t header = 32 + 32 + 1, record = 1 + 12;
    dbf[8] = static_cast<char>(header & 0xFF);
    dbf[10] = static_cast<char>(record & 0xFF);
    std::string field(32, '\0');
    std::memcpy(field.data(), "DEN_REG", 7);
    field[11] = 'C';
    field[16] = 12;
    dbf += field;
    dbf += '\x0D';
    dbf += ' ';             // not deleted
    dbf += "Valle d'Ao  ";  // 12 characters, space padded
    dbf += '\x1A';

    const auto dir = test::temp_dir("shapefile");
    test::write_file(dir / "t.shp", shp);
    test::write_file(dir / "t.dbf", dbf);
    test::write_file(dir / "t.prj",
                     R"(PROJCS["WGS_1984_UTM_Zone_32N",GEOGCS["GCS_WGS_1984",DATUM["D_WGS_1984",SPHEROID["WGS_1984",6378137.0,298.257223563]]],PROJECTION["Transverse_Mercator"],PARAMETER["False_Easting",500000.0],PARAMETER["False_Northing",0.0],PARAMETER["Central_Meridian",9.0],PARAMETER["Scale_Factor",0.9996],PARAMETER["Latitude_Of_Origin",0.0],UNIT["Meter",1.0]])");
    std::string error;
    const auto file = geodata::read_shapefile(dir / "t.shp", error);
    ASSERT_TRUE(file.has_value()) << error;
    ASSERT_EQ(file->records.size(), 1u);
    EXPECT_EQ(file->records[0].fields.at("DEN_REG"), "Valle d'Ao");
    ASSERT_EQ(file->records[0].polygons.size(), 1u);
    const geo::Polygon& p = file->records[0].polygons[0];
    EXPECT_EQ(p.holes.size(), 1u);
    EXPECT_GT(geo::signed_area_deg2(p.outer), 0.0);
    EXPECT_LT(geo::signed_area_deg2(p.holes[0]), 0.0);
    EXPECT_NEAR(geo::polygon_area_km2(p), 100.0 / (0.9996 * 0.9996) - 4.0 / (0.9996 * 0.9996), 0.3);
    EXPECT_NEAR(geo::bounds_of(p.outer).min_lon, 9.0, 1e-6) << "easting 500000 is the central meridian";

    geodata::ReferenceInfo info{"istat_confini_2026_g", "test", "t.shp", kToday, "DEN_REG", "DEN_REG"};
    test::write_file(dir / "t.geojson", geodata::reference_geojson(*file, info));
    const auto layer = load_reference(dir / "t.geojson", error);
    ASSERT_TRUE(layer.has_value()) << error;
    EXPECT_EQ(layer->source, "istat_confini_2026_g");
    ASSERT_EQ(layer->features.size(), 1u);
    EXPECT_EQ(layer->features[0].name, "Valle d'Ao");
    EXPECT_EQ(layer->features[0].geometry[0].holes.size(), 1u);
    EXPECT_NE(layer->at(geo::LonLat{9.01, 45.0}), nullptr);
    EXPECT_TRUE(layer->nearest_vertex(p.outer[0], 1e-3).has_value());

    // Truncated shapefile.
    test::write_file(dir / "t.shp", shp.substr(0, 120));
    EXPECT_FALSE(geodata::read_shapefile(dir / "t.shp", error).has_value());
}

TEST(Editor, RegenerationFillsLandLeftByARedrawnProvince) {
    // Two seeds on one square of land; "west" is redrawn smaller and protected.
    provinces::Dataset d = write_set("regenerate");
    d.set.extent = {test::square(-5, -5, 15)};
    d.set.seeds = {{"west", {0.5, 0.5}, "test", "West", ""}, {"east", {1.5, 0.5}, "test", "East", ""}};
    const geo::MultiPolygon land{test::square(0, 0, 2)};
    EditSession s(d, "github:editor", kToday);
    std::string error;
    ASSERT_TRUE(s.begin("west", error));
    const ReferenceLayer layer = reference_layer();  // 0.6 x 0.6 inside west
    ASSERT_TRUE(s.adopt_reference(layer, layer.features[0], &land, error)) << error;
    ASSERT_TRUE(s.regenerate_drafts(land, error)) << error;
    const double total = geo::area_km2(s.dataset().find("west")->geometry) + geo::area_km2(s.dataset().find("east")->geometry);
    EXPECT_NEAR(total, geo::area_km2(land), geo::area_km2(land) * 1e-3) << "no land is left without a province";
    EXPECT_EQ(s.dataset().find("east")->generation_method, provinces::GenerationMethod::Automatic) << "the neighbour stays a draft";
    const SaveResult saved = s.save("west on the modern unit");
    ASSERT_TRUE(saved.ok) << saved.message;
    EXPECT_NE(saved.message.find("regenerated"), std::string::npos) << saved.message;
}

TEST(Editor, AdministrativeSetsAreNotRegeneratedAsVoronoi) {
    provinces::Dataset d = write_set("admin_set");
    d.set.generation_method = "admin_units";
    EditSession s(d, "github:editor", kToday);
    std::string error;
    EXPECT_FALSE(s.regenerate_drafts({test::square(0, 0, 2)}, error));
    EXPECT_NE(error.find("administrative units"), std::string::npos);
    EXPECT_EQ(s.unsaved_changes(), 0u);
}
