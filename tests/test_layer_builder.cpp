#include <gtest/gtest.h>

#include "geo/geometry.hpp"
#include "geo/layer_builder.hpp"
#include "test_support.hpp"

using namespace aeternum;

TEST(Triangulation, AreaIsPreservedWithHoles) {
    const geo::Polygon p = test::square_with_hole(0, 0, 10, 4);
    const auto triangles = geo::triangulate(p);
    ASSERT_FALSE(triangles.empty());
    EXPECT_EQ(triangles.size() % 3, 0u);
    EXPECT_NEAR(geo::triangulated_area_deg2(p, triangles), 100.0 - 16.0, 1e-9);
}

TEST(Triangulation, ConcavePolygon) {
    geo::Polygon u;
    u.outer = {{0, 0}, {10, 0}, {10, 10}, {7, 10}, {7, 3}, {3, 3}, {3, 10}, {0, 10}};
    const auto triangles = geo::triangulate(u);
    EXPECT_EQ(triangles.size(), 3u * (u.outer.size() - 2));
    EXPECT_NEAR(geo::triangulated_area_deg2(u, triangles), geo::polygon_area_deg2(u), 1e-9);
}

TEST(LayerBuilder, BuildsRangesForEveryFeature) {
    geo::LayerBuilder builder("test", geo::LayerKind::Fill);
    geo::IssueLog log;
    builder.add_polygons("a", "A", "Land", {test::square(0, 0, 1)}, log);
    builder.add_polygons("b", "B", "Land", {test::square_with_hole(5, 5, 4, 2), test::square(20, 20, 1)}, log);
    const geo::MapLayer layer = builder.finish();
    ASSERT_EQ(layer.features.size(), 2u);
    EXPECT_EQ(layer.vertex_count(), 4u + 8u + 4u);
    const geo::MapFeature& b = layer.features[1];
    EXPECT_EQ(b.ring_count, 3u);
    EXPECT_TRUE(layer.rings[b.ring_first + 1].hole);
    EXPECT_FALSE(layer.rings[b.ring_first + 2].hole);
    EXPECT_EQ(b.fill_first, layer.features[0].fill_count);
    EXPECT_EQ(b.fill_first + b.fill_count, layer.fill_indices.size());
    EXPECT_EQ(b.outline_count, 2u * (4 + 4 + 4)) << "every ring edge is outlined";
    for (const std::uint32_t i : layer.fill_indices) EXPECT_LT(i, layer.vertex_count());
    EXPECT_GT(b.area_km2, 0.0);
    EXPECT_DOUBLE_EQ(b.bounds.max_lon, 21.0);
    EXPECT_EQ(log.items().size(), 0u);
}

TEST(LayerBuilder, AntimeridianAndPoleCutsAreNotOutlined) {
    // A piece ending on the +180 cut and touching the south pole.
    geo::Polygon p;
    p.outer = {{170, -90}, {180, -90}, {180, -80}, {170, -80}};
    geo::LayerBuilder builder("cut", geo::LayerKind::Fill);
    geo::IssueLog log;
    builder.add_polygons("piece", "", "Land", {p}, log);
    const geo::MapLayer layer = builder.finish();
    // 4 edges: pole edge (skip), meridian edge (skip), two real edges.
    EXPECT_EQ(layer.features[0].outline_count, 4u);
}

TEST(LayerBuilder, LinesBecomeSegments) {
    geo::LayerBuilder builder("rivers", geo::LayerKind::Line);
    builder.add_lines("po", "Po", "River", {{{7, 45}, {9, 45}, {12, 45}}, {{0, 0}}});
    const geo::MapLayer layer = builder.finish();
    ASSERT_EQ(layer.features.size(), 1u);
    EXPECT_EQ(layer.features[0].outline_count, 4u) << "2 segments, single-point line ignored";
    EXPECT_TRUE(layer.fill_indices.empty());
}
