#include <gtest/gtest.h>

#include "geo/clip.hpp"
#include "geo/geometry.hpp"
#include "test_support.hpp"
#include "world/ids.hpp"
#include "world/partition.hpp"

using namespace aeternum;

namespace {

world::ProvinceSet make_set(std::vector<std::pair<std::string, geo::LonLat>> seeds) {
    world::ProvinceSet set;
    set.id = "test_set";
    set.extent = {test::square(-50, -50, 100)};
    for (auto& [id, seed] : seeds) set.provinces.push_back({id, "Name " + id, seed});
    return set;
}

double area(const geo::MultiPolygon& m) {
    double a = 0;
    for (const auto& p : m) a += geo::polygon_area_deg2(p);
    return a;
}

}  // namespace

TEST(ProvinceIds, KeysAndTags) {
    EXPECT_TRUE(world::is_valid_key("terra_di_lavoro"));
    EXPECT_TRUE(world::is_valid_key("p42"));
    EXPECT_FALSE(world::is_valid_key("42p"));
    EXPECT_FALSE(world::is_valid_key("Roma"));
    EXPECT_FALSE(world::is_valid_key("../etc"));
    EXPECT_FALSE(world::is_valid_key(""));
    EXPECT_TRUE(world::is_valid_tag("VEN"));
    EXPECT_FALSE(world::is_valid_tag("Ven"));
    EXPECT_FALSE(world::is_valid_tag("VENE"));
}

TEST(Partition, TwoSeedsSplitAnIslandAlongTheBisector) {
    const geo::MultiPolygon land{test::square(0, 0, 10)};
    world::ProvinceSet set = make_set({{"west", {2.5, 5}}, {"east", {7.5, 5}}});
    geo::IssueLog log;
    const auto shapes = world::partition_provinces(set, land, log);
    ASSERT_EQ(shapes.size(), 2u);
    EXPECT_EQ(log.error_count(), 0u);
    EXPECT_NEAR(area(shapes[0].geometry), 50.0, 0.5) << "cos(lat) scaling is ~1 near the equator";
    EXPECT_NEAR(area(shapes[1].geometry), 50.0, 0.5);
    EXPECT_TRUE(geo::point_in_multipolygon({2.5, 5}, shapes[0].geometry));
    EXPECT_FALSE(geo::point_in_multipolygon({7.5, 5}, shapes[0].geometry));
}

TEST(Partition, ProvincesTileTheLandWithoutOverlap) {
    const geo::MultiPolygon land{test::square(0, 0, 10), test::square(12, 0, 3)};
    world::ProvinceSet set = make_set({{"a", {2, 2}}, {"b", {8, 2}}, {"c", {5, 8}}, {"d", {13, 1}}});
    geo::IssueLog log;
    const auto shapes = world::partition_provinces(set, land, log);
    double total = 0;
    for (const auto& s : shapes) total += area(s.geometry);
    EXPECT_NEAR(total, 109.0, 1e-3);
    for (std::size_t i = 0; i < shapes.size(); ++i) {
        for (std::size_t j = i + 1; j < shapes.size(); ++j) {
            EXPECT_NEAR(area(geo::clip_intersection(shapes[i].geometry, shapes[j].geometry)), 0.0, 1e-6);
        }
    }
}

TEST(Partition, ProvincesDoNotJumpAcrossAStrait) {
    // Two islands separated by a narrow strait; the seed of the east island is
    // closer to the west island's tip than the west seed is.
    const geo::MultiPolygon land{test::square(0, 0, 10), test::square(10.2, 0, 4)};
    world::ProvinceSet set = make_set({{"west", {1, 5}}, {"east", {10.5, 5}}});
    geo::IssueLog log;
    const auto shapes = world::partition_provinces(set, land, log);
    EXPECT_NEAR(area(shapes[0].geometry), 100.0, 1e-3) << "the whole west island";
    EXPECT_NEAR(area(shapes[1].geometry), 16.0, 1e-3) << "the whole east island";
}

TEST(Partition, SeedlessIslandGoesToTheNearestProvince) {
    const geo::MultiPolygon land{test::square(0, 0, 10), test::square(20, 0, 1), test::square(-6, 0, 1)};
    world::ProvinceSet set = make_set({{"west", {1, 5}}, {"east", {9, 5}}});
    geo::IssueLog log;
    const auto shapes = world::partition_provinces(set, land, log);
    EXPECT_TRUE(geo::point_in_multipolygon({20.5, 0.5}, shapes[1].geometry));
    EXPECT_TRUE(geo::point_in_multipolygon({-5.5, 0.5}, shapes[0].geometry));
}

TEST(Partition, SeedInWaterIsAttachedToNearestLandWithWarning) {
    const geo::MultiPolygon land{test::square(0, 0, 10)};
    world::ProvinceSet set = make_set({{"lagoon", {10.3, 5}}, {"inland", {2, 5}}});
    geo::IssueLog log;
    const auto shapes = world::partition_provinces(set, land, log);
    EXPECT_EQ(log.count("partition.seed_offshore"), 1u);
    EXPECT_GT(area(shapes[0].geometry), 10.0);
}

TEST(Partition, LandOutsideTheExtentIsIgnored) {
    const geo::MultiPolygon land{test::square(0, 0, 10)};
    world::ProvinceSet set = make_set({{"only", {2, 2}}});
    set.extent = {test::square(0, 0, 5)};
    geo::IssueLog log;
    const auto shapes = world::partition_provinces(set, land, log);
    EXPECT_NEAR(area(shapes[0].geometry), 25.0, 1e-3);
}

TEST(Partition, ExtentWithoutLandIsAnError) {
    world::ProvinceSet set = make_set({{"only", {60, 60}}});
    set.extent = {test::square(50, 50, 20)};
    geo::IssueLog log;
    (void)world::partition_provinces(set, {test::square(0, 0, 10)}, log);
    EXPECT_EQ(log.count("partition.no_land"), 1u);
}

TEST(Adjacency, SharedBordersCountCornersAndGapsDoNot) {
    const std::vector<geo::MultiPolygon> shapes{
        {test::square(0, 0, 1)},      // 0
        {test::square(1, 0, 1)},      // 1 shares an edge with 0
        {test::square(2, 1, 1)},      // 2 touches 1 at a corner only
        {test::square(0, 1.5, 1)},    // 3 separated from 0 by a 0.5 gap
        {test::square(1, 1, 1)},      // 4 shares edges with 1 and 2
    };
    const auto pairs = world::land_adjacency(shapes);
    auto has = [&](std::size_t a, std::size_t b) {
        return std::find(pairs.begin(), pairs.end(), std::make_pair(a, b)) != pairs.end();
    };
    EXPECT_TRUE(has(0, 1));
    EXPECT_FALSE(has(1, 2)) << "corner contact";
    EXPECT_FALSE(has(0, 3)) << "sea gap";
    EXPECT_TRUE(has(1, 4));
    EXPECT_TRUE(has(2, 4));
    EXPECT_TRUE(has(3, 4)) << "overlapping edge segment between y=1.5 and 2";
}
