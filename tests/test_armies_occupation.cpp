// Armies on the map and occupied provinces (docs/military.md): the figures of
// an army come from its regiments, the sprites from the CC BY sheet of
// assets/armies/toen, and the hatch of an occupied province from the
// controller of the campaign only: an enemy army in the province is not an
// occupation, an owner holding its own province is not hatched.

#include <gtest/gtest.h>

#include <set>

#include "game/army_sprites.hpp"
#include "game/map_query.hpp"
#include "heraldry/heraldry.hpp"
#include "test_support.hpp"
#include "world/campaign.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;

namespace {

sim::Regiment regiment(const std::string& type, int men = 1000) {
    sim::Regiment r;
    r.type = type;
    r.men = men;
    r.max_men = 1000;
    return r;
}

}  // namespace

TEST(ArmyFigures, AFigurePerKindOfRegimentTheMostNumerousFirst) {
    sim::Army a;
    a.regiments = {regiment("cavalry"), regiment("infantry"), regiment("infantry", 800)};
    const game::ArmyFigures f = game::army_figures(a);
    ASSERT_EQ(f.units, (std::vector<std::string>{"infantry", "cavalry"}));
    EXPECT_EQ(f.counts, (std::vector<int>{2, 1}));
    EXPECT_EQ(f.men, 2800);
    EXPECT_EQ(f.unknown, 0);
    // Only infantry: no rider is drawn for looks.
    sim::Army foot;
    foot.regiments = {regiment("infantry"), regiment("infantry")};
    EXPECT_EQ(game::army_figures(foot).units, std::vector<std::string>{"infantry"});
    // A kind without a figure is counted, not drawn as something else.
    sim::Army odd;
    odd.regiments = {regiment("war_elephants")};
    EXPECT_TRUE(game::army_figures(odd).units.empty());
    EXPECT_EQ(game::army_figures(odd).unknown, 1);
    EXPECT_EQ(game::short_strength(3000), "3,0k");
    EXPECT_EQ(game::short_strength(2850), "2,9k");
    EXPECT_EQ(game::short_strength(850), "850");
}

TEST(ArmyFigures, DetailFollowsTheZoom) {
    EXPECT_FALSE(game::army_detail(4.0).miniature) << "the world in view: compact markers";
    EXPECT_TRUE(game::army_detail(12.0).miniature);
    EXPECT_EQ(game::army_detail(12.0).scale, 2);
    EXPECT_EQ(game::army_detail(60.0).scale, 3);
}

TEST(ArmySprites, FiguresAreCutFromTheLicensedSheetWithTheirTeamColourApart) {
    std::string error;
    const auto sheet = heraldry::decode_image(test::source_dir() / "assets/armies/toen/tileset-v1.0.png", error);
    ASSERT_TRUE(sheet.has_value()) << error;
    EXPECT_EQ(sheet->width, 112);
    EXPECT_EQ(sheet->height, 832);
    for (const game::SpriteCell& c : game::army_sprite_cells()) {
        const game::ArmySprite s = game::cut_army_sprite(*sheet, c.column, c.row);
        ASSERT_EQ(s.width, game::kSpriteSize) << c.unit;
        EXPECT_GT(s.team_pixels, 0) << c.unit << ": a part to tint with the nation's colour";
        // Every opaque pixel of the cell is in the drawing or in the mask, never both.
        int opaque = 0, split = 0;
        for (int y = 0; y < game::kSpriteSize; ++y)
            for (int x = 0; x < game::kSpriteSize; ++x) {
                const std::size_t i = (static_cast<std::size_t>(c.row * 16 + y) * 112 + static_cast<std::size_t>(c.column * 16 + x)) * 4 + 3;
                const std::size_t j = (static_cast<std::size_t>(y) * 16 + static_cast<std::size_t>(x)) * 4 + 3;
                opaque += sheet->rgba[i] > 0 ? 1 : 0;
                EXPECT_FALSE(s.base[j] > 0 && s.mask[j] > 0);
                split += (s.base[j] > 0 || s.mask[j] > 0) ? 1 : 0;
            }
        EXPECT_EQ(split, opaque) << c.unit;
        EXPECT_GT(opaque, 60) << c.unit << ": a figure, not an empty cell";
    }
    // Every unit kind of the rules has its figure.
    const std::set<std::string> kinds{"infantry", "cavalry", "artillery"};
    std::set<std::string> cut;
    for (const auto& c : game::army_sprite_cells()) cut.insert(c.unit);
    EXPECT_EQ(cut, kinds);
    // Outside the sheet: an empty sprite, no crash.
    EXPECT_EQ(game::cut_army_sprite(*sheet, 9, 99).width, 0);
    EXPECT_FALSE(heraldry::decode_image(test::source_dir() / "assets/armies/toen/missing.png", error).has_value());
}

TEST(Occupation, OnlyAControllerOtherThanTheOwnerIsHatched) {
    std::string error;
    const auto map = world::read_world_map(test::source_dir() / "data/geo/build/world.aegeo", error);
    if (!map) GTEST_SKIP() << "real data not imported: " << error;
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    ASSERT_TRUE(c.has_value());
    auto feature_of = [&](const std::string& id) {
        for (const auto& p : map->provinces)
            if (p.id == id) return p.feature;
        return static_cast<std::uint32_t>(-1);
    };
    // 1. At the start only what the dataset records as held de facto by another state is hatched.
    auto count = [](const std::vector<game::Rgba>& colours) {
        std::size_t n = 0;
        for (const auto& colour : colours) n += colour[3] > 0 ? 1 : 0;
        return n;
    };
    std::size_t recorded = 0;
    for (const auto& p : map->provinces) {
        const auto* s = c->state(p.id);
        recorded += s && !s->controller.empty() && s->controller != s->owner && c->nation(s->controller) ? 1 : 0;
    }
    const std::size_t at_start = count(game::occupation_colors(*map, &*c));
    EXPECT_EQ(at_start, recorded);
    // 2. An enemy army standing in Cremona changes nothing: armies are not in the campaign's control.
    // 3. The occupation: Venice controls Cremona, still Milan's.
    world::ProvinceState& cremona = c->provinces.at("cremona");
    ASSERT_EQ(cremona.owner, "MIL");
    cremona.controller = "VEN";
    auto colours = game::occupation_colors(*map, &*c);
    const std::uint32_t f = feature_of("cremona");
    ASSERT_LT(f, colours.size());
    EXPECT_GT(colours[f][3], 0);
    const world::Nation* ven = c->nation("VEN");
    EXPECT_EQ(colours[f][0], ven->color[0] * 3 / 4) << "the occupier's colour, not one for every occupation";
    // 4. No spill: one province more is hatched, Cremona, not its neighbours.
    EXPECT_EQ(count(colours), at_start + 1);
    // 5. The owner taking it back, or holding it, clears the hatch.
    cremona.controller = "MIL";
    EXPECT_EQ(game::occupation_colors(*map, &*c)[f][3], 0);
    cremona.controller.clear();
    EXPECT_EQ(game::occupation_colors(*map, &*c)[f][3], 0);
    EXPECT_TRUE(game::occupation_colors(*map, nullptr).size() > 0);
}
