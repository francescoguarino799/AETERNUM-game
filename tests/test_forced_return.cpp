// Forced return after a peace (P1.2.3, docs/military.md "Rientro dopo la pace"): an army left where
// its state may no longer stand goes home by the lands it may cross (its own, those of states
// granting access, and those of the state it made peace with while the truce lasts), never through
// neutral or enemy lands; it waits when there is no way, and tries again; saved and loaded.

#include <gtest/gtest.h>

#include <algorithm>
#include <numbers>
#include <set>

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

//        h - g            (BBB)
//        |    \
//  f - a - b - c - d - e  a b: AAA (capital a); c d e g h: BBB (capital e); f: DDD, AAA's ally
//                  |
//                  x - y  x y: CCC, at peace with everybody
std::shared_ptr<sim::MovementGraph> graph() {
    return std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_parts(
        {"a", "b", "c", "d", "e", "g", "h", "f", "x", "y"},
        {{0, 0}, {0.5, 0}, {1.0, 0}, {1.5, 0}, {2.0, 0}, {1.0, 0.5}, {0.5, 0.5}, {-0.5, 0}, {1.5, -0.5}, {2.0, -0.5}},
        {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {3, 5}, {5, 6}, {6, 1}, {7, 0}, {3, 8}, {8, 9}}));
}
sim::Simulation four_states() {
    world::Campaign c;
    c.start_date = "1444-01-01";
    const auto nation = [](const char* tag, const char* capital) {
        world::Nation n;
        n.tag = tag;
        n.name = tag;
        n.capital = capital;
        return n;
    };
    c.nations = {nation("AAA", "a"), nation("BBB", "e"), nation("CCC", "y"), nation("DDD", "f")};
    for (const char* id : {"a", "b"}) c.provinces[id].owner = "AAA";
    for (const char* id : {"c", "d", "e", "g", "h"}) c.provinces[id].owner = "BBB";
    for (const char* id : {"x", "y"}) c.provinces[id].owner = "CCC";
    c.provinces["f"].owner = "DDD";
    c.relations.push_back({"alliance", "AAA", "DDD", "1444", "draft", "low", "test"});
    sim::Setup setup;
    setup.scenario = "test";
    setup.player = "AAA";
    return sim::Simulation(std::move(c), setup);
}
struct World {
    sim::EconomyRules er = economy_rules();
    sim::MilitaryRules mr;
    std::shared_ptr<sim::MovementGraph> g = graph();
    explicit World(double links_per_day = 1.0) : mr(military_rules(er)) {
        for (sim::UnitType& u : mr.units) u.km_per_day = kDegreeKm * links_per_day;
        mr.km_per_day = kDegreeKm * links_per_day;
    }
};
void install(sim::Simulation& s, const World& w) {
    sim::install_economy(s, w.er, nullptr);
    sim::install_military(s, w.mr, w.g);
    for (auto& [tag, c] : s.state().countries) c.treasury = 1000 * sim::kDucat;
}
// A white peace as the diplomacy concludes it: the war ends, a truce follows.
void peace(sim::GameState& st, const char* a, const char* b) {
    ASSERT_TRUE(sim::make_peace(st, a, b).ok);
    st.truces.push_back({a, b, st.today + 60 * 30});
}
int count(const sim::GameState& s, const std::string& kind) {
    return static_cast<int>(std::count_if(s.log.begin(), s.log.end(), [&](const sim::LogEntry& e) { return e.kind == kind; }));
}
// Advances day by day, recording where the army stood; stops when it has no order (or after `days`).
std::vector<std::string> march_home(sim::Simulation& s, std::uint64_t army, int days = 60) {
    std::vector<std::string> seen;
    for (int d = 0; d < days; ++d) {
        s.advance(1);
        const sim::Army& a = s.state().armies.at(army);
        if (seen.empty() || seen.back() != a.province) seen.push_back(a.province);
        if (!a.moving() && !sim::in_forced_return(s.state(), sim::MilitaryRules{}, a) && d > 0) break;
    }
    return seen;
}

}  // namespace

// Tests A and B: AAA's army deep in BBB's lands at the peace loses its access, goes into forced
// return the next day, crosses BBB's lands by the right of return and stops in its own province;
// regiments and commander are those it had.
TEST(ForcedReturn, ThePeaceSendsTheArmyHomeAcrossTheFormerEnemysLands) {
    const World w;
    auto s = four_states();
    install(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "d", {"infantry", "infantry", "cavalry"});
    std::uint64_t commander = 0;
    ASSERT_TRUE(sim::hire_commander(st, w.er, w.mr, "AAA", &commander).ok);
    ASSERT_TRUE(sim::assign_commander(st, commander, army).ok);
    EXPECT_FALSE(sim::in_forced_return(st, w.mr, st.armies.at(army))) << "at war, the enemy's lands are open";
    peace(st, "AAA", "BBB");
    EXPECT_TRUE(sim::in_forced_return(st, w.mr, st.armies.at(army)));
    s.advance(1);
    const sim::Army& a = st.armies.at(army);
    ASSERT_TRUE(a.moving());
    EXPECT_EQ(a.order.destination, "b") << "the nearest province of its own";
    EXPECT_EQ(count(st, "army_return"), 1);
    const auto seen = march_home(s, army);
    EXPECT_EQ(seen.back(), "b");
    for (const std::string& p : seen) EXPECT_TRUE(p == "c" || p == "b") << p << ": only the way home";
    const sim::Army& home = st.armies.at(army);
    EXPECT_FALSE(sim::in_forced_return(st, w.mr, home)) << "the return ends at home";
    EXPECT_FALSE(home.moving());
    EXPECT_EQ(home.regiments.size(), 3u);
    EXPECT_EQ(home.commander, commander);
    EXPECT_EQ(st.commanders.at(commander).army, army);
    // Home, it stays: no second return, no new order.
    s.advance(40);
    EXPECT_EQ(st.armies.at(army).province, "b");
    EXPECT_EQ(count(st, "army_return"), 1);
    EXPECT_TRUE(sim::check_invariants(st).empty());
}

// While returning the army goes nowhere but home: an order towards another land is refused, no
// battle, no siege. At peace, armies of states without access do not fight anyway.
TEST(ForcedReturn, AReturningArmyIsOrderedOnlyHome) {
    const World w(0.25);  // a link takes two days
    auto s = four_states();
    install(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "d", {"infantry"});
    peace(st, "AAA", "BBB");
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "CCC").ok);  // a new war elsewhere
    s.advance(1);
    ASSERT_TRUE(st.armies.at(army).moving());
    EXPECT_FALSE(sim::order_move(st, w.mr, *w.g, army, "x").ok) << "no offensive while returning";
    EXPECT_FALSE(sim::order_move(st, w.mr, *w.g, army, "e").ok);
    EXPECT_TRUE(sim::order_move(st, w.mr, *w.g, army, "a").ok) << "home is allowed, its own province farther away";
    const auto seen = march_home(s, army);
    EXPECT_EQ(seen.back(), "a");
    EXPECT_TRUE(st.occupations.empty());
    EXPECT_TRUE(st.battles.empty());
}

// Test C: the shortest way home closes on the march (c passes to a state the army may not cross);
// the march finds the other one (g, h) and goes on.
TEST(ForcedReturn, AClosedWayIsReplacedByAnotherOne) {
    const World w(0.25);
    auto s = four_states();
    install(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "d", {"infantry"});
    peace(st, "AAA", "BBB");
    s.advance(1);
    ASSERT_EQ(st.armies.at(army).order.next, "c");
    st.campaign.provinces.at("c").controller = "CCC";  // held now by a state AAA may not cross
    const auto seen = march_home(s, army);
    EXPECT_EQ(seen.back(), "b");
    EXPECT_EQ(std::count(seen.begin(), seen.end(), "c"), 0) << "never through the closed province";
    EXPECT_NE(std::find(seen.begin(), seen.end(), "g"), seen.end());
    EXPECT_NE(std::find(seen.begin(), seen.end(), "h"), seen.end());
}

// Test D: no way home (in a neutral state's lands, among its provinces only): the army is neither
// moved nor destroyed; it waits, and goes as soon as a way opens (here, a truce with that state).
TEST(ForcedReturn, WithNoWayTheArmyWaitsAndTriesAgain) {
    const World w;
    auto s = four_states();
    install(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    peace(st, "AAA", "BBB");
    const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "y", {"infantry", "infantry"});
    s.advance(10);
    ASSERT_TRUE(st.armies.count(army)) << "not destroyed";
    EXPECT_EQ(st.armies.at(army).province, "y") << "not moved";
    EXPECT_FALSE(st.armies.at(army).moving());
    EXPECT_EQ(st.armies.at(army).regiments.size(), 2u);
    EXPECT_TRUE(sim::in_forced_return(st, w.mr, st.armies.at(army)));
    EXPECT_EQ(count(st, "army_return"), 0);
    st.truces.push_back({"CCC", "AAA", st.today + 600});  // a way opens: x (CCC), then d, c (BBB)
    const auto seen = march_home(s, army);
    EXPECT_EQ(seen.back(), "b");
    for (const std::string& p : seen) EXPECT_TRUE(p == "y" || p == "x" || p == "d" || p == "c" || p == "b") << p;
}

// Test E: in an ally's lands the army keeps its access: the peace does not send it home.
TEST(ForcedReturn, AnAllysLandsNeedNoReturn) {
    const World w;
    auto s = four_states();
    install(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "f", {"infantry"});
    peace(st, "AAA", "BBB");
    EXPECT_FALSE(sim::in_forced_return(st, w.mr, st.armies.at(army)));
    s.advance(20);
    EXPECT_EQ(st.armies.at(army).province, "f");
    EXPECT_FALSE(st.armies.at(army).moving());
    EXPECT_EQ(count(st, "army_return"), 0);
}

// Test F: a war on the state whose lands the army waits in opens them: no return any more, the army
// is an army at war again (here it occupies the province).
TEST(ForcedReturn, ANewWarIsWeighed) {
    const World w;
    auto s = four_states();
    install(s, w);
    auto& st = s.state();
    const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "x", {"infantry", "infantry"});  // no way home: d is BBB's
    s.advance(3);
    ASSERT_TRUE(sim::in_forced_return(st, w.mr, st.armies.at(army)));
    ASSERT_EQ(st.armies.at(army).province, "x");
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "CCC").ok);
    EXPECT_FALSE(sim::in_forced_return(st, w.mr, st.armies.at(army)));
    s.advance(w.mr.occupation_days + 1);
    EXPECT_EQ(st.campaign.provinces.at("x").controller, "AAA");
    EXPECT_EQ(count(st, "army_return"), 0);
}

// Test I: the peace with BBB leaves AAA at war with CCC; its army in CCC's lands keeps its access.
TEST(ForcedReturn, AnotherWarKeepsTheAccess) {
    const World w;
    auto s = four_states();
    install(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "CCC").ok);
    const std::uint64_t in_c = sim::place_army_for_tests(st, w.mr, "AAA", "x", {"infantry"});
    const std::uint64_t in_b = sim::place_army_for_tests(st, w.mr, "AAA", "e", {"infantry"});
    peace(st, "AAA", "BBB");
    EXPECT_FALSE(sim::in_forced_return(st, w.mr, st.armies.at(in_c)));
    EXPECT_TRUE(sim::in_forced_return(st, w.mr, st.armies.at(in_b)));
    s.advance(1);
    EXPECT_FALSE(st.armies.at(in_c).moving()) << "not sent home";
    EXPECT_TRUE(st.armies.at(in_b).moving());
    EXPECT_EQ(count(st, "army_return"), 1);
}

// --- in the 1444 world: saved and loaded during the return, and the same twice ----------------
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
std::shared_ptr<const sim::MovementGraph> world_graph() {
    static const auto g = std::make_shared<const sim::MovementGraph>(sim::MovementGraph::from_world(world_map()));
    return g;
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
    sim::install_military(s, mr, world_graph());
    sim::raise_starting_armies(s.state(), er, mr);
}
// Venice's army in Milan's lands at the peace, one day into its return.
struct Returning {
    sim::Simulation s;
    std::uint64_t army = 0;
};
Returning venice_returning_from_milan() {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    Returning r{sim::Simulation(std::move(*c), setup)};
    install_world(r.s);
    auto& st = r.s.state();
    const auto mr = military_rules(economy_rules());
    EXPECT_TRUE(sim::declare_war(st, mr, "VEN", "MIL").ok);
    // The Milanese province farthest from Venice in the graph's order: deep in Milan's lands.
    std::string deep;
    for (const auto& [id, p] : st.campaign.provinces)
        if (p.owner == "MIL" && id != st.campaign.nation("MIL")->capital) deep = id;
    r.army = sim::place_army_for_tests(st, mr, "VEN", deep, {"infantry", "infantry", "infantry"});
    EXPECT_TRUE(sim::make_peace(st, "VEN", "MIL").ok);
    st.truces.push_back({"VEN", "MIL", st.today + 1800});
    r.s.advance(1);
    return r;
}

}  // namespace

// Test G: saved one day into the return, loaded: the same order, the same march, one return.
TEST(ForcedReturn, TheReturnSurvivesASave) {
    auto r = venice_returning_from_milan();
    auto& st = r.s.state();
    const auto mr = military_rules(economy_rules());
    ASSERT_TRUE(st.armies.at(r.army).moving()) << "Venice's army has its way home";
    ASSERT_TRUE(sim::in_forced_return(st, mr, st.armies.at(r.army)));
    const auto dir = test::temp_dir("forced_return");
    std::string error;
    ASSERT_TRUE(sim::write_save(r.s, {}, dir / "returning.json", error)) << error;
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "returning.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    install_world(*back);
    EXPECT_EQ(back->checksum(), r.s.checksum());
    EXPECT_EQ(back->state().armies.at(r.army).order.destination, st.armies.at(r.army).order.destination);
    for (int d = 0; d < 60; ++d) {
        r.s.advance(1);
        back->advance(1);
        ASSERT_EQ(back->state().armies.at(r.army).province, st.armies.at(r.army).province) << "day " << d;
    }
    EXPECT_EQ(back->checksum(), r.s.checksum());
    const auto returns = [&](const sim::GameState& g) { return count(g, "army_return"); };
    EXPECT_EQ(returns(back->state()), returns(st)) << "no order given twice";
    EXPECT_FALSE(sim::in_forced_return(st, mr, st.armies.at(r.army))) << "home within sixty days";
    EXPECT_EQ(st.campaign.provinces.at(st.armies.at(r.army).province).owner, "VEN");
}

// Test H: the same scenario twice: the same destination, the same way, the same campaign.
TEST(ForcedReturn, TheReturnIsDeterministic) {
    auto one = venice_returning_from_milan();
    auto two = venice_returning_from_milan();
    const sim::Army& a = one.s.state().armies.at(one.army);
    const sim::Army& b = two.s.state().armies.at(two.army);
    EXPECT_EQ(a.order.destination, b.order.destination);
    EXPECT_EQ(a.order.path, b.order.path);
    one.s.advance(30);
    two.s.advance(30);
    EXPECT_EQ(one.s.checksum(), two.s.checksum());
}
