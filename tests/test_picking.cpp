#include <gtest/gtest.h>

#include "geo/layer_builder.hpp"
#include "map/picking.hpp"
#include "test_support.hpp"

using namespace aeternum;

namespace {

geo::MapLayer make_layer() {
    geo::LayerBuilder builder("test", geo::LayerKind::Fill);
    geo::IssueLog log;
    builder.add_polygons("big", "Sea", "", {test::square(0, 0, 20)}, log);          // 0
    builder.add_polygons("gulf", "Gulf", "", {test::square(2, 2, 3)}, log);         // 1, inside 0
    builder.add_polygons("ring", "Ring", "", {test::square_with_hole(40, 0, 10, 4)}, log);  // 2
    builder.add_polygons("east", "East", "", {test::square(175, -5, 5)}, log);      // 3, touches 180
    builder.add_polygons("multi", "Multi", "", {test::square(60, 60, 1), test::square(70, 60, 1)}, log);  // 4
    return builder.finish();
}

}  // namespace

TEST(Picking, FindsFeatureAndPrefersTheSmallest) {
    const geo::MapLayer layer = make_layer();
    const map::FeatureIndex index(layer);
    EXPECT_EQ(index.pick({10, 10}), 0u);
    EXPECT_EQ(index.pick({3, 3}), 1u) << "the gulf is smaller than the sea containing it";
    EXPECT_FALSE(index.pick({-30, -30}).has_value());
}

TEST(Picking, HolesAreNotPicked) {
    const geo::MapLayer layer = make_layer();
    const map::FeatureIndex index(layer);
    EXPECT_EQ(index.pick({41, 1}), 2u);
    EXPECT_FALSE(index.pick({45, 5}).has_value()) << "centre of the hole";
}

TEST(Picking, EveryPartOfAMultiPolygon) {
    const geo::MapLayer layer = make_layer();
    const map::FeatureIndex index(layer);
    EXPECT_EQ(index.pick({60.5, 60.5}), 4u);
    EXPECT_EQ(index.pick({70.5, 60.5}), 4u);
    EXPECT_FALSE(index.pick({65.5, 60.5}).has_value());
}

TEST(Picking, LongitudeIsWrappedBeforeLookup) {
    const geo::MapLayer layer = make_layer();
    const map::FeatureIndex index(layer);
    EXPECT_EQ(index.pick({177 - 360, -2}), 3u);
    EXPECT_EQ(index.pick({10 + 360, 10}), 0u);
}

TEST(Picking, EmptyIndexPicksNothing) {
    const map::FeatureIndex index;
    EXPECT_FALSE(index.pick({0, 0}).has_value());
}
