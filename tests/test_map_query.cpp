#include <gtest/gtest.h>

#include "game/map_query.hpp"
#include "geo/layer_builder.hpp"
#include "test_support.hpp"

using namespace aeternum;

namespace {

// A tiny synthetic planet: one continent, one province on it with a lake,
// a sea, and modern reference data.
world::WorldMap tiny_world() {
    world::WorldMap map;
    geo::IssueLog log;
    geo::LayerBuilder land("land_10m", geo::LayerKind::Fill);
    land.add_polygons("land_10m:0", "", "Land", {test::square(0, 0, 20)}, log);
    land.add_polygons("land_10m:1", "", "Minor island", {test::square(30, 0, 1)}, log);
    map.layers.push_back(land.finish());
    geo::LayerBuilder lakes("lakes_10m", geo::LayerKind::Fill);
    lakes.add_polygons("lakes_10m:0", "Lago Test", "Lake", {test::square(2, 2, 1)}, log);
    map.layers.push_back(lakes.finish());
    geo::LayerBuilder marine("marine", geo::LayerKind::Fill);
    marine.add_polygons("marine:0", "Mare Test", "sea", {test::square(-10, -10, 9)}, log);
    map.layers.push_back(marine.finish());
    geo::LayerBuilder countries("modern_countries", geo::LayerKind::Fill);
    countries.add_polygons("modern_countries:0", "Paese moderno", "Europe", {test::square(0, 0, 20)}, log);
    map.layers.push_back(countries.finish());
    geo::LayerBuilder provinces("provinces", geo::LayerKind::Fill);
    provinces.add_polygons("alpha", "Alpha", "set", {test::square(0, 0, 5)}, log);
    map.layers.push_back(provinces.finish());
    world::ProvinceRecord alpha;
    alpha.id = "alpha";
    alpha.name = "Alpha";
    alpha.set_id = "set";
    alpha.feature = 0;
    map.provinces.push_back(alpha);
    return map;
}

world::Campaign tiny_campaign() {
    world::Campaign c;
    c.id = "tiny";
    c.status = "demo";
    world::Nation alpha;
    alpha.tag = "AAA";
    alpha.name = "Alpha State";
    alpha.color = {200, 10, 10};
    alpha.government = "republic";
    c.nations.push_back(alpha);
    c.provinces["alpha"].owner = "AAA";
    return c;
}

}  // namespace

TEST(MapQuery, PickPriority) {
    const world::WorldMap map = tiny_world();
    const game::MapQuery query(map);
    const auto lake = query.pick({2.5, 2.5});
    EXPECT_EQ(lake.kind, game::PickKind::Lake);
    ASSERT_TRUE(lake.province.has_value()) << "a lake knows the province around it";
    EXPECT_EQ(query.pick({4, 4}).kind, game::PickKind::Province);
    const auto land = query.pick({15, 15});
    EXPECT_EQ(land.kind, game::PickKind::Land);
    EXPECT_EQ(land.feature, 0u);
    EXPECT_EQ(query.pick({30.5, 0.5}).feature, 1u) << "minor island";
    EXPECT_EQ(query.pick({-5, -5}).kind, game::PickKind::Sea);
    EXPECT_EQ(query.pick({-100, 50}).kind, game::PickKind::None);
}

TEST(MapQuery, PoliticalColorsComeOnlyFromTheCampaign) {
    const world::WorldMap map = tiny_world();
    const world::Campaign campaign = tiny_campaign();
    const auto owned = game::political_colors(map, &campaign);
    ASSERT_EQ(owned.size(), 1u);
    EXPECT_EQ(owned[0], (game::Rgba{200, 10, 10, 255}));
    const auto unowned = game::political_colors(map, nullptr);
    EXPECT_NE(unowned[0], owned[0]);
}

TEST(MapQuery, ProvinceColorsAreDeterministic) {
    const world::WorldMap map = tiny_world();
    EXPECT_EQ(game::province_colors(map), game::province_colors(map));
}
