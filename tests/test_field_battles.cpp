// The military AI before an enemy army in the field (P1.2.9, docs/military.md "IA: battaglie in campo
// aperto"): it weighs its side against the enemy's in the power of the battles (army_power) and
// attacks when favourable; balanced or unfavourable it gathers when that is enough, defends its own
// soil all the same, else looks elsewhere; hopeless it does not seek battle, but for its capital.
// Armies on the march are weighed again; retreating enemies and armies in forced return stay apart.

#include <gtest/gtest.h>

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

//  a - b - c - d - e      a b c z: AAA (capital a, the AI); d e: BBB (capital e, the player)
//          |              y: CCC, at peace;  z: AAA's, cut off from everything
//          y
std::shared_ptr<sim::MovementGraph> graph() {
    return std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_parts(
        {"a", "b", "c", "d", "e", "y", "z"}, {{0, 0}, {0.5, 0}, {1.0, 0}, {1.5, 0}, {2.0, 0}, {1.0, -0.5}, {5.0, 5.0}},
        {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {2, 5}}));
}
sim::Simulation campaign() {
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
    for (const char* id : {"a", "b", "c", "z"}) c.provinces[id].owner = "AAA";
    for (const char* id : {"d", "e"}) c.provinces[id].owner = "BBB";
    c.provinces["y"].owner = "CCC";
    sim::Setup setup;
    setup.scenario = "test";
    setup.player = "BBB";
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
// AAA at war with BBB, no money (no recruits, no commanders: only its decisions on its armies).
sim::Simulation at_war(const World& w) {
    auto s = campaign();
    sim::install_economy(s, w.er, nullptr);
    sim::install_military(s, w.mr, w.g);
    sim::install_military_ai(s, w.er, w.mr, w.g);
    for (auto& [tag, c] : s.state().countries) c.treasury = 0;
    EXPECT_TRUE(sim::declare_war(s.state(), w.mr, "AAA", "BBB").ok);
    return s;
}
std::vector<std::string> infantry(int n) { return std::vector<std::string>(static_cast<std::size_t>(n), "infantry"); }
void to_the_close(sim::Simulation& s) {
    const auto months = s.state().months_run;
    while (s.state().months_run == months) s.advance(1);
}
std::int64_t diag(const sim::GameState& st, const char* kind) {
    const auto it = st.ai_diagnostics.find(kind);
    return it == st.ai_diagnostics.end() ? 0 : it->second;
}

}  // namespace

// 1: four regiments against one: it attacks.
TEST(FieldBattles, SuperiorItAttacks) {
    const World w;
    auto s = at_war(w);
    auto& st = s.state();
    sim::place_army_for_tests(st, w.mr, "BBB", "d", infantry(1));
    const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "b", infantry(4));
    to_the_close(s);
    EXPECT_EQ(st.armies.at(army).order.destination, "d");
    EXPECT_EQ(diag(st, "field_odds_favourable"), 1);
    EXPECT_EQ(diag(st, "field_attack"), 1);
}

// 2: one against four: no battle sought; it looks elsewhere (no province of BBB without an army
// within reach but e, the capital, which it cannot besiege with 1000 men): it stays.
TEST(FieldBattles, ClearlyInferiorItDoesNotSeekBattle) {
    const World w;
    auto s = at_war(w);
    auto& st = s.state();
    sim::place_army_for_tests(st, w.mr, "BBB", "d", infantry(4));
    const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "b", infantry(1));
    to_the_close(s);
    EXPECT_NE(st.armies.at(army).order.destination, "d");
    EXPECT_EQ(diag(st, "field_odds_hopeless"), 1);
    EXPECT_EQ(diag(st, "field_declined"), 1);
}

// 3: three against three holding the field (0.91 with the defender's bonus): balanced. Abroad it
// declines; on its own soil (the enemy in c) it attacks.
TEST(FieldBattles, BalancedAbroadDeclinedAtHomeAccepted) {
    const World w;
    {
        auto s = at_war(w);
        auto& st = s.state();
        sim::place_army_for_tests(st, w.mr, "BBB", "d", infantry(3));
        const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "b", infantry(3));
        to_the_close(s);
        EXPECT_EQ(diag(st, "field_odds_balanced"), 1);
        EXPECT_NE(st.armies.at(army).order.destination, "d");
    }
    {
        auto s = at_war(w);
        auto& st = s.state();
        sim::place_army_for_tests(st, w.mr, "BBB", "c", infantry(3));  // in AAA's lands
        const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "a", infantry(3));
        to_the_close(s);
        EXPECT_EQ(diag(st, "field_odds_balanced"), 1);
        EXPECT_EQ(st.armies.at(army).order.destination, "c") << "its own soil is defended";
    }
}

// 4: a defence is not given up for poor odds: two against three in its province c (unfavourable):
// it attacks; one against eight in its capital (hopeless): it attacks; one against eight in c: not.
TEST(FieldBattles, ANecessaryDefenceInInferiority) {
    const World w;
    {
        auto s = at_war(w);
        auto& st = s.state();
        sim::place_army_for_tests(st, w.mr, "BBB", "c", infantry(3));
        const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "a", infantry(2));
        to_the_close(s);
        EXPECT_EQ(diag(st, "field_odds_unfavourable"), 1);
        EXPECT_EQ(st.armies.at(army).order.destination, "c");
        EXPECT_EQ(diag(st, "field_attack_to_defend"), 1);
    }
    {
        auto s = at_war(w);
        auto& st = s.state();
        sim::place_army_for_tests(st, w.mr, "BBB", "a", infantry(8));  // in its capital
        const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "c", infantry(1));
        to_the_close(s);
        EXPECT_EQ(diag(st, "field_odds_hopeless"), 1);
        EXPECT_EQ(st.armies.at(army).order.destination, "a") << "the capital is defended whatever the odds";
    }
    {
        auto s = at_war(w);
        auto& st = s.state();
        sim::place_army_for_tests(st, w.mr, "BBB", "c", infantry(8));
        const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "a", infantry(1));
        to_the_close(s);
        EXPECT_NE(st.armies.at(army).order.destination, "c") << "hopeless, not its capital: no suicide";
    }
}

// 5, 6, 7: two of its armies of two regiments, each balanced alone against two enemies in d: they
// gather (one waits, the other joins it), once; an army cut off (z) does not count.
TEST(FieldBattles, ReinforcementsWithinReachGatherOnceOthersDoNotCount) {
    const World w;
    {
        auto s = at_war(w);
        auto& st = s.state();
        sim::place_army_for_tests(st, w.mr, "BBB", "d", infantry(2));
        const std::uint64_t first = sim::place_army_for_tests(st, w.mr, "AAA", "c", infantry(2));
        const std::uint64_t second = sim::place_army_for_tests(st, w.mr, "AAA", "a", infantry(2));
        to_the_close(s);
        EXPECT_EQ(diag(st, "field_gathered"), 1) << "one plan for both";
        EXPECT_NE(st.armies.at(first).order.destination, "d");
        EXPECT_NE(st.armies.at(second).order.destination, "d") << "no army alone on the enemy";
        EXPECT_TRUE(st.armies.at(first).moving() != st.armies.at(second).moving()) << "one waits, the other joins";
    }
    {
        auto s = at_war(w);
        auto& st = s.state();
        sim::place_army_for_tests(st, w.mr, "BBB", "d", infantry(2));
        const std::uint64_t alone = sim::place_army_for_tests(st, w.mr, "AAA", "c", infantry(2));
        sim::place_army_for_tests(st, w.mr, "AAA", "z", infantry(10));  // out of reach
        to_the_close(s);
        EXPECT_EQ(diag(st, "field_gathered"), 0);
        EXPECT_NE(st.armies.at(alone).order.destination, "d");
    }
}

// 8: on its way to a weak enemy, new defenders arrive: weighed again at the next close, called back.
TEST(FieldBattles, NewDefendersCallTheMarchBack) {
    const World w(0.02);  // 25 days a link: still marching at the next close
    auto s = at_war(w);
    auto& st = s.state();
    sim::place_army_for_tests(st, w.mr, "BBB", "d", infantry(1));
    const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "a", infantry(3));
    to_the_close(s);
    ASSERT_EQ(st.armies.at(army).order.destination, "d");
    sim::place_army_for_tests(st, w.mr, "BBB", "d", infantry(8));
    to_the_close(s);
    EXPECT_FALSE(st.armies.at(army).moving()) << "the battle is no longer worth seeking";
    EXPECT_EQ(diag(st, "field_called_off_on_the_march"), 1);
}

// 9: the same four enemies, with their morale broken: the odds change, it attacks.
TEST(FieldBattles, MoraleCountsInTheOdds) {
    const World w;
    auto run = [&](std::int64_t morale_share) {
        auto s = at_war(w);
        auto& st = s.state();
        const std::uint64_t enemy = sim::place_army_for_tests(st, w.mr, "BBB", "d", infantry(4));
        for (sim::Regiment& r : st.armies.at(enemy).regiments) r.morale = r.max_morale * morale_share / 1000;
        const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "b", infantry(4));
        to_the_close(s);
        return st.armies.at(army).order.destination;
    };
    // The morale of the month recovers a quarter before the AI decides (military_morale comes first).
    EXPECT_NE(run(1000), "d") << "full morale: 4 against 4.4, balanced, abroad: declined";
    EXPECT_EQ(run(0), "d") << "broken morale (a quarter back at the close): 4 against 2.75, favourable";
}

// 10: an enemy army in retreat is no target: the AI marches on the province instead (an occupation).
TEST(FieldBattles, ARetreatingEnemyIsNoTarget) {
    const World w;
    auto s = at_war(w);
    auto& st = s.state();
    const std::uint64_t enemy = sim::place_army_for_tests(st, w.mr, "BBB", "d", infantry(1));
    st.armies.at(enemy).retreating = true;
    st.armies.at(enemy).order.destination = "e";
    st.armies.at(enemy).order.path = {"e"};
    st.armies.at(enemy).order.next = "e";
    sim::place_army_for_tests(st, w.mr, "AAA", "b", infantry(2));
    to_the_close(s);
    EXPECT_EQ(diag(st, "field_odds_favourable") + diag(st, "field_odds_balanced") + diag(st, "field_odds_unfavourable") + diag(st, "field_odds_hopeless"), 0);
}

// 11: an army in forced return is not weighed for battle: it goes home first.
TEST(FieldBattles, AnArmyInForcedReturnGoesHome) {
    const World w;
    auto s = at_war(w);
    auto& st = s.state();
    sim::place_army_for_tests(st, w.mr, "BBB", "d", infantry(1));
    s.advance(30);  // the eve of the AI's month
    const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "y", infantry(6));  // CCC's lands
    ASSERT_TRUE(sim::in_forced_return(st, w.mr, st.armies.at(army)));
    to_the_close(s);
    EXPECT_EQ(diag(st, "field_attack"), 0);
    EXPECT_NE(st.armies.at(army).order.destination, "d");
}

// 12: the same scenario twice: the same decisions, the same campaign.
TEST(FieldBattles, Deterministic) {
    const World w;
    auto run = [&] {
        auto s = at_war(w);
        auto& st = s.state();
        sim::place_army_for_tests(st, w.mr, "BBB", "d", infantry(2));
        sim::place_army_for_tests(st, w.mr, "AAA", "c", infantry(2));
        sim::place_army_for_tests(st, w.mr, "AAA", "a", infantry(2));
        s.advance(120);
        EXPECT_TRUE(sim::check_invariants(st).empty());
        std::vector<std::string> log;
        for (const sim::LogEntry& e : st.log) log.push_back(std::to_string(e.day) + e.kind + e.text);
        return std::pair{s.checksum(), log};
    };
    EXPECT_EQ(run(), run());
}
