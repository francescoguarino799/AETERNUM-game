#include <gtest/gtest.h>

#include <cstring>
#include <fstream>

#include "game/diagnostics.hpp"
#include "geo/layer_builder.hpp"
#include "test_support.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;

namespace {

world::WorldMap sample_map() {
    world::WorldMap map;
    map.fingerprint = 0x1234567890ABCDEFULL;
    map.source_summary = "test data";
    geo::IssueLog log;
    geo::LayerBuilder land("land_10m", geo::LayerKind::Fill);
    land.add_polygons("land_10m:0", "", "Land", {test::square_with_hole(0, 0, 10, 2)}, log);
    map.layers.push_back(land.finish());
    geo::LayerBuilder rivers("rivers_10m", geo::LayerKind::Line);
    rivers.add_lines("rivers_10m:0", "Po", "River", {{{7, 45}, {12, 45}}});
    map.layers.push_back(rivers.finish());
    geo::LayerBuilder provinces("provinces", geo::LayerKind::Fill);
    provinces.add_polygons("alpha", "Alpha", "set", {test::square(0, 0, 1)}, log);
    provinces.add_polygons("beta", "Beta", "set", {test::square(1, 0, 1)}, log);
    map.layers.push_back(provinces.finish());
    world::ProvinceRecord a;
    a.id = "alpha";
    a.name = "Alpha";
    a.set_id = "set";
    a.continent = "Europe";
    a.seed = {0.5, 0.5};
    a.label_point = {0.5, 0.5};
    a.area_km2 = 12345.5;
    a.feature = 0;
    a.neighbors = {1};
    world::ProvinceRecord b = a;
    b.id = "beta";
    b.feature = 1;
    b.label_point = {1.5, 0.5};
    b.neighbors = {0};
    map.provinces = {a, b};
    return map;
}

std::vector<char> read_bytes(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void write_bytes(const std::filesystem::path& path, const std::vector<char>& bytes) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

}  // namespace

TEST(WorldMapIo, RoundTripPreservesEverything) {
    const auto path = test::temp_dir("io") / "roundtrip.aegeo";
    const world::WorldMap original = sample_map();
    ASSERT_EQ(world::write_world_map(path, original), "");
    std::string error;
    const auto loaded = world::read_world_map(path, error);
    ASSERT_TRUE(loaded.has_value()) << error;
    EXPECT_EQ(loaded->fingerprint, original.fingerprint);
    EXPECT_EQ(loaded->source_summary, "test data");
    ASSERT_EQ(loaded->layers.size(), 3u);
    for (std::size_t i = 0; i < 3; ++i) {
        const geo::MapLayer& a = original.layers[i];
        const geo::MapLayer& b = loaded->layers[i];
        EXPECT_EQ(a.id, b.id);
        EXPECT_EQ(a.kind, b.kind);
        EXPECT_EQ(a.coords, b.coords);
        EXPECT_EQ(a.fill_indices, b.fill_indices);
        EXPECT_EQ(a.outline_indices, b.outline_indices);
        ASSERT_EQ(a.features.size(), b.features.size());
        EXPECT_EQ(a.features[0].key, b.features[0].key);
        EXPECT_EQ(a.features[0].fill_count, b.features[0].fill_count);
        EXPECT_DOUBLE_EQ(a.features[0].area_km2, b.features[0].area_km2);
        ASSERT_EQ(a.rings.size(), b.rings.size());
        for (std::size_t r = 0; r < a.rings.size(); ++r) EXPECT_EQ(a.rings[r].hole, b.rings[r].hole);
    }
    ASSERT_EQ(loaded->provinces.size(), 2u);
    EXPECT_EQ(loaded->provinces[1].id, "beta");
    EXPECT_EQ(loaded->provinces[0].neighbors, std::vector<std::uint32_t>{1});
    EXPECT_DOUBLE_EQ(loaded->provinces[0].area_km2, 12345.5);
    EXPECT_EQ(world::read_world_map_fingerprint(path), original.fingerprint);
    EXPECT_FALSE(std::filesystem::exists(path.string() + ".tmp"));
}

TEST(WorldMapIo, MissingFileExplainsWhatToDo) {
    std::string error;
    EXPECT_FALSE(world::read_world_map("nope/world.aegeo", error).has_value());
    EXPECT_NE(error.find("run the importer"), std::string::npos);
}

TEST(WorldMapIo, RejectsBadMagic) {
    const auto path = test::temp_dir("io") / "magic.aegeo";
    test::write_file(path, "NOTAMAPFILE....................");
    std::string error;
    EXPECT_FALSE(world::read_world_map(path, error).has_value());
    EXPECT_NE(error.find("bad magic"), std::string::npos);
    EXPECT_FALSE(world::read_world_map_fingerprint(path).has_value());
}

TEST(WorldMapIo, RejectsOtherFormatVersions) {
    const auto path = test::temp_dir("io") / "version.aegeo";
    ASSERT_EQ(world::write_world_map(path, sample_map()), "");
    std::vector<char> bytes = read_bytes(path);
    bytes[8] = 99;  // version field follows the 8-byte magic
    write_bytes(path, bytes);
    std::string error;
    EXPECT_FALSE(world::read_world_map(path, error).has_value());
    EXPECT_NE(error.find("re-run the importer"), std::string::npos);
}

TEST(WorldMapIo, RejectsTruncatedFiles) {
    const auto path = test::temp_dir("io") / "truncated.aegeo";
    ASSERT_EQ(world::write_world_map(path, sample_map()), "");
    std::vector<char> bytes = read_bytes(path);
    for (const std::size_t keep : {bytes.size() / 2, bytes.size() - 3, std::size_t{20}}) {
        write_bytes(path, std::vector<char>(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(keep)));
        std::string error;
        EXPECT_FALSE(world::read_world_map(path, error).has_value()) << "kept " << keep << " bytes";
    }
}

TEST(WorldMapIo, RejectsOutOfRangeIndices) {
    world::WorldMap map = sample_map();
    map.layers[0].fill_indices[0] = 9999;  // points past the vertex buffer
    const auto path = test::temp_dir("io") / "indices.aegeo";
    ASSERT_EQ(world::write_world_map(path, map), "");
    std::string error;
    EXPECT_FALSE(world::read_world_map(path, error).has_value());
    EXPECT_NE(error.find("out of bounds"), std::string::npos);
}

TEST(WorldMapIo, RejectsHugeCountsWithoutAllocating) {
    const auto path = test::temp_dir("io") / "huge.aegeo";
    ASSERT_EQ(world::write_world_map(path, sample_map()), "");
    std::vector<char> bytes = read_bytes(path);
    // magic(8) version(4) fingerprint(8) summary(4+9) layer count(8) id(4+8) kind(4) -> coords count
    const std::size_t coords_count = 8 + 4 + 8 + 4 + 9 + 8 + 4 + 8 + 4;
    const std::uint64_t huge = 150'000'000;
    std::memcpy(bytes.data() + coords_count, &huge, sizeof huge);
    write_bytes(path, bytes);
    std::string error;
    EXPECT_FALSE(world::read_world_map(path, error).has_value());
    EXPECT_NE(error.find("larger than the file"), std::string::npos) << error;
}

TEST(WorldMapIo, ProvinceMustReferenceAnExistingFeature) {
    world::WorldMap map = sample_map();
    map.provinces[1].feature = 7;
    const auto path = test::temp_dir("io") / "province.aegeo";
    ASSERT_EQ(world::write_world_map(path, map), "");
    std::string error;
    EXPECT_FALSE(world::read_world_map(path, error).has_value());
    EXPECT_NE(error.find("missing feature"), std::string::npos);
}

// Load checks (docs/topology.md, section 8): critical problems stop the game,
// the others are listed.
TEST(WorldMapIo, CriticalProblemsStopTheLoad) {
    const auto dir = test::temp_dir("io");
    std::string error;
    world::WorldMap duplicate = sample_map();
    duplicate.provinces[1].id = "alpha";
    ASSERT_EQ(world::write_world_map(dir / "duplicate.aegeo", duplicate), "");
    EXPECT_FALSE(world::read_world_map(dir / "duplicate.aegeo", error).has_value());
    EXPECT_NE(error.find("duplicate province id"), std::string::npos) << error;
    world::WorldMap self = sample_map();
    self.provinces[0].neighbors = {0, 1};
    ASSERT_EQ(world::write_world_map(dir / "self.aegeo", self), "");
    EXPECT_FALSE(world::read_world_map(dir / "self.aegeo", error).has_value());
    EXPECT_NE(error.find("own neighbour"), std::string::npos) << error;
}

TEST(WorldMapIo, NonCriticalProblemsAreListed) {
    EXPECT_TRUE(world::world_map_warnings(sample_map()).empty());
    world::WorldMap map = sample_map();
    map.provinces[1].neighbors.clear();  // alpha -> beta, not back
    map.provinces[1].label_point = {50.0, 50.0};
    const auto warnings = world::world_map_warnings(map);
    ASSERT_EQ(warnings.size(), 2u);
    EXPECT_NE(warnings[0].find("label point"), std::string::npos);
    EXPECT_NE(warnings[1].find("1 neighbour links are not mutual"), std::string::npos);
}

// Mode 5 colours: a province named by a finding (as province or as the
// neighbour) takes the colour of its worst finding; the others stay neutral.
TEST(WorldMapIo, DiagnosticColoursFollowTheWorstFinding) {
    const world::WorldMap map = sample_map();
    game::Diagnostics d;
    d.findings.push_back({game::Severity::Review, "adjacency.point_contact", "alpha", "", "m", {0.5, 0.5}});
    d.findings.push_back({game::Severity::Error, "overlap.area", "gamma", "alpha", "m", {0.5, 0.5}});
    const auto colors = game::diagnostic_colors(map, d);
    ASSERT_EQ(colors.size(), 2u);
    const game::Rgba error = game::severity_color(game::Severity::Error);
    EXPECT_GT(colors[0][0], colors[0][1]) << "alpha: reddish (error, as the other province)";
    EXPECT_GT(colors[0][0], error[0]) << "lighter than the marker colour";
    EXPECT_EQ(colors[1], (game::Rgba{226, 221, 204, 255})) << "beta: no finding";
}
