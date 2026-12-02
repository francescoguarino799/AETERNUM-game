// The military AI before an enemy capital (P1.2.5, docs/military.md "IA: attacchi alle capitali"):
// it marches only with men enough for the garrison and power enough for the defenders; short of
// them, it gathers its armies within reach first, or looks elsewhere; it weighs the capital again
// every month; it still frees and defends its own capital; armies in forced return go home.

#include <gtest/gtest.h>

#include <algorithm>
#include <numbers>

#include "geo/geometry.hpp"
#include "sim/ai.hpp"
#include "sim/economy.hpp"
#include "sim/invariants.hpp"
#include "sim/military.hpp"
#include "test_support.hpp"

using namespace aeternum;

namespace {

const double kDegreeKm = geo::kEarthRadiusKm * std::numbers::pi / 180.0;

sim::EconomyRules economy_rules() {
    geo::IssueLog log;
    auto r = sim::load_economy_rules(test::source_dir() / "data/rules/economy.json", log);
    EXPECT_TRUE(r.has_value());
    return r ? *r : sim::EconomyRules{};
}
sim::MilitaryRules military_rules(const sim::EconomyRules& economy) {
    geo::IssueLog log;
    auto r = sim::load_military_rules(test::source_dir() / "data/rules/military.json", log, &economy);
    EXPECT_TRUE(r.has_value());
    return r ? *r : sim::MilitaryRules{};
}

//  a - b - c - d - e      a b c d: AAA (capital a, AI); e: BBB's capital and only province (the player)
//              |
//              y          y: CCC, at peace with everybody;  z: AAA's, cut off from everything
std::shared_ptr<sim::MovementGraph> graph() {
    return std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_parts(
        {"a", "b", "c", "d", "e", "y", "z"}, {{0, 0}, {0.5, 0}, {1.0, 0}, {1.5, 0}, {2.0, 0}, {1.5, -0.5}, {5.0, 5.0}},
        {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {3, 5}}));
}
sim::Simulation two_states() {
    world::Campaign c;
    c.start_date = "1444-01-01";
    const auto nation = [](const char* tag, const char* capital) {
        world::Nation n;
        n.tag = tag;
        n.name = tag;
        n.capital = capital;
        return n;
    };
    c.nations = {nation("AAA", "a"), nation("BBB", "e"), nation("CCC", "y")};
    for (const char* id : {"a", "b", "c", "d", "z"}) c.provinces[id].owner = "AAA";
    c.provinces["e"].owner = "BBB";
    c.provinces["y"].owner = "CCC";
    sim::Setup setup;
    setup.scenario = "test";
    setup.player = "BBB";  // left alone: only AAA's decisions are seen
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
// AAA at war with BBB, its treasury empty (no recruits, no commanders: only its decisions on the
// armies it has); e defended by a garrison of 3000 men.
sim::Simulation at_war(const World& w) {
    auto s = two_states();
    sim::install_economy(s, w.er, nullptr);
    sim::install_military(s, w.mr, w.g);
    sim::install_military_ai(s, w.er, w.mr, w.g);
    auto& st = s.state();
    for (auto& [tag, c] : st.countries) c.treasury = 0;
    st.provinces["e"].development = 10;
    EXPECT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    EXPECT_EQ(sim::garrison_of(st, w.mr, "e"), 3000);
    return s;
}
std::vector<std::string> infantry(int n) { return std::vector<std::string>(static_cast<std::size_t>(n), "infantry"); }
void to_first_of_next_month(sim::Simulation& s) {
    const auto months = s.state().months_run;
    while (s.state().months_run == months) s.advance(1);
}
std::int64_t diagnostic(const sim::GameState& st, const char* kind) {
    const auto it = st.ai_diagnostics.find(kind);
    return it == st.ai_diagnostics.end() ? 0 : it->second;
}

}  // namespace

// Test A: 3000 men against a garrison that asks 3600 (the margin): no march, no siege; nothing else
// to take, the army stays home.
TEST(AiCapitals, NoMarchBelowTheGarrison) {
    // The rule of P1.2.5 alone: with the siege planning of P1.3.3 these men would blockade the capital
    // (tests/test_siege_balance.cpp, SiegeBalance.TheAiPlansABlockadeWhereItCannotPress).
    World w;
    w.mr.ai_sieges.enabled = false;
    auto s = at_war(w);
    auto& st = s.state();
    const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "b", infantry(3));
    to_first_of_next_month(s);
    EXPECT_FALSE(st.armies.at(army).moving());
    EXPECT_EQ(diagnostic(st, "capital_discouraged"), 1);
    s.advance(60);
    EXPECT_EQ(st.armies.at(army).province, "b");
    EXPECT_TRUE(st.occupations.empty()) << "no siege begun";
}

// Test B: 4000 men: the march, and a siege that advances.
TEST(AiCapitals, EnoughMenMarchAndBesiege) {
    const World w;
    auto s = at_war(w);
    auto& st = s.state();
    const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "b", infantry(4));
    to_first_of_next_month(s);
    EXPECT_EQ(st.armies.at(army).order.destination, "e");
    EXPECT_EQ(diagnostic(st, "capital_advised"), 1);
    s.advance(20);
    ASSERT_TRUE(st.occupations.count("e"));
    EXPECT_TRUE(st.occupations.at("e").fortified);
    EXPECT_GT(st.occupations.at("e").progress, 0);
}

// Tests C and F: BBB's army inside its capital counts: 4000 men are enough for the garrison, not to
// beat 3000 defenders with the margin; when the defenders go, the next month the AI marches.
TEST(AiCapitals, TheDefendersCountAndTheAttackIsWeighedAgain) {
    const World w;
    auto s = at_war(w);
    auto& st = s.state();
    const std::uint64_t defenders = sim::place_army_for_tests(st, w.mr, "BBB", "e", infantry(3));
    const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "b", infantry(4));
    to_first_of_next_month(s);
    EXPECT_FALSE(st.armies.at(army).moving()) << "not against stronger defenders";
    EXPECT_EQ(diagnostic(st, "capital_discouraged"), 1);
    ASSERT_TRUE(sim::disband(st, defenders).ok);
    to_first_of_next_month(s);
    EXPECT_EQ(st.armies.at(army).order.destination, "e") << "weighed again: now it goes";
}

// Tests D, E and I: two armies of 2000 men, neither enough alone, both within reach: they gather
// first (no army marches alone on the capital), merge, then march together. An army cut off from
// the capital (z) does not count. The same twice.
TEST(AiCapitals, ArmiesWithinReachGatherBeforeTheyMarch) {
    const World w;
    auto run = [&] {
        auto s = at_war(w);
        auto& st = s.state();
        const std::uint64_t first = sim::place_army_for_tests(st, w.mr, "AAA", "a", infantry(2));
        const std::uint64_t second = sim::place_army_for_tests(st, w.mr, "AAA", "c", infantry(2));
        sim::place_army_for_tests(st, w.mr, "AAA", "z", infantry(10));  // unreachable: not counted
        to_first_of_next_month(s);
        EXPECT_EQ(diagnostic(st, "capital_deferred"), 1);
        EXPECT_NE(st.armies.at(first).order.destination, "e");
        EXPECT_NE(st.armies.at(second).order.destination, "e");
        EXPECT_TRUE(st.armies.at(first).moving() != st.armies.at(second).moving()) << "one waits, the other joins it";
        to_first_of_next_month(s);  // together: merged, then on the march
        int to_e = 0, regiments = 0;
        for (const auto& [id, a] : st.armies)
            if (a.owner == "AAA" && a.province != "z") {
                to_e += a.order.destination == "e" ? 1 : 0;
                regiments += static_cast<int>(a.regiments.size());
            }
        EXPECT_EQ(to_e, 1) << "one army, all of it";
        EXPECT_EQ(regiments, 4);
        s.advance(30);
        EXPECT_TRUE(sim::check_invariants(st).empty());
        std::vector<std::string> log;
        for (const sim::LogEntry& e : st.log) log.push_back(std::to_string(e.day) + e.kind + e.text);
        return std::pair{s.checksum(), log};
    };
    EXPECT_EQ(run(), run());
}

// Only the cut-off army could do it: no gathering, no march.
TEST(AiCapitals, ArmiesOutOfReachDoNotCount) {
    // The rule of P1.2.5 alone: with the siege planning of P1.3.3 these men would blockade the capital
    // (tests/test_siege_balance.cpp, SiegeBalance.TheAiPlansABlockadeWhereItCannotPress).
    World w;
    w.mr.ai_sieges.enabled = false;
    auto s = at_war(w);
    auto& st = s.state();
    const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "c", infantry(2));
    sim::place_army_for_tests(st, w.mr, "AAA", "z", infantry(10));
    to_first_of_next_month(s);
    EXPECT_FALSE(st.armies.at(army).moving());
    EXPECT_EQ(diagnostic(st, "capital_discouraged"), 1);
    EXPECT_EQ(diagnostic(st, "capital_deferred"), 0);
}

// Test G: its own capital held by the enemy is freed (no garrison: one regiment goes); an enemy army
// in its capital is fought.
TEST(AiCapitals, ItsOwnCapitalIsFreedAndDefended) {
    const World w;
    {
        auto s = at_war(w);
        auto& st = s.state();
        st.campaign.provinces.at("a").controller = "BBB";
        st.taken_from["a"] = "AAA";
        const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "c", infantry(1));
        to_first_of_next_month(s);
        EXPECT_EQ(st.armies.at(army).order.destination, "a") << "freeing its capital asks for no garrison";
    }
    {
        auto s = at_war(w);
        auto& st = s.state();
        sim::place_army_for_tests(st, w.mr, "BBB", "a", infantry(5));  // besieging AAA's capital
        const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "c", infantry(2));
        to_first_of_next_month(s);
        EXPECT_EQ(st.armies.at(army).order.destination, "a") << "it defends its capital";
    }
}

// Test H: an army in forced return (in CCC's lands, a truce with CCC), placed the day before the AI
// decides, strong enough for the capital: while it returns no order takes it there; home, it is an
// army at war again (and the AI may send it).
TEST(AiCapitals, AnArmyInForcedReturnGoesHomeFirst) {
    const World w;
    auto s = at_war(w);
    auto& st = s.state();
    st.truces.push_back({"AAA", "CCC", st.today + 600});
    s.advance(30);  // 1444-01-31: tomorrow the AI decides
    const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "y", infantry(6));
    ASSERT_TRUE(sim::in_forced_return(st, w.mr, st.armies.at(army)));
    bool returned = false;
    for (int d = 0; d < 40; ++d) {
        s.advance(1);
        const sim::Army& a = st.armies.at(army);
        if (sim::in_forced_return(st, w.mr, a)) {
            EXPECT_NE(a.order.destination, "e") << "day " << d << ": still returning";
        } else if (!returned) {
            returned = true;
            EXPECT_EQ(st.campaign.provinces.at(a.province).owner, "AAA") << "the return ends at home";
        }
    }
    EXPECT_TRUE(returned);
}
