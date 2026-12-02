// Occupations when a war ends (P1.2.1, docs/military.md "Pace e occupazioni"): a peace gives back
// what its war took, also a third state's province taken from the enemy, and ends the occupations,
// sieges and liberations that no war justifies any more; ownership never changes, the controls of
// the data and of other wars stay. Saved and loaded, migrated from format 17.

#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>
#include <numbers>

#include <nlohmann/json.hpp>

#include "geo/geometry.hpp"
#include "sim/currency.hpp"
#include "sim/economy.hpp"
#include "sim/goods.hpp"
#include "sim/invariants.hpp"
#include "sim/merchants.hpp"
#include "sim/military.hpp"
#include "sim/policy.hpp"
#include "sim/save.hpp"
#include "sim/trade.hpp"
#include "test_support.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;

namespace {

const double kDegreeKm = geo::kEarthRadiusKm * std::numbers::pi / 180.0;

template <class T, class F>
T rules_of(const char* file, F load) {
    geo::IssueLog log;
    auto r = load(test::source_dir() / "data/rules" / file, log);
    EXPECT_TRUE(r.has_value()) << file;
    return r ? *r : T{};
}
sim::EconomyRules economy_rules() { return rules_of<sim::EconomyRules>("economy.json", sim::load_economy_rules); }
sim::MilitaryRules military_rules(const sim::EconomyRules& economy) {
    geo::IssueLog log;
    auto r = sim::load_military_rules(test::source_dir() / "data/rules/military.json", log, &economy);
    EXPECT_TRUE(r.has_value());
    return r ? *r : sim::MilitaryRules{};
}

// --- three states on a small map: AAA a b, CCC c m n (capital m), BBB d e (capital e) ------------
//   a - b - c - d - e
//           |  \
//           m   n        n: CCC's, held by BBB in the data (no war)
std::shared_ptr<sim::MovementGraph> graph() {
    return std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_parts(
        {"a", "b", "c", "d", "e", "m", "n"}, {{0, 0}, {0.5, 0}, {1.0, 0}, {1.5, 0}, {2.0, 0}, {1.0, 0.5}, {1.3, 0.5}},
        {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {2, 5}, {2, 6}}));
}
sim::Simulation three_states() {
    world::Campaign c;
    c.start_date = "1444-01-01";
    const auto nation = [](const char* tag, const char* name, const char* capital) {
        world::Nation n;
        n.tag = tag;
        n.name = name;
        n.capital = capital;
        return n;
    };
    c.nations = {nation("AAA", "Alfa", "a"), nation("BBB", "Beta", "e"), nation("CCC", "Gamma", "m")};
    for (const char* id : {"a", "b"}) c.provinces[id].owner = "AAA";
    for (const char* id : {"c", "m", "n"}) c.provinces[id].owner = "CCC";
    for (const char* id : {"d", "e"}) c.provinces[id].owner = "BBB";
    c.provinces["n"].controller = "BBB";
    sim::Setup setup;
    setup.scenario = "test";
    setup.player = "AAA";
    return sim::Simulation(std::move(c), setup);
}
struct World {
    sim::EconomyRules er = economy_rules();
    sim::MilitaryRules mr = [this] {
        auto r = military_rules(er);
        for (sim::UnitType& u : r.units) u.km_per_day = kDegreeKm;
        r.km_per_day = kDegreeKm;
        return r;
    }();
    std::shared_ptr<sim::MovementGraph> g = graph();
};
void install(sim::Simulation& s, const World& w) {
    sim::install_economy(s, w.er, nullptr);
    sim::install_military(s, w.mr, w.g);
    for (auto& [tag, c] : s.state().countries) c.treasury = 1000 * sim::kDucat;
}
int count(const sim::GameState& s, const std::string& kind) {
    return static_cast<int>(std::count_if(s.log.begin(), s.log.end(), [&](const sim::LogEntry& e) { return e.kind == kind; }));
}
const std::string& controller(const sim::GameState& s, const char* id) { return s.campaign.provinces.at(id).controller; }
// Occupies an open province with an army standing there long enough.
std::uint64_t occupy_open(sim::Simulation& s, const World& w, const char* tag, const char* id) {
    const std::uint64_t army = sim::place_army_for_tests(s.state(), w.mr, tag, id, {"infantry", "infantry"});
    s.advance(w.mr.occupation_days + 1);
    EXPECT_EQ(controller(s.state(), id), tag);
    return army;
}
// AAA takes c from CCC, then BBB takes it from AAA: CCC's province held by BBB, taken from AAA.
void third_state_province_taken_from_the_enemy(sim::Simulation& s, const World& w) {
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "CCC").ok);
    const std::uint64_t a = occupy_open(s, w, "AAA", "c");
    ASSERT_EQ(st.taken_from.at("c"), "CCC");
    ASSERT_TRUE(sim::declare_war(st, w.mr, "BBB", "AAA").ok);
    ASSERT_TRUE(sim::disband(st, a).ok);
    occupy_open(s, w, "BBB", "c");
    ASSERT_EQ(st.taken_from.at("c"), "AAA");
    ASSERT_EQ(st.campaign.provinces.at("c").owner, "CCC");
    ASSERT_TRUE(sim::check_invariants(st).empty());
}

}  // namespace

// Test A: CCC's province, taken by AAA, then by BBB from AAA; AAA and BBB make peace, CCC is not in
// their war. Before P1.2.1 BBB kept it for ever (CCC could not free it: no war); now it goes back
// to CCC, nobody gets its ownership, and nothing takes it again.
TEST(PeaceOccupations, AThirdStatesProvinceTakenFromTheEnemyGoesBackToItsOwner) {
    const World w;
    auto s = three_states();
    install(s, w);
    third_state_province_taken_from_the_enemy(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::make_peace(st, "AAA", "BBB").ok);
    EXPECT_TRUE(controller(st, "c").empty()) << "no control left without a war";
    EXPECT_FALSE(st.taken_from.count("c"));
    EXPECT_FALSE(st.occupations.count("c"));
    for (const auto& [id, owner] : std::map<std::string, std::string>{{"a", "AAA"}, {"b", "AAA"}, {"c", "CCC"}, {"m", "CCC"}, {"n", "CCC"}, {"d", "BBB"}, {"e", "BBB"}})
        EXPECT_EQ(st.campaign.provinces.at(id).owner, owner) << id << ": ownership never changes";
    EXPECT_TRUE(sim::check_invariants(st).empty());
    // BBB's army is still there, at peace with CCC: it takes nothing; AAA and CCC are still at war.
    s.advance(w.mr.occupation_days + 5);
    EXPECT_TRUE(controller(st, "c").empty());
    EXPECT_TRUE(sim::at_war(st, "AAA", "CCC"));
    EXPECT_TRUE(sim::check_invariants(st).empty());
}

// Variant: CCC is at war with BBB too (another war). The peace of AAA and BBB does not end BBB's
// control, which that war justifies; the peace of BBB and CCC does.
TEST(PeaceOccupations, AControlAnotherWarJustifiesStays) {
    const World w;
    auto s = three_states();
    install(s, w);
    third_state_province_taken_from_the_enemy(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "CCC", "BBB").ok);
    ASSERT_TRUE(sim::make_peace(st, "AAA", "BBB").ok);
    EXPECT_EQ(controller(st, "c"), "BBB");
    EXPECT_TRUE(sim::check_invariants(st).empty());
    s.advance(3);
    EXPECT_EQ(controller(st, "c"), "BBB");
    ASSERT_TRUE(sim::make_peace(st, "BBB", "CCC").ok);
    EXPECT_TRUE(controller(st, "c").empty());
    EXPECT_FALSE(st.taken_from.count("c"));
    EXPECT_TRUE(sim::check_invariants(st).empty());
}

// The controls of the data (n: CCC's, held by BBB with no war, from before the campaign) are not a
// war's: no peace of BBB ends them; a peace of others leaves every other control alone.
TEST(PeaceOccupations, ControlsOfTheDataAndOfOtherWarsStay) {
    const World w;
    auto s = three_states();
    install(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "CCC").ok);
    occupy_open(s, w, "AAA", "d");  // BBB's
    occupy_open(s, w, "AAA", "c");  // CCC's
    ASSERT_TRUE(sim::make_peace(st, "AAA", "BBB").ok);
    EXPECT_TRUE(controller(st, "d").empty()) << "between the two: back to its owner";
    EXPECT_EQ(controller(st, "c"), "AAA") << "the war of AAA and CCC goes on";
    EXPECT_EQ(controller(st, "n"), "BBB") << "the data's control is not a war's";
    EXPECT_FALSE(st.taken_from.count("n"));
    EXPECT_TRUE(sim::check_invariants(st).empty());
}

// Several provinces and a capital taken by the same war all go back at its peace.
TEST(PeaceOccupations, EveryProvinceOfTheWarGoesBack) {
    const World w;
    auto s = three_states();
    install(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    sim::place_army_for_tests(st, w.mr, "AAA", "e", {"infantry", "infantry", "infantry", "infantry"});
    occupy_open(s, w, "AAA", "d");
    for (int d = 0; d < 400 && controller(st, "e") != "AAA"; ++d) s.advance(1);
    ASSERT_EQ(controller(st, "e"), "AAA");
    ASSERT_TRUE(sim::make_peace(st, "BBB", "AAA").ok);
    EXPECT_TRUE(controller(st, "d").empty());
    EXPECT_TRUE(controller(st, "e").empty());
    EXPECT_TRUE(st.taken_from.empty());
    EXPECT_TRUE(st.occupations.empty());
    EXPECT_TRUE(sim::check_invariants(st).empty());
}

// Test B: a liberation going on (here of a captured capital, a siege until P1.2.4 and a plain
// liberation since, and of an open province) when the peace comes: it ends with the peace, the next day brings no second change
// of control and no lifted siege; a siege really interrupted is still announced.
TEST(PeaceOccupations, ALiberationGoingOnEndsWithThePeaceSilently) {
    const World w;
    auto s = three_states();
    install(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    const std::uint64_t besiegers = sim::place_army_for_tests(st, w.mr, "AAA", "e", {"infantry", "infantry", "infantry", "infantry"});
    const std::uint64_t occupiers = occupy_open(s, w, "AAA", "d");
    for (int d = 0; d < 400 && controller(st, "e") != "AAA"; ++d) s.advance(1);
    ASSERT_EQ(controller(st, "e"), "AAA");
    // AAA's armies go; BBB comes back to both.
    ASSERT_TRUE(sim::disband(st, besiegers).ok);
    ASSERT_TRUE(sim::disband(st, occupiers).ok);
    sim::place_army_for_tests(st, w.mr, "BBB", "e", {"infantry"});
    sim::place_army_for_tests(st, w.mr, "BBB", "d", {"infantry"});
    s.advance(2);
    ASSERT_TRUE(st.occupations.count("e"));
    ASSERT_EQ(st.occupations.at("e").tag, "BBB");
    ASSERT_TRUE(st.occupations.count("d"));
    ASSERT_EQ(st.occupations.at("d").tag, "BBB");
    const int lifted = count(st, "siege_lifted"), liberated = count(st, "liberated"), changes = static_cast<int>(st.province_history["e"].changes.size());
    ASSERT_TRUE(sim::make_peace(st, "AAA", "BBB").ok);
    EXPECT_TRUE(st.occupations.empty()) << "no liberation outlives the peace";
    EXPECT_TRUE(controller(st, "e").empty());
    EXPECT_TRUE(controller(st, "d").empty());
    EXPECT_TRUE(sim::check_invariants(st).empty());
    s.advance(3);
    EXPECT_EQ(count(st, "siege_lifted"), lifted) << "no lifted siege the day after the peace";
    EXPECT_EQ(count(st, "liberated"), liberated) << "no second transition";
    EXPECT_EQ(static_cast<int>(st.province_history["e"].changes.size()), changes + 1) << "one change of control: the peace's";
    EXPECT_EQ(count(st, "peace"), 1);
    // A real interruption is still announced: a siege whose besiegers leave.
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "CCC").ok);
    const std::uint64_t again = sim::place_army_for_tests(st, w.mr, "AAA", "m", {"infantry", "infantry", "infantry", "infantry"});
    s.advance(3);
    ASSERT_TRUE(st.occupations.count("m"));
    ASSERT_TRUE(sim::disband(st, again).ok);
    s.advance(1);
    EXPECT_EQ(count(st, "siege_lifted"), lifted + 1);
}

// --- in the 1444 world: persistence, and the migration of a format 17 save ----------------------
namespace {

const world::WorldMap& world_map() {
    static const world::WorldMap map = [] {
        std::string error;
        auto m = world::read_world_map(test::source_dir() / "data/geo/build/world.aegeo", error);
        EXPECT_TRUE(m.has_value()) << error;
        return m ? std::move(*m) : world::WorldMap{};
    }();
    return map;
}
void install_world(sim::Simulation& s) {
    const auto er = economy_rules();
    const auto mr = military_rules(er);
    sim::install_core_rules(s);
    sim::install_economy(s, er, &world_map());
    sim::install_currencies(s, rules_of<sim::CurrencyRules>("currencies.json", sim::load_currency_rules));
    const auto gr = rules_of<sim::GoodsRules>("goods.json", sim::load_goods_rules);
    const auto tr = rules_of<sim::TradeRules>("trade.json", sim::load_trade_rules);
    const auto mer = rules_of<sim::MerchantRules>("merchants.json", sim::load_merchant_rules);
    const auto pr = rules_of<sim::PolicyRules>("trade_policy.json", sim::load_policy_rules);
    sim::install_goods(s, gr, &world_map(), &tr, &mer, &pr);
    sim::install_merchants(s, mer, gr, tr);
    sim::install_policy(s, pr, gr);
    sim::install_military(s, mr, std::make_shared<const sim::MovementGraph>(sim::MovementGraph::from_world(world_map())));
    sim::raise_starting_armies(s.state(), er, mr);
}
sim::Simulation world_1444() {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    sim::Simulation s(std::move(*c), setup);
    install_world(s);
    return s;
}
std::string province_of(const sim::GameState& st, const std::string& tag, int skip = 0) {
    for (const auto& [id, p] : st.campaign.provinces)
        if (p.owner == tag && p.controller.empty() && id != st.campaign.nation(tag)->capital && skip-- == 0) return id;
    return {};
}

}  // namespace

// Test C: a control taken from the enemy, an occupation and a liberation going on, saved and
// loaded: the same campaign, and the same peace afterwards.
TEST(PeaceOccupations, ControlsAndLiberationsSurviveASave) {
    auto s = world_1444();
    auto& st = s.state();
    const auto mr = military_rules(economy_rules());
    // Venice at war with Milan and with Savoy; Milan's province held by Savoy, taken from Venice.
    ASSERT_TRUE(sim::declare_war(st, mr, "VEN", "MIL").ok || sim::at_war(st, "VEN", "MIL"));
    ASSERT_TRUE(sim::declare_war(st, mr, "SAV", "VEN").ok || sim::at_war(st, "SAV", "VEN"));
    const std::string taken = province_of(st, "MIL"), occupied = province_of(st, "MIL", 1), freed = province_of(st, "VEN");
    ASSERT_FALSE(taken.empty());
    ASSERT_FALSE(occupied.empty());
    ASSERT_FALSE(freed.empty());
    st.campaign.provinces.at(taken).controller = "SAV";
    st.taken_from[taken] = "VEN";
    st.occupations[occupied] = {"VEN", 10, false, 0};  // Venice occupying it
    st.campaign.provinces.at(freed).controller = "SAV";
    st.taken_from[freed] = "VEN";
    st.occupations[freed] = {"VEN", 5, false, 0};  // Venice freeing its own
    ASSERT_TRUE(sim::check_invariants(st).empty()) << sim::check_invariants(st).front();
    const auto dir = test::temp_dir("peace_occupations");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "s.json", error)) << error;
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "s.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    install_world(*back);
    EXPECT_EQ(back->checksum(), s.checksum());
    EXPECT_EQ(back->state().taken_from, st.taken_from);
    EXPECT_EQ(back->state().occupations.size(), st.occupations.size());
    // The same peace on both: Savoy's controls taken from Venice end, Venice's liberation too.
    for (sim::Simulation* x : {&s, &*back}) {
        ASSERT_TRUE(sim::make_peace(x->state(), "SAV", "VEN").ok);
        EXPECT_TRUE(x->state().campaign.provinces.at(taken).controller.empty());
        EXPECT_TRUE(x->state().campaign.provinces.at(freed).controller.empty());
        EXPECT_FALSE(x->state().occupations.count(freed));
        EXPECT_TRUE(x->state().occupations.count(occupied)) << "Venice and Milan are still at war";
        EXPECT_TRUE(sim::check_invariants(x->state()).empty());
    }
    EXPECT_EQ(back->checksum(), s.checksum());
}

// A format 17 save: whom a control was taken from comes from the province history; what the old
// peace left without a war (a stuck third state's control, a liberation after the peace) ends.
TEST(PeaceOccupations, AFormat17SaveIsMigrated) {
    auto s = world_1444();
    auto& st = s.state();
    const auto mr = military_rules(economy_rules());
    ASSERT_TRUE(sim::declare_war(st, mr, "VEN", "MIL").ok || sim::at_war(st, "VEN", "MIL"));
    ASSERT_TRUE(sim::declare_war(st, mr, "SAV", "VEN").ok || sim::at_war(st, "SAV", "VEN"));
    const std::string kept = province_of(st, "MIL"), stuck = province_of(st, "FER");  // Ferrara: in no war of Savoy
    for (const std::string& id : {kept, stuck}) {
        st.campaign.provinces.at(id).controller = "SAV";
        sim::record_province_change(st, id, {st.today, "controller", 0, 0, "VEN", "SAV"});
    }
    const auto dir = test::temp_dir("peace_occupations");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "new.json", error)) << error;
    std::ifstream in(dir / "new.json");
    nlohmann::json root = nlohmann::json::parse(in);
    root["meta"]["format"] = 17;
    root["state"].erase("taken_from");
    // In the old game the peace of Savoy and Venice left Savoy both controls (taken from Venice).
    // Savoy is at war with Milan, which justifies `kept`; nothing justifies Ferrara's `stuck`.
    auto& rel = root["state"]["relations"];
    rel.push_back({{"type", "war"}, {"a", "SAV"}, {"b", "MIL"}, {"since", "1444-01-01"}, {"status", "game"}, {"confidence", ""}, {"notes", ""}});
    nlohmann::json without = nlohmann::json::array();
    for (const auto& r : rel)
        if (!(r["type"] == "war" && ((r["a"] == "SAV" && r["b"] == "VEN") || (r["a"] == "VEN" && r["b"] == "SAV")))) without.push_back(r);
    rel = without;
    // A liberation the old peace left behind: Venice freeing a province of its own nobody holds.
    const std::string own = province_of(st, "VEN");
    root["state"]["occupations"][own] = {{"tag", "VEN"}, {"days", 3}, {"fortified", false}, {"progress", 0}};
    std::ofstream(dir / "old.json") << root.dump();
    std::vector<std::string> warnings;
    auto old = sim::load_save(dir / "old.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(old.has_value()) << error;
    const auto& o = old->state();
    EXPECT_EQ(o.campaign.provinces.at(kept).controller, "SAV") << "Savoy is at war with Milan: kept";
    EXPECT_EQ(o.taken_from.at(kept), "VEN");
    EXPECT_TRUE(o.campaign.provinces.at(stuck).controller.empty()) << "kept by no war: back to Ferrara";
    EXPECT_FALSE(o.taken_from.count(stuck));
    EXPECT_FALSE(o.occupations.count(own));
    EXPECT_TRUE(sim::check_invariants(o).empty());
}
