// P1 (docs/reports/gui/PHASE_P1_REPORT.md): where a drawing on the map may stand so that no name is covered, and how
// formations that touch are drawn as one. Drawing only: the functions read boxes and give boxes, nothing else.

#include <gtest/gtest.h>

#include <algorithm>
#include <set>

#include "game/map_legibility.hpp"

using namespace aeternum;
using game::BoxIndex;
using game::ClusterItem;
using game::Fit;
using game::FitRequest;
using game::FitRules;
using game::ScreenBox;

namespace {

FitRequest city_at(float x, float y) {  // a 60 x 50 drawing standing on its anchor, like a city on its ground
    FitRequest r;
    r.x = x, r.y = y;
    r.scaled = {-30, -40, 30, 10};
    return r;
}

bool touches(const BoxIndex& names, const ScreenBox& b) { return names.hits(b); }

}  // namespace

TEST(MapLegibilityIndex, FindsOnlyTheBoxesItTouchesAcrossCells) {
    BoxIndex index(32);
    index.add({0, 0, 10, 10});
    index.add({100, 100, 300, 120});  // across several cells
    index.add({5, 5, 5, 20});         // empty: never added
    EXPECT_EQ(index.boxes().size(), 2u);
    std::vector<std::size_t> hit;
    index.query({250, 110, 260, 115}, hit);
    ASSERT_EQ(hit.size(), 1u);
    EXPECT_EQ(hit[0], 1u);
    index.query({5, 5, 150, 105}, hit);
    EXPECT_EQ(hit, (std::vector<std::size_t>{0, 1}));
    EXPECT_FALSE(index.hits({20, 20, 90, 90}));
    EXPECT_FALSE(index.hits({10, 0, 20, 10}));  // edges that only meet do not overlap
}

TEST(MapLegibilityFit, StaysWhereItIsWhenNothingIsCovered) {
    BoxIndex names;
    names.add({500, 500, 600, 520});
    const Fit f = game::fit_clear(city_at(100, 100), names, FitRules{{1, 0.8f, 0.65f}, 80, 2});
    EXPECT_TRUE(f.clear);
    EXPECT_FALSE(f.moved());
    EXPECT_FLOAT_EQ(f.scale, 1.0f);
}

TEST(MapLegibilityFit, FirstSmallerInPlaceThenMoved) {
    // A name just above the top of the drawing: at 0.8 the drawing no longer reaches it, so it stays in place.
    BoxIndex names;
    names.add({60, 40, 140, 64});  // the drawing at scale 1 reaches up to y 60 (100 - 40); at 0.8 up to 68
    const Fit smaller = game::fit_clear(city_at(100, 100), names, FitRules{{1, 0.8f, 0.65f}, 80, 2});
    EXPECT_TRUE(smaller.clear);
    EXPECT_FALSE(smaller.moved());
    EXPECT_FLOAT_EQ(smaller.scale, 0.8f);
    EXPECT_FALSE(touches(names, game::fitted_box(city_at(100, 100), smaller)));

    // A name across the middle: no scale clears it in place, so the drawing moves beside it, at full size.
    BoxIndex across;
    across.add({40, 80, 160, 96});
    const Fit moved = game::fit_clear(city_at(100, 100), across, FitRules{{1, 0.8f, 0.65f}, 120, 2});
    EXPECT_TRUE(moved.clear);
    EXPECT_TRUE(moved.moved());
    EXPECT_FLOAT_EQ(moved.scale, 1.0f);
    EXPECT_FALSE(touches(across, game::fitted_box(city_at(100, 100), moved)));
}

TEST(MapLegibilityFit, NeverFurtherThanTheLimitNorOutsideTheAllowedArea) {
    BoxIndex names;
    names.add({0, 0, 400, 400});  // the name covers everything around
    const Fit f = game::fit_clear(city_at(200, 200), names, FitRules{{1, 0.8f, 0.65f}, 50, 2});
    EXPECT_FALSE(f.clear);  // nothing within 50 px is free: the caller falls back (the compact siege mark)
    EXPECT_FALSE(f.moved());
    EXPECT_FLOAT_EQ(f.scale, 0.65f);

    // Free room below the name, but the allowed area (the province) ends at y 130: the move is refused.
    BoxIndex one;
    one.add({40, 80, 160, 96});
    const auto province = [](const ScreenBox& b, float, float) { return b.y1 <= 130; };
    const Fit refused = game::fit_clear(city_at(100, 100), one, FitRules{{1, 0.8f, 0.65f}, 120, 2}, province);
    if (refused.clear) {
        EXPECT_LE(game::fitted_box(city_at(100, 100), refused).y1, 130.0f);
        EXPECT_FALSE(touches(one, game::fitted_box(city_at(100, 100), refused)));
    }
    const auto nowhere = [](const ScreenBox&, float, float) { return false; };
    EXPECT_FALSE(game::fit_clear(city_at(100, 100), one, FitRules{{1, 0.8f, 0.65f}, 120, 2}, nowhere).clear);
}

TEST(MapLegibilityFit, SameInputsSameResult) {
    BoxIndex names;
    for (int i = 0; i < 40; ++i) names.add({static_cast<float>(i * 37 % 500), static_cast<float>(i * 53 % 400), static_cast<float>(i * 37 % 500 + 70), static_cast<float>(i * 53 % 400 + 16)});
    for (int k = 0; k < 20; ++k) {
        const FitRequest r = city_at(static_cast<float>(k * 25), static_cast<float>(k * 19));
        const Fit a = game::fit_clear(r, names, FitRules{{1, 0.8f, 0.65f}, 90, 2});
        const Fit b = game::fit_clear(r, names, FitRules{{1, 0.8f, 0.65f}, 90, 2});
        EXPECT_EQ(a.dx, b.dx);
        EXPECT_EQ(a.dy, b.dy);
        EXPECT_EQ(a.scale, b.scale);
        EXPECT_EQ(a.clear, b.clear);
        if (a.clear) EXPECT_FALSE(names.hits(game::fitted_box(r, a)));
    }
}

TEST(MapLegibilityFit, ThePlateKeepsItsSizeAndFollowsTheFeet) {
    FitRequest r;
    r.x = 100, r.y = 100;
    r.scaled = {-20, -40, 20, 10};  // figures, feet at +10
    r.fixed = {-15, 12, 15, 26};    // the plate under the feet
    const ScreenBox full = game::fitted_box(r, Fit{0, 0, 1, true});
    EXPECT_FLOAT_EQ(full.y1, 126);
    const ScreenBox small = game::fitted_box(r, Fit{0, 0, 0.5f, true});
    EXPECT_FLOAT_EQ(small.y0, 80);         // the lance tips come down
    EXPECT_FLOAT_EQ(small.y1, 121);        // the feet at +5, the plate 2..16 under them
    EXPECT_FLOAT_EQ(small.x1 - small.x0, 30);  // the plate, wider than the small figures, keeps its width
}

TEST(MapLegibilityCluster, OneStateTouchingBecomesOneLedByTheStrongest) {
    std::vector<ClusterItem> items{
        {7, "OTT", {0, 0, 50, 40}, 3000, false},
        {3, "OTT", {30, 10, 80, 50}, 9000, false},  // touches 7: the strongest leads
        {9, "UNG", {20, 0, 70, 40}, 5000, false},   // touches both, other state: its own group
        {4, "OTT", {300, 0, 350, 40}, 1000, false}, // far: alone
    };
    const auto groups = game::cluster_overlapping(items);
    ASSERT_EQ(groups.size(), 3u);
    std::set<std::size_t> seen;
    for (const auto& g : groups)
        for (const std::size_t i : g) EXPECT_TRUE(seen.insert(i).second);  // every army in exactly one group
    EXPECT_EQ(seen.size(), items.size());
    const auto led_by = [&](std::uint64_t id) {
        for (const auto& g : groups)
            if (items[g.front()].id == id) return g;
        return std::vector<std::size_t>{};
    };
    EXPECT_EQ(led_by(3), (std::vector<std::size_t>{1, 0}));
    EXPECT_EQ(led_by(9).size(), 1u);
    EXPECT_EQ(led_by(4).size(), 1u);
    // Ordered by the leader's id, whatever the input order.
    std::vector<ClusterItem> shuffled{items[3], items[2], items[0], items[1]};
    const auto again = game::cluster_overlapping(shuffled);
    ASSERT_EQ(again.size(), groups.size());
    for (std::size_t g = 0; g < again.size(); ++g) EXPECT_EQ(shuffled[again[g].front()].id, items[groups[g].front()].id);
}

TEST(MapLegibilityCluster, SelectedOrFightingStayAloneAndGroupsDoNotChain) {
    std::vector<ClusterItem> items{
        {1, "FRA", {0, 0, 50, 40}, 8000, false},
        {2, "FRA", {40, 0, 90, 40}, 2000, true},    // selected: never grouped
        {3, "FRA", {52, 0, 102, 40}, 1000, false},  // touches only 2 (alone), not 1: it leads a group
        {4, "FRA", {80, 0, 130, 40}, 500, false},   // touches 3, which leads it
        {5, "FRA", {120, 0, 170, 40}, 400, false},  // touches 4 but not 3, the leader: no chain, its own group
    };
    const auto groups = game::cluster_overlapping(items);
    for (const auto& g : groups) {
        if (std::find(g.begin(), g.end(), 1u) != g.end()) EXPECT_EQ(g.size(), 1u);  // 2 is alone, so 1 has no one
        if (items[g.front()].id == 2) EXPECT_EQ(g.size(), 1u);
        if (items[g.front()].id == 3) EXPECT_EQ(g, (std::vector<std::size_t>{2, 3}));
        if (items[g.front()].id == 5) EXPECT_EQ(g.size(), 1u);
    }
    std::size_t total = 0;
    for (const auto& g : groups) total += g.size();
    EXPECT_EQ(total, items.size());  // no army lost, none created
}

TEST(MapLegibilityCluster, HundredsOfArmiesAllAccountedFor) {
    std::vector<ClusterItem> items;
    for (std::uint64_t i = 1; i <= 600; ++i) {
        const float x = static_cast<float>((i * 97) % 1900), y = static_cast<float>((i * 61) % 1000);
        items.push_back({i, i % 3 == 0 ? "OTT" : (i % 3 == 1 ? "UNG" : "VEN"), {x, y, x + 60, y + 50}, static_cast<int>(1000 + (i * 37) % 9000), i % 50 == 0});
    }
    const auto groups = game::cluster_overlapping(items);
    std::set<std::uint64_t> ids;
    for (const auto& g : groups) {
        const ClusterItem& lead = items[g.front()];
        for (const std::size_t i : g) {
            EXPECT_TRUE(ids.insert(items[i].id).second);
            EXPECT_EQ(items[i].owner, lead.owner);  // only one state in a group
            EXPECT_LE(items[i].men, lead.men);      // the strongest leads
            if (g.size() > 1) EXPECT_FALSE(items[i].alone);
            EXPECT_TRUE(game::boxes_overlap(items[i].box, lead.box) || i == g.front());  // within one box of its leader
        }
    }
    EXPECT_EQ(ids.size(), items.size());
}
