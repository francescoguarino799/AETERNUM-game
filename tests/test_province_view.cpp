// Phase 2.6: the province panel's model (game::province_view) on the real world map and the real 1444 scenario: whose
// a province is, its controller and occupation, the facts the data hold and only those, the missing ones said once,
// its neighbours from the topology (symmetric, with their holders), the tooltip, the environment when loaded.

#include <gtest/gtest.h>

#include <algorithm>
#include <set>

#include "game/province_view.hpp"
#include "sim/economy.hpp"
#include "sim/military.hpp"
#include "test_support.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;

namespace {

struct World {
    world::WorldMap map;
    sim::EconomyRules economy;
    std::optional<sim::MilitaryRules> military;
    std::optional<world::EnvironmentDb> environment;
};

const World& real_world() {
    static const World w = [] {
        World out;
        std::string error;
        auto map = world::read_world_map(test::source_dir() / "data/geo/build/world.aegeo", error);
        EXPECT_TRUE(map.has_value()) << error;
        if (map) out.map = std::move(*map);
        geo::IssueLog log;
        if (auto r = sim::load_economy_rules(test::source_dir() / "data/rules/economy.json", log)) out.economy = *r;
        out.military = sim::load_military_rules(test::source_dir() / "data/rules/military.json", log, &out.economy);
        if (auto e = world::read_environment(test::source_dir() / "data/geo/build/environment.aeenv", error)) out.environment = std::move(*e);
        return out;
    }();
    return w;
}

sim::Simulation start_game(const std::string& player, const World& w) {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = player;
    sim::Simulation s(std::move(*c), setup);
    sim::install_economy(s, w.economy, nullptr);
    return s;
}

std::uint32_t index_of(const World& w, const std::string& id) {
    const world::ProvinceRecord* p = w.map.province(id);
    EXPECT_NE(p, nullptr) << id;
    return p ? static_cast<std::uint32_t>(p - w.map.provinces.data()) : 0;
}

const game::ProvinceFact* fact(const std::vector<game::ProvinceFact>& v, const std::string& label) {
    for (const game::ProvinceFact& f : v)
        if (f.label == label) return &f;
    return nullptr;
}

}  // namespace

TEST(ProvinceView, OwnerControllerAndTheFactsOfTheData) {
    const World& w = real_world();
    sim::Simulation g = start_game("VEN", w);
    const game::ProvinceContext ctx{w.map, &g.state().campaign, &g.state(), &w.economy, w.military ? &*w.military : nullptr, nullptr, "VEN"};
    const std::uint32_t venezia = index_of(w, "venezia");
    const game::ProvinceView v = game::province_view(ctx, venezia);
    ASSERT_TRUE(v.valid);
    EXPECT_EQ(v.name, w.map.provinces[venezia].name);
    EXPECT_EQ(v.owner, "VEN");
    EXPECT_EQ(v.owner_name, "Repubblica di Venezia");
    EXPECT_TRUE(v.own) << "the state played";
    EXPECT_TRUE(v.capital);
    EXPECT_FALSE(v.occupied);
    EXPECT_TRUE(v.controller.empty()) << "no controller line when it is the owner";
    ASSERT_NE(fact(v.economy, "Sviluppo"), nullptr);
    EXPECT_EQ(fact(v.economy, "Sviluppo")->value, std::to_string(g.state().provinces.at("venezia").development));
    ASSERT_NE(fact(v.economy, "Entrate del mese"), nullptr) << "sim::province_income";
    ASSERT_NE(fact(v.territory, "Attribuzione"), nullptr);
    // The scenario has no culture, religion or population per province: no invented value, the absence said once.
    EXPECT_EQ(fact(v.territory, "Cultura"), nullptr);
    EXPECT_EQ(fact(v.territory, "Popolazione"), nullptr);
    const game::ProvinceFact* none = fact(v.territory, "Cultura, religione, popolazione");
    ASSERT_NE(none, nullptr);
    EXPECT_TRUE(none->missing);
    // Without the environment loaded the geography says so, and nothing else is made up.
    ASSERT_NE(fact(v.geography, "Terreno"), nullptr);
    EXPECT_TRUE(fact(v.geography, "Terreno")->missing);
    EXPECT_EQ(fact(v.geography, "Altitudine"), nullptr);
    // A foreign province: not own, owner named.
    const game::ProvinceView m = game::province_view(ctx, index_of(w, "cremona"));
    EXPECT_EQ(m.owner, "MIL");
    EXPECT_FALSE(m.own);
    // Observer: nothing is own.
    game::ProvinceContext observer = ctx;
    observer.player.clear();
    EXPECT_FALSE(game::province_view(observer, venezia).own);
    // Out of range: not valid.
    EXPECT_FALSE(game::province_view(ctx, static_cast<std::uint32_t>(w.map.provinces.size())).valid);
}

TEST(ProvinceView, OccupationArmiesAndSieges) {
    const World& w = real_world();
    ASSERT_TRUE(w.military.has_value());
    sim::Simulation g = start_game("VEN", w);
    sim::GameState& s = g.state();
    const game::ProvinceContext ctx{w.map, &s.campaign, &s, &w.economy, &*w.military, nullptr, "VEN"};
    const std::uint32_t cremona = index_of(w, "cremona");
    EXPECT_EQ(fact(game::province_view(ctx, cremona).military, "Eserciti presenti")->value, "nessuno");
    sim::Army a;
    a.id = 7;
    a.owner = "VEN";
    a.province = "cremona";
    sim::Regiment reg;
    reg.id = 1;
    reg.type = "infantry";
    reg.men = reg.max_men = 1000;
    a.regiments.push_back(reg);
    s.armies[7] = a;
    s.occupations["cremona"] = sim::Occupation{"VEN", 12};
    game::ProvinceView v = game::province_view(ctx, cremona);
    EXPECT_NE(fact(v.military, "Eserciti presenti")->value.find("1 esercito"), std::string::npos);
    EXPECT_NE(fact(v.military, "Eserciti presenti")->note.find("Repubblica di Venezia"), std::string::npos);
    ASSERT_NE(fact(v.military, "Occupazione in corso"), nullptr);
    EXPECT_FALSE(v.occupied) << "an occupation under way is not one yet";
    // Occupied: the controller differs, the owner stays; the tooltip says it in words.
    s.occupations.erase("cremona");
    s.campaign.provinces.at("cremona").controller = "VEN";
    v = game::province_view(ctx, cremona);
    EXPECT_TRUE(v.occupied);
    EXPECT_EQ(v.owner, "MIL");
    EXPECT_EQ(v.controller, "VEN");
    EXPECT_NE(std::find(v.tooltip.begin(), v.tooltip.end(), "Occupata da Repubblica di Venezia"), v.tooltip.end());
    // A capital is a fortress: its garrison is said.
    const world::Nation* milan = s.campaign.nation("MIL");
    ASSERT_NE(milan, nullptr);
    EXPECT_NE(fact(game::province_view(ctx, index_of(w, milan->capital)).military, "Piazzaforte"), nullptr);
}

TEST(ProvinceView, NeighboursComeFromTheTopologyWithTheirHolders) {
    const World& w = real_world();
    sim::Simulation g = start_game("VEN", w);
    sim::GameState& s = g.state();
    const game::ProvinceContext ctx{w.map, &s.campaign, &s, &w.economy, nullptr, nullptr, "VEN"};
    const std::uint32_t venezia = index_of(w, "venezia");
    const game::ProvinceView v = game::province_view(ctx, venezia);
    ASSERT_EQ(v.neighbours.size(), w.map.provinces[venezia].neighbors.size()) << "the land adjacency of the map, all of it";
    ASSERT_FALSE(v.neighbours.empty());
    EXPECT_TRUE(std::is_sorted(v.neighbours.begin(), v.neighbours.end(), [](const auto& a, const auto& b) { return a.name < b.name; }));
    for (const game::ProvinceNeighbour& n : v.neighbours) {
        const auto& back = w.map.provinces[n.index].neighbors;
        EXPECT_NE(std::find(back.begin(), back.end(), venezia), back.end()) << n.name << ": adjacency is symmetric";
        const world::ProvinceState* st = s.campaign.state(w.map.provinces[n.index].id);
        EXPECT_EQ(n.owner, st ? st->owner : std::string());
    }
    EXPECT_FALSE(v.seas.empty()) << "Venice is on the Adriatic";
    // A neighbour occupied: said on its row.
    const std::uint32_t first = v.neighbours.front().index;
    s.campaign.provinces[w.map.provinces[first].id].controller = "HUN";
    const game::ProvinceView after = game::province_view(ctx, venezia);
    const auto it = std::find_if(after.neighbours.begin(), after.neighbours.end(), [&](const auto& n) { return n.index == first; });
    ASSERT_NE(it, after.neighbours.end());
    EXPECT_EQ(it->occupied, it->owner != "HUN");
    // Every province of the world: its neighbours are its own list, nothing more (no centroid guesses).
    std::size_t checked = 0;
    for (std::uint32_t i = 0; i < w.map.provinces.size(); i += 97) {
        const game::ProvinceView p = game::province_view(ctx, i);
        std::set<std::uint32_t> got;
        for (const auto& n : p.neighbours) got.insert(n.index);
        EXPECT_EQ(got, std::set<std::uint32_t>(w.map.provinces[i].neighbors.begin(), w.map.provinces[i].neighbors.end()));
        ++checked;
    }
    EXPECT_GT(checked, 25u);
}

TEST(ProvinceView, GeographyFromTheEnvironmentAndNoGameWithoutSimulation) {
    const World& w = real_world();
    if (!w.environment) GTEST_SKIP() << "data/geo/build/environment.aeenv not built";
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    ASSERT_TRUE(c.has_value());
    const game::ProvinceContext ctx{w.map, &*c, nullptr, nullptr, nullptr, &*w.environment, ""};
    const game::ProvinceView v = game::province_view(ctx, index_of(w, "venezia"));
    const game::ProvinceFact* terrain = fact(v.geography, "Terreno");
    ASSERT_NE(terrain, nullptr);
    EXPECT_FALSE(terrain->missing);
    EXPECT_NE(fact(v.geography, "Altitudine"), nullptr);
    // No game: the economy says so, no development is shown; no military section.
    ASSERT_EQ(v.economy.size(), 1u);
    EXPECT_TRUE(v.economy.front().missing);
    EXPECT_TRUE(v.military.empty());
    EXPECT_FALSE(v.tooltip.empty());
    EXPECT_EQ(v.tooltip.front(), v.name);
    EXPECT_LE(v.tooltip.size(), 7u) << "a short tooltip";
}
