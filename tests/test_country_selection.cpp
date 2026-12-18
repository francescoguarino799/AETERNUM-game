// Phase 4.7 (docs/reports/PHASE_4_7_COUNTRY_SELECTION_REPORT.md): the choice of the nation and the start of the
// campaign. game::classify_pick, game::TerritoryIndex, game::nation_card, game::CountrySelection, game::check_launch
// and the interaction helpers, over the real map and the real scenarios (world_1444, demo_1444, italia_1492). The
// synthetic campaigns built in memory here are TEST FIXTURES (tags AAA, BBB): structure only, never history.
// Tests 1-46 of the brief, by name (P47_NN_...). The screen itself is driven in the real game by
// artifacts/phase-4.7/scripts/s47_selection.txt. The benchmark (AETERNUM_P47_BENCH=<file.json>) is at the end.

#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <set>
#include <sstream>

#include <nlohmann/json.hpp>

#include "game/cartography.hpp"
#include "game/country_selection.hpp"
#include "game/map_query.hpp"
#include "game/political_map.hpp"
#include "map/camera.hpp"
#include "sim/engine.hpp"
#include "sim/invariants.hpp"
#include "sim/save.hpp"
#include "test_support.hpp"
#include "world/scenario.hpp"
#include "world/world_map_io.hpp"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#endif

using namespace aeternum;
namespace fs = std::filesystem;
using game::PickScope;

namespace {

const fs::path kRepo = test::source_dir();

struct World {
    sim::EngineRules rules;
    std::optional<world::WorldMap> map;
    std::shared_ptr<sim::MovementGraph> graph;
    std::vector<std::string> units;
    std::unique_ptr<game::MapQuery> query;
    game::ProvinceEdges edges;
};
World* world_or_null() {
    static const std::unique_ptr<World> w = []() -> std::unique_ptr<World> {
        if (!fs::exists(kRepo / "data/geo/build/world.aegeo")) return nullptr;
        auto x = std::make_unique<World>();
        x->rules = sim::load_engine_rules(kRepo);
        std::string error;
        x->map = world::read_world_map(kRepo / "data/geo/build/world.aegeo", error);
        if (!x->map || !x->rules.military || !x->rules.economy || !x->rules.diplomacy) return nullptr;
        x->graph = sim::build_engine_graph(*x->map, kRepo, x->rules);
        x->units = sim::unit_type_ids(x->rules);
        x->query = std::make_unique<game::MapQuery>(*x->map);
        x->edges = game::shared_province_edges(*x->map);
        return x->graph ? std::move(x) : nullptr;
    }();
    return w.get();
}
#define NEED_WORLD()                                                   \
    World* W = world_or_null();                                        \
    if (!W) GTEST_SKIP() << "world map not imported or rules missing"; \
    World& w = *W

// A scenario as the start screen holds it: loaded, validated, its catalogue and territory.
struct Screen {
    world::Scenario scenario;
    world::ScenarioReport report;
    game::NationCatalog catalog;
    game::TerritoryIndex territory;
    game::CountrySelection selection;
};
const Screen& screen(World& w, const std::string& id) {
    static std::map<std::string, std::unique_ptr<Screen>> cache;
    auto& slot = cache[id];
    if (!slot) {
        slot = std::make_unique<Screen>();
        auto s = world::load_scenario(kRepo, id, slot->report);
        EXPECT_TRUE(s.has_value()) << id;
        if (!s) return *slot;
        world::validate_scenario(*s, *w.map, slot->report, &w.units);
        slot->scenario = std::move(*s);
        slot->catalog = game::NationCatalog::build(slot->scenario.world);
        slot->territory = game::TerritoryIndex::build(slot->scenario.world, *w.map);
        slot->selection.scenario = {id, slot->scenario.manifest.start_date, slot->scenario.content_sha256, slot->scenario.manifest.data_version};
    }
    return *slot;
}

std::uint32_t index_of(const world::WorldMap& map, const std::string& id) {
    for (std::uint32_t i = 0; i < map.provinces.size(); ++i)
        if (map.provinces[i].id == id) return i;
    ADD_FAILURE() << "no province " << id;
    return 0;
}
game::CountryPick pick_at(World& w, const Screen& s, double lon, double lat) {
    return game::classify_pick(s.scenario.world, *w.map, s.catalog, w.query->pick(geo::LonLat{lon, lat}));
}
game::CountryPick pick_province(World& w, const Screen& s, const std::string& id) {
    const auto& p = w.map->provinces[index_of(*w.map, id)];
    return pick_at(w, s, p.label_point.lon, p.label_point.lat);
}
const game::CardFact* card_fact(const std::vector<game::CardBlock>& card, const std::string& block, const std::string& label) {
    for (const auto& b : card)
        if (b.title == block)
            for (const auto& f : b.facts)
                if (f.label == label) return &f;
    return nullptr;
}

// Test fixture: two states on real provinces of the map (structure, not history).
world::Campaign fixture(const std::map<std::string, std::string>& owners) {
    world::Campaign c;
    c.id = "fixture";
    c.start_date = "1500-01-01";
    world::Nation a, b;
    a.tag = "AAA";
    a.name = "Alfa";
    a.capital = "venezia";
    b.tag = "BBB";
    b.name = "Beta";
    c.nations = {a, b};
    for (const auto& [id, tag] : owners) c.provinces[id].owner = tag;
    return c;
}

std::unique_ptr<sim::Simulation> launch(World& w, const Screen& s, const std::string& player, std::uint64_t seed = 1492) {
    sim::Setup setup;
    setup.seed = seed;
    setup.player = player;
    std::string error;
    auto sim = sim::start_scenario(s.scenario, setup, w.rules, &*w.map, w.graph, error);
    EXPECT_TRUE(sim.has_value()) << error;
    return sim ? std::make_unique<sim::Simulation>(std::move(*sim)) : nullptr;
}

double working_set_mb() {
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS pmc{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof pmc)) return static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0);
#endif
    return 0.0;
}

}  // namespace

// --- the map ------------------------------------------------------------------------------------------------------

TEST(Selection47, P47_01_ClickOnAValidProvince) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    const game::CountryPick p = pick_province(w, s, "venezia");
    EXPECT_EQ(p.scope, PickScope::State);
    ASSERT_TRUE(p.province);
    EXPECT_EQ(w.map->provinces[*p.province].id, "venezia");
    EXPECT_TRUE(p.selectable);
    EXPECT_TRUE(p.message.empty());
}

TEST(Selection47, P47_02_TheOwnerIsTheScenarios) {
    NEED_WORLD();
    for (const char* id : {"italia_1492", "world_1444"}) {
        const Screen& s = screen(w, id);
        for (const char* prov : {"venezia", "milano", "napoli", "roma"}) {
            const game::CountryPick p = pick_province(w, s, prov);
            EXPECT_EQ(p.tag, s.scenario.world.state(prov)->owner) << id << " " << prov;
        }
    }
    EXPECT_EQ(pick_province(w, screen(w, "italia_1492"), "genova").tag, "GEN");
}

TEST(Selection47, P47_03_SelectingAStateChangesNothingElse) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    const world::Campaign before = s.scenario.world;
    game::CountrySelection sel = s.selection;
    EXPECT_TRUE(sel.highlight(s.catalog, pick_province(w, s, "firenze").tag));
    EXPECT_EQ(sel.highlighted, "FIR");
    EXPECT_TRUE(sel.confirmed.empty()) << "a click never confirms";
    EXPECT_EQ(s.scenario.world.provinces.size(), before.provinces.size());
    for (const auto& [id, p] : before.provinces) EXPECT_EQ(s.scenario.world.state(id)->owner, p.owner) << id;
}

TEST(Selection47, P47_04_EveryProvinceOfTheStateIsHighlighted) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    game::PoliticalMap political(*w.map, w.edges);
    political.rebuild(&s.scenario.world);
    for (const char* tag : {"VEN", "NAP", "STA", "GEN"}) {
        const game::Territory* t = s.territory.of(tag);
        ASSERT_TRUE(t) << tag;
        std::set<std::uint32_t> expected, highlighted;
        for (const std::uint32_t i : t->provinces) expected.insert(w.map->provinces[i].feature);
        for (const std::uint32_t f : political.features_of(tag)) highlighted.insert(f);
        EXPECT_EQ(highlighted, expected) << tag;
        std::size_t owned = 0;
        for (const auto& [id, p] : s.scenario.world.provinces) owned += p.owner == tag ? 1u : 0u;
        EXPECT_EQ(t->provinces.size(), owned) << tag;
        EXPECT_FALSE(political.outline_of(tag).empty()) << tag;
    }
}

TEST(Selection47, P47_05_ClickOnTheSea) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    const game::CountryPick p = pick_at(w, s, 15.20, 42.80);  // the Adriatic
    EXPECT_EQ(p.scope, PickScope::Water);
    EXPECT_TRUE(p.tag.empty());
    EXPECT_FALSE(p.selectable);
    game::CountrySelection sel = s.selection;
    sel.highlight(s.catalog, "VEN");
    EXPECT_FALSE(sel.highlight(s.catalog, p.tag)) << "nothing to highlight";
    EXPECT_EQ(sel.highlighted, "VEN");
}

TEST(Selection47, P47_06_ClickOutsideTheScenario) {
    NEED_WORLD();
    const game::CountryPick p = pick_at(w, screen(w, "italia_1492"), 11.40, 47.27);  // Tyrol
    EXPECT_EQ(p.scope, PickScope::OutsideScenario);
    EXPECT_TRUE(p.tag.empty());
    EXPECT_NE(p.message.find("fuori dallo scenario"), std::string::npos) << p.message;
    EXPECT_EQ(p.message.find("senza titolare"), std::string::npos) << "outside is not 'without holder'";
    EXPECT_EQ(pick_at(w, screen(w, "world_1444"), 11.40, 47.27).scope, PickScope::State) << "the whole world describes it";
}

TEST(Selection47, P47_07_ClickOnAProvinceWithoutHolder) {
    NEED_WORLD();
    const Screen& s = screen(w, "world_1444");
    std::string unowned;
    for (const auto& [id, p] : s.scenario.world.provinces)
        if (p.owner.empty()) {
            unowned = id;
            break;
        }
    ASSERT_FALSE(unowned.empty()) << "world_1444 documents provinces with no polity";
    const game::CountryPick p = pick_province(w, s, unowned);
    EXPECT_EQ(p.scope, PickScope::Unowned) << unowned;
    EXPECT_TRUE(p.tag.empty());
    EXPECT_FALSE(p.message.empty());
}

TEST(Selection47, P47_08_StateThatCannotStart) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    game::CountrySelection sel = s.selection;
    EXPECT_TRUE(sel.highlight(s.catalog, "SAL")) << "a landless state has its card";
    const game::StartCheck c = sel.confirm(s.catalog);
    EXPECT_FALSE(c.ok);
    EXPECT_NE(c.reason.find("nessuna provincia"), std::string::npos) << c.reason;
    EXPECT_TRUE(sel.confirmed.empty());
    EXPECT_FALSE(sel.highlight(s.catalog, "ZZZ")) << "a tag that is not in the scenario";
    EXPECT_EQ(sel.highlighted, "SAL");
}

TEST(Selection47, P47_09_StateOfOneProvince) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    for (const char* tag : {"URB", "SAN", "MAN"}) {
        const game::Territory* t = s.territory.of(tag);
        ASSERT_TRUE(t) << tag;
        EXPECT_EQ(t->provinces.size(), 1u) << tag;
        EXPECT_EQ(t->parts, 1u) << tag;
        game::PoliticalMap political(*w.map, w.edges);
        political.rebuild(&s.scenario.world);
        EXPECT_EQ(political.features_of(tag).size(), 1u) << tag;
        EXPECT_FALSE(political.outline_of(tag).empty()) << tag << ": a single province still has its boundary";
    }
}

TEST(Selection47, P47_10_StateInSeparatePieces) {
    NEED_WORLD();
    // Fixture: Alfa holds Venice and Milan, Beta the provinces between: two pieces, both highlighted.
    const world::Campaign c = fixture({{"venezia", "AAA"}, {"milano", "AAA"}, {"padova", "BBB"}});
    const game::TerritoryIndex t = game::TerritoryIndex::build(c, *w.map);
    ASSERT_TRUE(t.of("AAA"));
    EXPECT_EQ(t.of("AAA")->provinces.size(), 2u);
    EXPECT_EQ(t.of("AAA")->parts, 2u);
    EXPECT_EQ(t.of("AAA")->largest_part, 1u);
    // An enclave: an inland province all of whose neighbours Beta holds.
    const std::uint32_t mantova = index_of(*w.map, "mantova");
    ASSERT_TRUE(w.map->provinces[mantova].sea_zones.empty());
    std::map<std::string, std::string> owners{{"mantova", "AAA"}};
    for (const std::uint32_t n : w.map->provinces[mantova].neighbors) owners[w.map->provinces[n].id] = "BBB";
    const game::TerritoryIndex e = game::TerritoryIndex::build(fixture(owners), *w.map);
    EXPECT_EQ(e.of("AAA")->enclaves, 1u);
    // In the real scenarios: a state in several pieces exists, and all its provinces are counted.
    const Screen& world = screen(w, "world_1444");
    std::size_t split = 0;
    for (const auto& n : world.scenario.world.nations)
        if (const game::Territory* x = world.territory.of(n.tag); x && x->parts > 1) {
            ++split;
            EXPECT_LE(x->largest_part, x->provinces.size());
        }
    EXPECT_GT(split, 0u);
}

// --- the list -----------------------------------------------------------------------------------------------------

TEST(Selection47, P47_11_Search) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    game::StartFilter f;
    f.query = "venez";
    const auto rows = s.catalog.filter(f);
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(s.catalog.entries()[rows[0]].tag, "VEN");
    f.query = "PALERMO";  // the capital, case ignored
    ASSERT_EQ(s.catalog.filter(f).size(), 1u);
    EXPECT_EQ(s.catalog.entries()[s.catalog.filter(f)[0]].tag, "SIC");
    f.query = "Borgogna";
    EXPECT_TRUE(s.catalog.filter(f).empty());
}

TEST(Selection47, P47_12_Order) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    game::StartFilter f;
    const auto by_name = s.catalog.filter(f);
    for (std::size_t i = 1; i < by_name.size(); ++i)
        EXPECT_LE(game::fold_for_search(s.catalog.entries()[by_name[i - 1]].name), game::fold_for_search(s.catalog.entries()[by_name[i]].name));
    f.sort = game::StartFilter::Sort::Territory;
    const auto by_land = s.catalog.filter(f);
    ASSERT_EQ(by_land.size(), by_name.size());
    EXPECT_EQ(s.catalog.entries()[by_land.front()].tag, "NAP") << "the largest: 9 provinces";
    for (std::size_t i = 1; i < by_land.size(); ++i)
        EXPECT_GE(s.catalog.entries()[by_land[i - 1]].provinces, s.catalog.entries()[by_land[i]].provinces);
}

TEST(Selection47, P47_13_ChoiceFromTheList) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    game::StartFilter f;
    f.query = "Milano";
    const auto rows = s.catalog.filter(f);
    ASSERT_FALSE(rows.empty());
    game::CountrySelection sel = s.selection;
    EXPECT_TRUE(sel.highlight(s.catalog, s.catalog.entries()[rows.front()].tag));
    EXPECT_EQ(sel.highlighted, "MIL");
    EXPECT_TRUE(s.territory.of("MIL")->capital) << "the card and the camera follow its capital";
}

TEST(Selection47, P47_14_ListAndMapShareTheChoice) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    game::CountrySelection from_map = s.selection, from_list = s.selection;
    from_map.highlight(s.catalog, pick_province(w, s, "napoli").tag);
    const auto rows = s.catalog.filter({});
    std::size_t row = rows.size();
    for (std::size_t i = 0; i < rows.size(); ++i)
        if (s.catalog.entries()[rows[i]].tag == from_map.highlighted) row = i;
    ASSERT_LT(row, rows.size()) << "the state picked on the map is a row of the list";
    from_list.highlight(s.catalog, s.catalog.entries()[rows[row]].tag);
    EXPECT_EQ(from_list.highlighted, from_map.highlighted);
    // and from the list to the map: the row's state owns the province clicked
    EXPECT_EQ(pick_province(w, s, "napoli").tag, from_list.highlighted);
}

TEST(Selection47, P47_15_StatesThatCannotStartInTheList) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    game::StartFilter f;
    f.territory = game::StartFilter::Territory::WithTerritory;
    std::set<std::string> listed;
    for (const std::size_t i : s.catalog.filter(f)) listed.insert(s.catalog.entries()[i].tag);
    EXPECT_EQ(listed.size(), 17u);
    EXPECT_FALSE(listed.contains("SAL"));
    EXPECT_FALSE(listed.contains("BOL"));
    EXPECT_FALSE(s.catalog.find("BOL")->playable);
    EXPECT_FALSE(s.catalog.find("BOL")->blocked_reason.empty());
}

// --- the card -----------------------------------------------------------------------------------------------------

TEST(Selection47, P47_16_PoliticalFacts) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    const auto card = game::nation_card(s.scenario, *w.map, s.territory, *s.catalog.find("VEN"));
    ASSERT_TRUE(card_fact(card, "Politica", "Sovrano"));
    EXPECT_EQ(card_fact(card, "Politica", "Sovrano")->value, "Agostino Barbarigo, doge");
    EXPECT_EQ(card_fact(card, "Politica", "Capitale")->value, "Venezia");
    EXPECT_EQ(card_fact(card, "Politica", "Nome")->value, s.scenario.world.nation("VEN")->name);
    EXPECT_FALSE(card_fact(card, "Politica", "Governo")->missing);
    const auto fir = game::nation_card(s.scenario, *w.map, s.territory, *s.catalog.find("FIR"));
    EXPECT_NE(card_fact(fir, "Politica", "Sovrano")->value.find("(di fatto)"), std::string::npos) << "Lorenzo de' Medici";
    EXPECT_EQ(card_fact(fir, "Politica", "Ideologia"), nullptr) << "no ideology in the data: not shown";
}

TEST(Selection47, P47_17_TerritorialFacts) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    const auto card = game::nation_card(s.scenario, *w.map, s.territory, *s.catalog.find("NAP"));
    EXPECT_EQ(card_fact(card, "Territorio", "Province")->value, "9");
    ASSERT_TRUE(card_fact(card, "Territorio", "Territori principali"));
    EXPECT_FALSE(card_fact(card, "Territorio", "Territori principali")->value.empty());
    EXPECT_TRUE(card_fact(card, "Territorio", "Distribuzione"));
    EXPECT_NE(card_fact(card, "Territorio", "Superficie sulla mappa")->value.find("km²"), std::string::npos);
}

TEST(Selection47, P47_18_MilitaryFacts) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    const auto card = game::nation_card(s.scenario, *w.map, s.territory, *s.catalog.find("VEN"));
    EXPECT_TRUE(card_fact(card, "Forze armate", "Eserciti")->missing) << "the scenario gives none: the rules raise them";
    EXPECT_NE(card_fact(card, "Forze armate", "Eserciti")->value.find("regole"), std::string::npos);
    EXPECT_EQ(card_fact(card, "Forze armate", "Guerre")->value, "nessuna nello scenario");
    // A scenario with its own armies (fixture): counted from it.
    world::Scenario with = s.scenario;
    with.armies = {{"VEN", "venezia", {{"infantry", 3}}}, {"VEN", "padova", {{"infantry", 1}, {"cavalry", 1}}}, {"MIL", "milano", {{"infantry", 2}}}};
    const auto card2 = game::nation_card(with, *w.map, s.territory, *s.catalog.find("VEN"));
    EXPECT_EQ(card_fact(card2, "Forze armate", "Eserciti")->value, "2 (5 reggimenti), dallo scenario");
}

TEST(Selection47, P47_19_EconomicFacts) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    const auto card = game::nation_card(s.scenario, *w.map, s.territory, *s.catalog.find("VEN"));
    EXPECT_TRUE(card_fact(card, "Economia", "Tesoro")->missing);
    EXPECT_EQ(card_fact(card, "Economia", "Tesoro")->value.find('0'), std::string::npos) << "not given is not zero";
    world::Scenario with = s.scenario;
    with.treasuries["VEN"] = 125000;
    const auto card2 = game::nation_card(with, *w.map, s.territory, *s.catalog.find("VEN"));
    EXPECT_FALSE(card_fact(card2, "Economia", "Tesoro")->missing);
    EXPECT_EQ(card_fact(card2, "Economia", "Tesoro")->value.substr(0, 7), "125.000");
}

TEST(Selection47, P47_20_MissingDataAreNotInvented) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    for (const char* tag : {"GEN", "LUC", "SIE", "SAN"}) {
        const auto card = game::nation_card(s.scenario, *w.map, s.territory, *s.catalog.find(tag));
        const game::CardFact* head = card_fact(card, "Politica", "Sovrano");
        ASSERT_TRUE(head) << tag;
        EXPECT_TRUE(head->missing) << tag << ": no ruler invented";
    }
    const auto card = game::nation_card(s.scenario, *w.map, s.territory, *s.catalog.find("VEN"));
    EXPECT_TRUE(card_fact(card, "Forze armate", "Flotte")->missing);
    EXPECT_EQ(card_fact(card, "Forze armate", "Flotte")->value, game::kNotAvailable);
}

TEST(Selection47, P47_21_DynastyNotAvailable) {
    NEED_WORLD();
    for (const char* id : {"italia_1492", "world_1444"}) {
        const Screen& s = screen(w, id);
        const auto card = game::nation_card(s.scenario, *w.map, s.territory, s.catalog.entries().front());
        ASSERT_TRUE(card_fact(card, "Politica", "Dinastia")) << id;
        EXPECT_TRUE(card_fact(card, "Politica", "Dinastia")->missing) << id;
        EXPECT_NE(card_fact(card, "Politica", "Dinastia")->value.find("Non disponibile"), std::string::npos);
    }
}

TEST(Selection47, P47_22_CapitalNotAvailable) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    ASSERT_TRUE(s.scenario.world.nation("SAL")->capital_name.empty());
    const auto card = game::nation_card(s.scenario, *w.map, s.territory, *s.catalog.find("SAL"));
    EXPECT_EQ(card_fact(card, "Politica", "Capitale")->value, game::kNotAvailable);
    EXPECT_TRUE(card_fact(card, "Politica", "Capitale")->missing);
    EXPECT_EQ(card_fact(card, "Territorio", "Province")->value, "0");
}

// --- scenarios ----------------------------------------------------------------------------------------------------

TEST(Selection47, P47_23_World1444) {
    NEED_WORLD();
    const Screen& s = screen(w, "world_1444");
    EXPECT_FALSE(s.territory.regional());
    EXPECT_EQ(s.territory.defined(), 2934u);
    game::CountrySelection sel = s.selection;
    ASSERT_TRUE(sel.highlight(s.catalog, pick_province(w, s, "venezia").tag));
    ASSERT_TRUE(sel.confirm(s.catalog).ok);
    EXPECT_TRUE(game::check_launch(sel, &s.scenario, s.report).ok);
}

TEST(Selection47, P47_24_Italia1492) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    EXPECT_EQ(s.catalog.entries().size(), 19u);
    EXPECT_EQ(s.catalog.playable_count(), 17u) << "Saluzzo and Bologna have no province of their own";
    game::CountrySelection sel = s.selection;
    ASSERT_TRUE(sel.highlight(s.catalog, "VEN"));
    ASSERT_TRUE(sel.confirm(s.catalog).ok);
    EXPECT_TRUE(game::check_launch(sel, &s.scenario, s.report).ok);
}

TEST(Selection47, P47_25_DemoScenario) {
    NEED_WORLD();
    const Screen& s = screen(w, "demo_1444");
    EXPECT_EQ(s.scenario.manifest.kind, "demo") << "the screen opens it, the catalog says it is a demo (phase 4.6)";
    EXPECT_TRUE(s.territory.regional());
    game::CountrySelection sel = s.selection;
    const std::string tag = s.catalog.entries()[s.catalog.filter({}).front()].tag;
    sel.highlight(s.catalog, tag);
    if (s.catalog.find(tag)->playable) {
        ASSERT_TRUE(sel.confirm(s.catalog).ok);
        EXPECT_TRUE(game::check_launch(sel, &s.scenario, s.report).ok);
    }
}

TEST(Selection47, P47_26_ProvincesOutsideARegionalScenario) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    EXPECT_TRUE(s.territory.regional());
    EXPECT_EQ(s.territory.defined(), 50u);
    EXPECT_EQ(s.territory.defined() + s.territory.outside(), w.map->provinces.size());
    const auto colours = game::political_colors(*w.map, &s.scenario.world);
    std::size_t grey = 0;
    for (const auto& p : w.map->provinces) {
        const bool inside = s.scenario.world.state(p.id) != nullptr;
        if (!inside) ++grey;
        EXPECT_EQ(colours[p.feature] == game::kOutsideScenario, !inside) << p.id;
    }
    EXPECT_EQ(grey, s.territory.outside());
    // No state for the outside: every highlighted province is one of the 50.
    for (const auto& n : s.scenario.world.nations)
        if (const game::Territory* t = s.territory.of(n.tag))
            for (const std::uint32_t i : t->provinces) EXPECT_TRUE(s.scenario.world.state(w.map->provinces[i].id)) << n.tag;
    // The view frames the 50 provinces inside the part of the window no panel covers.
    std::vector<geo::Vec2> points;
    for (const auto& p : w.map->provinces)
        if (s.scenario.world.state(p.id)) points.push_back({p.label_point.lon, p.label_point.lat});
    const auto fit = game::fit_view(points, 1920, 1080, {420, 52, 1470, 900}, 1.0, 400.0);
    ASSERT_TRUE(fit);
    map::Camera cam(360.0, -90.0, 90.0);
    cam.set_viewport(1920, 1080);
    cam.set_pixels_per_unit(fit->pixels_per_unit);
    cam.set_center({fit->center_x, fit->center_y});
    for (const geo::Vec2& p : points) {
        const geo::Vec2 q = cam.world_to_screen(p);
        EXPECT_GE(q.x, 420.0);
        EXPECT_LE(q.x, 1470.0);
        EXPECT_GE(q.y, 52.0);
        EXPECT_LE(q.y, 900.0);
    }
}

TEST(Selection47, P47_27_ChangedFingerprint) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    game::CountrySelection sel = s.selection;
    sel.highlight(s.catalog, "VEN");
    ASSERT_TRUE(sel.confirm(s.catalog).ok);
    world::Scenario changed = s.scenario;
    changed.content_sha256 = std::string(64, '0');
    const game::StartCheck c = game::check_launch(sel, &changed, s.report);
    EXPECT_FALSE(c.ok);
    EXPECT_NE(c.reason.find("cambiati"), std::string::npos) << c.reason;
}

TEST(Selection47, P47_28_UnsupportedVersion) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    game::CountrySelection sel = s.selection;
    sel.highlight(s.catalog, "VEN");
    ASSERT_TRUE(sel.confirm(s.catalog).ok);
    world::Scenario newer = s.scenario;
    newer.manifest.data_version = s.scenario.manifest.data_version + 1;
    EXPECT_FALSE(game::check_launch(sel, &newer, s.report).ok) << "another version of the data";
    // Another schema: the loader refuses it, and so does the launch.
    const fs::path root = test::temp_dir("selection4_7_schema");
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root / "data/campaigns/italia_1492");
    nlohmann::json m = nlohmann::json::parse(std::ifstream(kRepo / "data/campaigns/italia_1492/scenario.json"));
    m["schema"] = 2;
    std::ofstream(root / "data/campaigns/italia_1492/scenario.json") << m.dump();
    world::ScenarioReport report;
    const auto fresh = world::load_scenario(root, "italia_1492", report);
    EXPECT_FALSE(fresh.has_value());
    const game::StartCheck c = game::check_launch(sel, fresh ? &*fresh : nullptr, report);
    EXPECT_FALSE(c.ok);
    EXPECT_NE(c.reason.find("non è più caricabile"), std::string::npos) << c.reason;
}

TEST(Selection47, P47_29_ScenarioNotLoadable) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    game::CountrySelection sel = s.selection;
    sel.highlight(s.catalog, "VEN");
    ASSERT_TRUE(sel.confirm(s.catalog).ok);
    world::ScenarioReport broken;
    broken.error("scenario.module_unreadable", "campaign.json: non leggibile");
    const game::StartCheck c = game::check_launch(sel, nullptr, broken);
    EXPECT_FALSE(c.ok);
    EXPECT_NE(c.reason.find("non leggibile"), std::string::npos) << c.reason;
    EXPECT_FALSE(game::check_launch(sel, &s.scenario, broken).ok) << "a report with an error blocks even with data";
}

// --- the start ----------------------------------------------------------------------------------------------------

TEST(Selection47, P47_30_ConfirmationIsExplicit) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    game::CountrySelection sel = s.selection;
    EXPECT_FALSE(sel.confirm(s.catalog).ok) << "nothing highlighted";
    sel.highlight(s.catalog, "MIL");
    EXPECT_TRUE(sel.confirmed.empty());
    EXPECT_FALSE(game::check_launch(sel, &s.scenario, s.report).ok) << "highlighted is not confirmed";
    ASSERT_TRUE(sel.confirm(s.catalog).ok);
    EXPECT_EQ(sel.confirmed, "MIL");
}

TEST(Selection47, P47_31_TheCampaignStarts) {
    NEED_WORLD();
    auto sim = launch(w, screen(w, "italia_1492"), "VEN");
    ASSERT_TRUE(sim);
    EXPECT_EQ(sim::format_iso(sim->state().date()), "1492-01-01");
    EXPECT_TRUE(sim::check_invariants(sim->state(), 5).empty());
}

TEST(Selection47, P47_32_ThePlayerLeadsTheConfirmedState) {
    NEED_WORLD();
    for (const char* tag : {"VEN", "SAN", "NAP"}) {
        auto sim = launch(w, screen(w, "italia_1492"), tag);
        ASSERT_TRUE(sim);
        EXPECT_EQ(sim->state().player, tag);
        EXPECT_TRUE(sim->state().countries.contains(tag));
    }
}

TEST(Selection47, P47_33_TheOtherStatesStayWithTheAI) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    auto played = launch(w, s, "VEN"), observed = launch(w, s, "");
    ASSERT_TRUE(played && observed);
    std::size_t others = 0;
    for (const auto& [tag, c] : played->state().countries) others += tag != played->state().player ? 1u : 0u;
    EXPECT_EQ(others, played->state().countries.size() - 1);
    played->run(120);
    observed->run(120);
    // The same scenario, seed and days: Venice decided by the AI in one game, by nobody in the other.
    EXPECT_NE(played->checksum(), observed->checksum());
    EXPECT_TRUE(sim::check_invariants(played->state(), 5).empty());
}

TEST(Selection47, P47_34_StartError) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    game::CountrySelection sel = s.selection;
    sel.highlight(s.catalog, "VEN");
    ASSERT_TRUE(sel.confirm(s.catalog).ok);
    world::Scenario without = s.scenario;  // the confirmed state gone from the data (a fixture change in memory)
    std::erase_if(without.world.nations, [](const world::Nation& n) { return n.tag == "VEN"; });
    const game::StartCheck c = game::check_launch(sel, &without, s.report);
    EXPECT_FALSE(c.ok);
    EXPECT_NE(c.reason.find("VEN"), std::string::npos) << c.reason;
}

TEST(Selection47, P47_35_TheGameInProgressIsKept) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    auto current = launch(w, s, "MIL");
    ASSERT_TRUE(current);
    current->run(10);
    const auto before = current->checksum();
    // A launch that fails its check never builds a candidate, as the game does (load_campaign_data).
    game::CountrySelection sel = s.selection;
    sel.highlight(s.catalog, "VEN");
    ASSERT_TRUE(sel.confirm(s.catalog).ok);
    world::Scenario changed = s.scenario;
    changed.content_sha256 = "changed";
    std::unique_ptr<sim::Simulation> candidate;
    if (game::check_launch(sel, &changed, s.report).ok) candidate = launch(w, s, sel.confirmed);
    EXPECT_FALSE(candidate);
    EXPECT_EQ(current->checksum(), before);
    EXPECT_EQ(current->state().player, "MIL");
}

namespace {
struct Saved {
    std::unique_ptr<sim::Simulation> sim;
    fs::path file;
};
Saved play_and_save(World& w) {
    Saved out;
    const Screen& s = screen(w, "italia_1492");
    out.sim = launch(w, s, "VEN");
    if (!out.sim) return out;
    out.sim->run(30);
    const fs::path dir = test::temp_dir("selection4_7_save");
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    out.file = dir / "venezia.json";
    sim::SaveMeta meta;
    meta.scenario_sha256 = s.scenario.campaign_sha256;
    std::string error;
    EXPECT_TRUE(sim::write_save(*out.sim, meta, out.file, error)) << error;
    return out;
}
}  // namespace

TEST(Selection47, P47_36_SavingTheCampaign) {
    NEED_WORLD();
    const Saved saved = play_and_save(w);
    ASSERT_TRUE(saved.sim);
    const auto root = nlohmann::json::parse(std::ifstream(saved.file));
    EXPECT_EQ(root["meta"]["format"].get<int>(), 36);
    EXPECT_EQ(root["meta"]["player"].get<std::string>(), "VEN");
    EXPECT_EQ(root["meta"]["scenario"].get<std::string>(), "italia_1492");
}

TEST(Selection47, P47_37_LoadingIt) {
    NEED_WORLD();
    const Saved saved = play_and_save(w);
    ASSERT_TRUE(saved.sim);
    std::string error;
    std::vector<std::string> warnings;
    auto loaded = sim::load_save(saved.file, kRepo, error, warnings);
    ASSERT_TRUE(loaded) << error;
    ASSERT_TRUE(sim::complete_load(*loaded, w.rules, &*w.map, w.graph, error)) << error;
    EXPECT_EQ(loaded->state().player, "VEN");
    EXPECT_EQ(loaded->checksum(), saved.sim->checksum());
}

TEST(Selection47, P47_38_TheGameGoesOn) {
    NEED_WORLD();
    Saved saved = play_and_save(w);
    ASSERT_TRUE(saved.sim);
    std::string error;
    std::vector<std::string> warnings;
    auto loaded = sim::load_save(saved.file, kRepo, error, warnings);
    ASSERT_TRUE(loaded && sim::complete_load(*loaded, w.rules, &*w.map, w.graph, error)) << error;
    loaded->run(30);
    saved.sim->run(30);
    EXPECT_EQ(loaded->checksum(), saved.sim->checksum()) << "30 more days after loading, as without the save";
    EXPECT_EQ(sim::format_iso(loaded->state().date()), "1492-03-01") << "1492 is a leap year";
    EXPECT_TRUE(sim::check_invariants(loaded->state(), 5).empty());
}

// --- interaction --------------------------------------------------------------------------------------------------

TEST(Selection47, P47_39_Pan) {
    map::Camera cam(360.0, -90.0, 90.0);
    cam.set_viewport(1920, 1080);
    cam.set_pixels_per_unit(20.0);
    cam.set_center({12.0, 42.0});
    cam.pan_pixels(200.0, -100.0);
    EXPECT_NEAR(cam.center().x, 12.0 - 10.0, 1e-9);
    EXPECT_NEAR(cam.center().y, 42.0 - 5.0, 1e-9);
    cam.pan_pixels(0.0, -1e7);  // far past the edge: the view stays on the map
    EXPECT_LE(cam.top(), 90.0 + 1e-9);
}

TEST(Selection47, P47_40_Zoom) {
    map::Camera cam(360.0, -90.0, 90.0);
    cam.set_viewport(1920, 1080);
    cam.set_pixels_per_unit(20.0);
    cam.zoom_at({960.0, 540.0}, 1.2);
    EXPECT_NEAR(cam.pixels_per_unit(), 24.0, 1e-9);
    for (int i = 0; i < 200; ++i) cam.zoom_at({960.0, 540.0}, 1.2);
    EXPECT_DOUBLE_EQ(cam.pixels_per_unit(), cam.max_pixels_per_unit());
    for (int i = 0; i < 400; ++i) cam.zoom_at({960.0, 540.0}, 1.0 / 1.2);
    EXPECT_DOUBLE_EQ(cam.pixels_per_unit(), cam.min_pixels_per_unit());
}

TEST(Selection47, P47_41_ZoomKeepsThePointUnderTheCursor) {
    map::Camera cam(360.0, -90.0, 90.0);
    cam.set_viewport(1920, 1080);
    cam.set_pixels_per_unit(20.0);
    cam.set_center({12.0, 42.0});
    const geo::Vec2 cursor{1400.0, 300.0};
    const geo::Vec2 before = cam.screen_to_world(cursor);
    cam.zoom_at(cursor, 1.44);
    const geo::Vec2 after = cam.screen_to_world(cursor);
    EXPECT_NEAR(after.x, before.x, 1e-9);
    EXPECT_NEAR(after.y, before.y, 1e-9);
}

TEST(Selection47, P47_42_AClickWhileTheMapMoves) {
    game::ClickGesture g;
    g.press(100, 100);
    EXPECT_FALSE(g.move(102, 101)) << "a tremor is still a click";
    EXPECT_TRUE(g.release());
    g.press(100, 100);
    EXPECT_FALSE(g.move(103, 100));
    EXPECT_TRUE(g.move(140, 120)) << "a drag";
    EXPECT_TRUE(g.move(100, 100)) << "back to the start: still a drag";
    EXPECT_FALSE(g.release()) << "the release after a drag selects nothing";
    EXPECT_FALSE(g.release()) << "no press, no click";
}

TEST(Selection47, P47_43_Keyboard) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    const auto rows = s.catalog.filter({});
    const auto tag = [&](std::size_t i) { return s.catalog.entries()[rows[i]].tag; };
    EXPECT_EQ(game::step_nation(s.catalog, rows, "", 1), tag(0));
    EXPECT_EQ(game::step_nation(s.catalog, rows, "", -1), tag(rows.size() - 1));
    EXPECT_EQ(game::step_nation(s.catalog, rows, tag(0), 1), tag(1));
    EXPECT_EQ(game::step_nation(s.catalog, rows, tag(1), -1), tag(0));
    EXPECT_EQ(game::step_nation(s.catalog, rows, tag(0), -1), tag(0)) << "the first row stays";
    EXPECT_EQ(game::step_nation(s.catalog, rows, tag(rows.size() - 1), 1), tag(rows.size() - 1));
    EXPECT_EQ(game::step_nation(s.catalog, {}, "VEN", 1), "VEN");
}

TEST(Selection47, P47_44_Escape) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    game::CountrySelection sel = s.selection;
    sel.highlight(s.catalog, "VEN");
    EXPECT_EQ(game::on_escape(sel), game::EscapeAction::ClearHighlight);
    sel.clear();
    EXPECT_TRUE(sel.highlighted.empty() && sel.confirmed.empty());
    EXPECT_EQ(sel.scenario.id, "italia_1492") << "the scenario chosen stays";
    EXPECT_EQ(game::on_escape(sel), game::EscapeAction::Leave);
}

TEST(Selection47, P47_45_ChangingState) {
    NEED_WORLD();
    const Screen& s = screen(w, "italia_1492");
    game::CountrySelection sel = s.selection;
    sel.highlight(s.catalog, "VEN");
    ASSERT_TRUE(sel.confirm(s.catalog).ok);
    EXPECT_TRUE(sel.highlight(s.catalog, "FIR"));
    EXPECT_EQ(sel.highlighted, "FIR");
    EXPECT_TRUE(sel.confirmed.empty()) << "a new highlight withdraws the confirmation";
    EXPECT_TRUE(sel.highlight(s.catalog, "FIR"));
    ASSERT_TRUE(sel.confirm(s.catalog).ok);
    EXPECT_TRUE(sel.highlight(s.catalog, "FIR")) << "the same state again";
    EXPECT_EQ(sel.confirmed, "FIR") << "keeps the confirmation";
}

TEST(Selection47, P47_46_BackToTheCatalog) {
    NEED_WORLD();
    // Leaving the screen clears the choice of the state (Application::close_start_screen); the catalog's choice of the
    // scenario (phase 4.6) is what the screen reopens with.
    const Screen& s = screen(w, "italia_1492");
    game::CountrySelection sel = s.selection;
    sel.highlight(s.catalog, "VEN");
    ASSERT_TRUE(sel.confirm(s.catalog).ok);
    const world::ScenarioSelection scenario = sel.scenario;
    sel.clear();
    EXPECT_EQ(game::on_escape(sel), game::EscapeAction::Leave);
    EXPECT_TRUE(sel.confirmed.empty());
    game::CountrySelection reopened;
    reopened.scenario = scenario;
    EXPECT_FALSE(game::check_launch(reopened, &s.scenario, s.report).ok) << "nothing is carried: a new choice is needed";
}

// --- benchmark ----------------------------------------------------------------------------------------------------

TEST(Selection47, Benchmark) {
    const char* out_file = std::getenv("AETERNUM_P47_BENCH");
    if (!out_file) GTEST_SKIP() << "AETERNUM_P47_BENCH not set";
    NEED_WORLD();
    using clock = std::chrono::steady_clock;
    const auto us = [](clock::time_point a, clock::time_point b) { return std::chrono::duration<double, std::micro>(b - a).count(); };
    const auto stats = [](std::vector<double> v) {
        std::vector<double> sorted = v;
        std::sort(sorted.begin(), sorted.end());
        return nlohmann::json{{"median", sorted[sorted.size() / 2]}, {"min", sorted.front()}, {"max", sorted.back()}, {"runs", v}};
    };
    nlohmann::json result = nlohmann::json::object();
    for (const char* id : {"world_1444", "italia_1492"}) {
        std::map<std::string, std::vector<double>> t;
        std::vector<double> mem;
        for (int run = 0; run < 5; ++run) {
            const double m0 = working_set_mb();
            // Opening the screen: the scenario loaded and validated, its catalogue and territory index.
            const auto t0 = clock::now();
            world::ScenarioReport report;
            auto sc = world::load_scenario(kRepo, id, report);
            ASSERT_TRUE(sc);
            world::validate_scenario(*sc, *w.map, report, &w.units);
            const game::NationCatalog catalog = game::NationCatalog::build(sc->world);
            const game::TerritoryIndex territory = game::TerritoryIndex::build(sc->world, *w.map);
            game::PoliticalMap political(*w.map, w.edges);
            political.rebuild(&sc->world);
            const auto t1 = clock::now();
            mem.push_back(working_set_mb() - m0);
            // A click: the point picked and classified.
            const geo::LonLat venice = w.map->provinces[index_of(*w.map, "venezia")].label_point;
            const auto t2 = clock::now();
            const game::CountryPick pick = game::classify_pick(sc->world, *w.map, catalog, w.query->pick(venice));
            const auto t3 = clock::now();
            // The highlight: the features and the boundary of the state (what update_state_highlight uploads).
            const auto features = political.features_of(pick.tag);
            const auto outline = political.outline_of(pick.tag);
            const auto t4 = clock::now();
            // The card.
            const auto card = game::nation_card(*sc, *w.map, territory, *catalog.find(pick.tag));
            const auto t5 = clock::now();
            // A search in the list.
            game::StartFilter f;
            f.query = "rep";
            const auto rows = catalog.filter(f);
            const auto t6 = clock::now();
            // A change of state: highlight, features, boundary, card.
            game::CountrySelection sel;
            sel.highlight(catalog, "STA");
            const auto f2 = political.features_of("STA");
            const auto o2 = political.outline_of("STA");
            const auto card2 = game::nation_card(*sc, *w.map, territory, *catalog.find("STA"));
            const auto t7 = clock::now();
            // The start of the campaign with the player.
            sim::Setup setup;
            setup.player = pick.tag;
            std::string error;
            auto sim = sim::start_scenario(*sc, setup, w.rules, &*w.map, w.graph, error);
            const auto t8 = clock::now();
            ASSERT_TRUE(sim) << error;
            ASSERT_FALSE(features.empty() || outline.empty() || card.empty() || rows.empty() || f2.empty() || o2.empty() || card2.empty());
            t["open_screen_us"].push_back(us(t0, t1));
            t["click_pick_us"].push_back(us(t2, t3));
            t["highlight_us"].push_back(us(t3, t4));
            t["card_us"].push_back(us(t4, t5));
            t["search_us"].push_back(us(t5, t6));
            t["change_state_us"].push_back(us(t6, t7));
            t["start_campaign_us"].push_back(us(t7, t8));
        }
        nlohmann::json entry = nlohmann::json::object();
        for (auto& [k, v] : t) entry[k] = stats(v);
        entry["working_set_added_mb_open"] = stats(mem);
        result[id] = entry;
    }
    std::ofstream(out_file) << result.dump(2);
    std::cout << result.dump(2) << "\n";
}
