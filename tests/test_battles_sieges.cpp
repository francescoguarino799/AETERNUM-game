// Battles and sieges, how the simulation keeps them and how the map reads them (docs/military.md,
// "Battaglie e assedi sulla mappa"): the battles with their sides, the men engaged, the losses
// and the morale; the sieges and their stretches (sim::siege_view); the scenes the map draws
// from them (game/war_scene.hpp), which read the state and never write it.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <numbers>
#include <set>

#include <nlohmann/json.hpp>

#include "game/war_scene.hpp"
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

// A line: AAA a b x, BBB c d e (capitals a and e), KKK neutral.
std::shared_ptr<sim::MovementGraph> line_graph() {
    return std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_parts(
        {"a", "b", "c", "d", "e", "x"}, {{0, 0}, {0.5, 0}, {1.0, 0}, {1.5, 0}, {2.0, 0}, {1.0, 0.4}}, {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {1, 5}, {5, 3}}));
}
sim::Simulation line_sim() {
    world::Campaign c;
    c.start_date = "1444-01-01";
    world::Nation a;
    a.tag = "AAA";
    a.name = "Alfa";
    a.capital = "a";
    world::Nation b;
    b.tag = "BBB";
    b.name = "Beta";
    b.capital = "e";
    world::Nation k;
    k.tag = "KKK";
    k.name = "Kappa";
    c.nations = {a, b, k};
    for (const char* id : {"a", "b", "x"}) c.provinces[id].owner = "AAA";
    for (const char* id : {"c", "d", "e"}) c.provinces[id].owner = "BBB";
    sim::Setup setup;
    setup.scenario = "test";
    setup.player = "AAA";
    return sim::Simulation(std::move(c), setup);
}
struct Line {
    sim::EconomyRules er = economy_rules();
    sim::MilitaryRules mr = [this] {
        auto r = military_rules(er);
        for (sim::UnitType& u : r.units) u.km_per_day = kDegreeKm;  // one link a day
        r.km_per_day = kDegreeKm;
        return r;
    }();
    std::shared_ptr<sim::MovementGraph> graph = line_graph();
};
void install(sim::Simulation& s, const Line& w) {
    sim::install_economy(s, w.er, nullptr);
    sim::install_military(s, w.mr, w.graph);
    for (auto& [tag, c] : s.state().countries) c.treasury = 1000 * sim::kDucat;
}
bool logged(const sim::GameState& s, const std::string& kind, const std::string& subject = "") {
    return std::any_of(s.log.begin(), s.log.end(), [&](const sim::LogEntry& e) { return e.kind == kind && (subject.empty() || e.subject == subject); });
}
int men_of(const sim::GameState& s, const std::vector<std::uint64_t>& ids) {
    int n = 0;
    for (const std::uint64_t id : ids)
        if (s.armies.count(id)) n += s.armies.at(id).men();
    return n;
}
std::vector<std::string> infantry(int n) { return std::vector<std::string>(static_cast<std::size_t>(n), "infantry"); }

// A battle in d: AAA held the field first (defender), BBB came the day after (attacker).
struct BattleAtD {
    Line w;
    sim::Simulation s = line_sim();
    std::uint64_t held = 0, came = 0;
    explicit BattleAtD(int held_regiments = 3, int came_regiments = 3) {
        install(s, w);
        EXPECT_TRUE(sim::declare_war(s.state(), w.mr, "AAA", "BBB").ok);
        held = sim::place_army_for_tests(s.state(), w.mr, "AAA", "d", infantry(held_regiments));
        s.advance(1);
        came = sim::place_army_for_tests(s.state(), w.mr, "BBB", "d", infantry(came_regiments));
        s.advance(1);
    }
};

// --- the 1444 world, with the economy and the armies as the game installs them (no AI): saves need
// a scenario that exists ---------------------------------------------------------------------------------
template <class T, class F>
T rules_of(const char* file, F load) {
    geo::IssueLog log;
    auto r = load(test::source_dir() / "data/rules" / file, log);
    EXPECT_TRUE(r.has_value()) << file;
    return r ? *r : T{};
}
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
sim::Simulation world_1444() {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    sim::Simulation s(std::move(*c), setup);
    sim::schedule_documented_events(s);
    install_world(s);
    return s;
}

// Runs a siege of e by AAA with `regiments` until it is taken (or `limit` days): its length.
int siege_length(int regiments, int limit = 2000) {
    const Line w;
    auto s = line_sim();
    install(s, w);
    auto& st = s.state();
    EXPECT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    sim::place_army_for_tests(st, w.mr, "AAA", "e", infantry(regiments));
    int days = 0;
    while (st.campaign.provinces.at("e").controller.empty() && days < limit) {
        s.advance(1);
        ++days;
    }
    return days;
}

}  // namespace

// --- battles (1-7) ----------------------------------------------------------------------------------

// 1-4. A battle is recorded with its two sides as they came: who held the field defends, who came
// attacks; the men engaged are those brought; every day the losses grow and the morale falls, and
// what stands plus what fell is what was engaged.
TEST(BattlesAndSieges, ABattleIsRecordedWithItsSidesLossesAndMorale) {
    BattleAtD f;
    const sim::GameState& st = f.s.state();
    ASSERT_EQ(st.battles.size(), 1u);
    const sim::Battle& b = st.battles.begin()->second;
    EXPECT_EQ(b.province, "d");
    EXPECT_EQ(b.defender, "AAA") << "it held the field first";
    EXPECT_EQ(b.attacker, "BBB");
    EXPECT_EQ(b.attacker_engaged, 3000);
    EXPECT_EQ(b.defender_engaged, 3000);
    const auto v = game::battle_view(st, f.w.mr, b.id);
    ASSERT_TRUE(v.has_value());
    EXPECT_EQ(v->attacker.tag, "BBB");
    EXPECT_EQ(v->defender.tag, "AAA");
    const int losses0 = b.attacker_losses + b.defender_losses;
    const int morale0 = v->attacker.morale_permille + v->defender.morale_permille;
    EXPECT_GT(losses0, 0) << "a day of fighting has its dead";
    f.s.advance(1);
    ASSERT_EQ(st.battles.size(), 1u);
    const sim::Battle& b2 = st.battles.begin()->second;
    const auto v2 = game::battle_view(st, f.w.mr, b2.id);
    EXPECT_GT(b2.attacker_losses + b2.defender_losses, losses0) << "losses grow";
    EXPECT_LT(v2->attacker.morale_permille + v2->defender.morale_permille, morale0) << "morale falls";
    EXPECT_EQ(v2->attacker.men + v2->attacker.losses, v2->attacker.engaged);
    EXPECT_EQ(v2->defender.men + v2->defender.losses, v2->defender.engaged);
    EXPECT_EQ(v2->day, b2.days);
    EXPECT_EQ(v2->max_days, f.w.mr.combat.max_days);
}

// 5-6. It ends: the winner stays with no battle, the loser retreats (or is destroyed), the journal
// says who won and the map finds it there; a retreating army is never drawn as fighting.
TEST(BattlesAndSieges, ABattleEndsWithAWinnerAndARetreat) {
    BattleAtD f(4, 2);
    sim::GameState& st = f.s.state();
    int days = 0;
    while (!st.battles.empty() && days < 60) {
        f.s.advance(1);
        ++days;
    }
    ASSERT_TRUE(st.battles.empty());
    EXPECT_LE(days, f.w.mr.combat.max_days);
    EXPECT_TRUE(logged(st, "battle_won", "AAA")) << "four regiments that held the field against two";
    EXPECT_EQ(game::battle_winner(st, "d"), "AAA");
    ASSERT_TRUE(st.armies.count(f.held));
    EXPECT_EQ(st.armies.at(f.held).battle, 0u);
    if (st.armies.count(f.came)) {
        EXPECT_TRUE(st.armies.at(f.came).retreating) << "the loser retreats";
        EXPECT_EQ(st.armies.at(f.came).battle, 0u);
    } else {
        EXPECT_TRUE(logged(st, "army_destroyed", "BBB"));
    }
    EXPECT_TRUE(game::battle_views(st, f.w.mr).empty()) << "an ended battle is no longer a battle";
    EXPECT_TRUE(sim::check_invariants(st).empty());
}

// 7. Several armies: two on a side from the start, a third that joins later; the men engaged count
// each as it came, and the panel lists them all.
TEST(BattlesAndSieges, BattlesWithSeveralArmies) {
    Line w;
    auto s = line_sim();
    install(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    sim::place_army_for_tests(st, w.mr, "AAA", "d", infantry(4));
    s.advance(1);
    sim::place_army_for_tests(st, w.mr, "BBB", "d", infantry(2));
    sim::place_army_for_tests(st, w.mr, "BBB", "d", infantry(1));
    s.advance(1);
    ASSERT_EQ(st.battles.size(), 1u);
    const std::uint64_t id = st.battles.begin()->first;
    EXPECT_EQ(st.battles.at(id).attackers.size(), 2u);
    EXPECT_EQ(st.battles.at(id).attacker_engaged, 3000);
    const int before = st.battles.at(id).attacker_engaged;
    const std::uint64_t late = sim::place_army_for_tests(st, w.mr, "BBB", "d", infantry(2));
    s.advance(1);
    ASSERT_TRUE(st.battles.count(id));
    EXPECT_EQ(st.battles.at(id).attackers.size(), 3u) << "it joined the battle going on";
    EXPECT_EQ(st.battles.at(id).attacker_engaged, before + 2000) << "counted as it came";
    const auto v = game::battle_view(st, w.mr, id);
    EXPECT_EQ(v->attacker.armies.size(), 3u);
    EXPECT_NE(std::find(v->attacker.armies.begin(), v->attacker.armies.end(), late), v->attacker.armies.end());
    EXPECT_EQ(v->attacker.men, men_of(st, st.battles.at(id).attackers));
}

// --- sieges (8-17) -----------------------------------------------------------------------------------

// 8. A siege goes through its stretches in order; the days left it announces are those of today's
// pace: they hold while the pace holds (the first month), and the siege can only be slower than
// announced when the besiegers' supply falls at the close of a month. With twice the garrison it is
// short enough to skip the preparation.
TEST(BattlesAndSieges, ASiegeGoesThroughItsStretches) {
    const Line w;
    auto s = line_sim();
    install(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    const int garrison = sim::garrison_of(st, w.mr, "e");
    const int regiments = (garrison + 999) / 1000;
    sim::place_army_for_tests(st, w.mr, "AAA", "e", infantry(regiments));
    s.advance(1);
    auto v = sim::siege_view(st, w.mr, "e");
    ASSERT_TRUE(v.has_value());
    EXPECT_EQ(v->phase, sim::SiegePhase::Encirclement);
    EXPECT_EQ(v->besieger, "AAA");
    EXPECT_EQ(v->holder, "BBB");
    EXPECT_EQ(v->garrison, garrison);
    EXPECT_EQ(v->besiegers, regiments * 1000);
    ASSERT_GT(v->days_left, 0);
    const int announced = v->days_left;
    std::vector<sim::SiegePhase> seen{v->phase};
    int days = 0;
    while (sim::siege_view(st, w.mr, "e") && days < 400) {
        const auto now = sim::siege_view(st, w.mr, "e");
        if (now->phase != seen.back()) seen.push_back(now->phase);
        if (days == 10) EXPECT_NEAR(now->days_left, announced - 10, 1) << "the same pace: the estimate holds";
        if (now->daily_millionths > 0) {  // P1.3.2: millionths, with what the siege carries beyond its thousandths
            const std::int64_t left = 1'000'000 - static_cast<std::int64_t>(now->progress) * 1000 - st.occupations.at("e").progress_rest;
            EXPECT_EQ(now->days_left, (left + now->daily_millionths - 1) / now->daily_millionths);
        }
        s.advance(1);
        ++days;
    }
    EXPECT_EQ(st.campaign.provinces.at("e").controller, "AAA");
    EXPECT_GE(days + 1, announced) << "never faster than announced";
    const std::vector<sim::SiegePhase> order = {sim::SiegePhase::Encirclement, sim::SiegePhase::Preparation, sim::SiegePhase::Attrition,
                                                sim::SiegePhase::Pressure, sim::SiegePhase::Breach};
    EXPECT_EQ(seen, order);
    // Twice the garrison: fast, the preparation skipped, the order kept.
    auto s2 = line_sim();
    install(s2, w);
    ASSERT_TRUE(sim::declare_war(s2.state(), w.mr, "AAA", "BBB").ok);
    sim::place_army_for_tests(s2.state(), w.mr, "AAA", "e", infantry((2 * garrison + 999) / 1000));
    std::vector<sim::SiegePhase> fast;
    for (int d = 0; d < 400 && !(d > 0 && !sim::siege_view(s2.state(), w.mr, "e")); ++d) {
        s2.advance(1);
        if (const auto now = sim::siege_view(s2.state(), w.mr, "e"); now && (fast.empty() || now->phase != fast.back())) fast.push_back(now->phase);
    }
    EXPECT_TRUE(std::is_sorted(fast.begin(), fast.end()));
    EXPECT_EQ(fast.back(), sim::SiegePhase::Breach);
    EXPECT_LT(fast.size(), order.size());
}

// 9. A prolonged siege: as many besiegers as the garrison take about twice as long as twice as
// many; starving besiegers twice as long again. Under the rule of P1.1 no siege of a capital went
// beyond about 250 days (docs/audit/MILITARY_BATTLES_SIEGES.md); P1.3.2 changed it (MILITARY_SIEGE_BALANCE.md).
TEST(BattlesAndSieges, AProlongedSiegeAndTheLimitOfThePresentRules) {
    const Line w;
    auto s = line_sim();
    install(s, w);
    const int garrison = sim::garrison_of(s.state(), w.mr, "e");
    const int at_parity = siege_length((garrison + 999) / 1000);
    const int double_force = siege_length((2 * garrison + 999) / 1000);
    EXPECT_GT(at_parity, double_force * 3 / 2);
    // The slowest pace the rule allows: at parity with no supply at all.
    const int slowest = sim::siege_daily_progress(w.mr, garrison, garrison, 0);
    ASSERT_GT(slowest, 0);
    const int longest = (1000 + slowest - 1) / slowest;
    EXPECT_GT(longest, at_parity);
    EXPECT_LT(longest, 365) << "the rule of P1.1 (siege_daily_progress, the same 120 days for every capital) cannot make a siege last a "
                               "year; the walls of P1.3.2 can (tests/test_siege_balance.cpp)";
}

// 10-11. Only a capital is fortified, with a garrison that grows with its development and a siege
// that lasts longer for it; an ordinary province is taken in the days of an occupation, no siege.
TEST(BattlesAndSieges, AFortifiedCapitalAndAnOrdinaryProvince) {
    const Line w;
    auto s = line_sim();
    install(s, w);
    auto& st = s.state();
    EXPECT_TRUE(sim::fortified(st, w.mr, "e"));
    EXPECT_FALSE(sim::fortified(st, w.mr, "d"));
    // The garrison: development x men per point, plus the extra men of the level of the walls (P1.3.2),
    // which follows the realm's development.
    const auto extra = [&] { return w.mr.sieges.fortification.extra_garrison[static_cast<std::size_t>(sim::fortification_level(st, w.mr, "e") - 1)]; };
    const int small = sim::garrison_of(st, w.mr, "e");
    EXPECT_EQ(small, st.provinces.at("e").development * w.mr.sieges.garrison_men_per_development + extra());
    st.provinces.at("e").development *= 2;
    EXPECT_EQ(sim::garrison_of(st, w.mr, "e"), st.provinces.at("e").development * w.mr.sieges.garrison_men_per_development + extra());
    EXPECT_GT(sim::garrison_of(st, w.mr, "e"), small);
    EXPECT_GT(sim::siege_daily_progress(w.mr, 2 * small, small, 1000), sim::siege_daily_progress(w.mr, 2 * small, 2 * small, 1000))
        << "the same besiegers go slower against the larger garrison";
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    sim::place_army_for_tests(st, w.mr, "AAA", "d", infantry(1));
    s.advance(1);
    ASSERT_TRUE(st.occupations.count("d"));
    EXPECT_FALSE(st.occupations.at("d").fortified);
    EXPECT_FALSE(sim::siege_view(st, w.mr, "d").has_value()) << "an open province is no siege";
    s.advance(w.mr.occupation_days);
    EXPECT_EQ(st.campaign.provinces.at("d").controller, "AAA");
}

// 12-14. A relief army suspends the siege (no progress while they fight); besiegers that leave lift
// it; a peace ends it. Each time the view of the map follows.
TEST(BattlesAndSieges, InterruptedLiftedAndEndedByPeace) {
    const Line w;
    auto s = line_sim();
    install(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    const std::uint64_t besiegers = sim::place_army_for_tests(st, w.mr, "AAA", "e", infantry(5));
    s.advance(20);
    const int progress = sim::siege_view(st, w.mr, "e")->progress;
    ASSERT_GT(progress, 0);
    sim::place_army_for_tests(st, w.mr, "BBB", "e", infantry(1));
    s.advance(1);
    ASSERT_FALSE(st.battles.empty());
    auto v = sim::siege_view(st, w.mr, "e");
    ASSERT_TRUE(v.has_value());
    EXPECT_EQ(v->phase, sim::SiegePhase::Suspended);
    EXPECT_EQ(v->daily, 0);
    EXPECT_EQ(v->days_left, -1);
    EXPECT_EQ(v->progress, progress);
    while (!st.battles.empty()) s.advance(1);
    s.advance(1);
    ASSERT_TRUE(sim::siege_view(st, w.mr, "e").has_value());
    EXPECT_GT(sim::siege_view(st, w.mr, "e")->progress, progress) << "won the relief battle: the siege goes on";
    ASSERT_TRUE(sim::disband(st, besiegers).ok);
    s.advance(1);
    EXPECT_FALSE(sim::siege_view(st, w.mr, "e").has_value()) << "the besiegers left: lifted";
    sim::place_army_for_tests(st, w.mr, "AAA", "e", infantry(5));
    s.advance(5);
    ASSERT_TRUE(sim::siege_view(st, w.mr, "e").has_value());
    ASSERT_TRUE(sim::make_peace(st, "AAA", "BBB").ok);
    s.advance(1);
    EXPECT_FALSE(sim::siege_view(st, w.mr, "e").has_value()) << "the peace ends it";
    EXPECT_TRUE(st.campaign.provinces.at("e").controller.empty());
}

// Too few besiegers: the siege stays, stalled, with no days left to announce.
TEST(BattlesAndSieges, TooFewBesiegersStall) {
    const Line w;
    auto s = line_sim();
    install(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    ASSERT_LT(1000, sim::garrison_of(st, w.mr, "e"));
    sim::place_army_for_tests(st, w.mr, "AAA", "e", infantry(1));
    s.advance(15);
    const auto v = sim::siege_view(st, w.mr, "e");
    ASSERT_TRUE(v.has_value());
    EXPECT_EQ(v->phase, sim::SiegePhase::Stalled);
    EXPECT_EQ(v->progress, 0);
    EXPECT_EQ(v->days_left, -1);
}

// 15. An owner freeing its own capital held by an enemy: a liberation (P1.2.4), never a siege.
TEST(BattlesAndSieges, FreeingOnesOwnCapitalIsNoSiege) {
    const Line w;
    auto s = line_sim();
    install(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    st.campaign.provinces.at("a").controller = "BBB";
    sim::place_army_for_tests(st, w.mr, "AAA", "a", infantry(1));
    s.advance(1);
    ASSERT_TRUE(st.occupations.count("a"));
    EXPECT_FALSE(st.occupations.at("a").fortified);
    EXPECT_FALSE(sim::siege_view(st, w.mr, "a").has_value());
    s.advance(w.mr.occupation_days);
    EXPECT_TRUE(st.campaign.provinces.at("a").controller.empty()) << "freed in the days of an occupation";
}

// 16. Saved in the middle of a siege and of a battle: the same siege, the same battle with its men
// engaged, the same checksum; a save without the men engaged (before this phase) gets them from its
// armies and its losses.
TEST(BattlesAndSieges, SavedAndLoadedDuringASiegeAndABattle) {
    auto s = world_1444();
    auto& st = s.state();
    const auto er = economy_rules();
    const auto mr = military_rules(er);
    ASSERT_TRUE(sim::declare_war(st, mr, "SAV", "VEN").ok);
    const std::string venice = st.campaign.nation("VEN")->capital;
    const int garrison = sim::garrison_of(st, mr, venice);
    sim::place_army_for_tests(st, mr, "SAV", venice, infantry((2 * garrison + 999) / 1000));
    s.advance(5);
    ASSERT_TRUE(sim::siege_view(st, mr, venice).has_value());
    // A relief army as strong as the besiegers: a battle at the walls (Venice's own army may have fought already).
    sim::place_army_for_tests(st, mr, "VEN", venice, infantry((2 * garrison + 999) / 1000));
    s.advance(1);
    ASSERT_FALSE(st.battles.empty());
    ASSERT_EQ(sim::siege_view(st, mr, venice)->phase, sim::SiegePhase::Suspended);
    const auto dir = test::temp_dir("battles_sieges_save");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "s.json", error)) << error;
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "s.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    install_world(*back);
    EXPECT_EQ(back->checksum(), s.checksum());
    const auto a = sim::siege_view(st, mr, venice), b = sim::siege_view(back->state(), mr, venice);
    ASSERT_TRUE(b.has_value());
    EXPECT_EQ(a->progress, b->progress);
    EXPECT_EQ(a->days, b->days);
    EXPECT_EQ(a->phase, b->phase);
    EXPECT_EQ(a->besiegers, b->besiegers);
    const sim::Battle& b0 = st.battles.begin()->second;
    const sim::Battle& b1 = back->state().battles.begin()->second;
    EXPECT_EQ(b0.attacker_engaged, b1.attacker_engaged);
    EXPECT_EQ(b0.defender_engaged, b1.defender_engaged);
    // Without the men engaged (a save before this phase): the men of its armies now and those lost.
    std::ifstream in(dir / "s.json");
    nlohmann::json root = nlohmann::json::parse(in);
    for (auto& bj : root["state"]["battles"]) {
        bj.erase("attacker_engaged");
        bj.erase("defender_engaged");
    }
    // Phase 2.13: a save before this phase is of format 26 at the latest (no integrity, no kind, name or time played).
    root["meta"]["format"] = 26;
    for (const char* k : {"kind", "name", "play_seconds", "integrity"}) root["meta"].erase(k);
    std::ofstream(dir / "old.json") << root.dump();
    auto old = sim::load_save(dir / "old.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(old.has_value()) << error;
    install_world(*old);
    const sim::Battle& b2 = old->state().battles.begin()->second;
    EXPECT_EQ(b2.attacker_engaged, men_of(old->state(), b2.attackers) + b2.attacker_losses);
    EXPECT_EQ(b2.defender_engaged, men_of(old->state(), b2.defenders) + b2.defender_losses);
    EXPECT_EQ(old->checksum(), s.checksum()) << "the men engaged are not in the checksum";
    // Both go on the same way.
    s.advance(20);
    back->advance(20);
    EXPECT_EQ(back->checksum(), s.checksum());
}

// 17. No siege without besiegers: every day of a campaign of battles and sieges, a siege going on
// has an army of its state standing there (or fighting there), and the map's view counts them.
TEST(BattlesAndSieges, NoSiegeWithoutBesiegers) {
    const Line w;
    auto s = line_sim();
    install(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    sim::place_army_for_tests(st, w.mr, "AAA", "e", infantry(5));
    for (int day = 0; day < 160; ++day) {
        if (day == 30) sim::place_army_for_tests(st, w.mr, "BBB", "e", infantry(3));
        if (day == 70) sim::place_army_for_tests(st, w.mr, "BBB", "e", infantry(6));
        s.advance(1);
        for (const auto& [province, o] : st.occupations) {
            if (!o.fortified) continue;
            const bool there = std::any_of(st.armies.begin(), st.armies.end(),
                                           [&](const auto& kv) { return kv.second.owner == o.tag && kv.second.province == province && !kv.second.retreating; });
            EXPECT_TRUE(there) << "day " << day << ": a siege of " << province << " with nobody besieging it";
            const auto v = sim::siege_view(st, w.mr, province);
            ASSERT_TRUE(v.has_value());
            EXPECT_TRUE(v->armies > 0 || v->phase == sim::SiegePhase::Suspended);
        }
    }
    EXPECT_TRUE(sim::check_invariants(st).empty());
}

// --- what the map draws (18-22) ----------------------------------------------------------------------

// 18. Every battle of the simulation has its marker data, in its province, and can get a full scene.
TEST(BattlesAndSieges, EveryBattleHasItsIndicator) {
    BattleAtD f;
    const sim::GameState& st = f.s.state();
    const auto views = game::battle_views(st, f.w.mr);
    ASSERT_EQ(views.size(), st.battles.size());
    for (const game::BattleView& v : views) {
        EXPECT_EQ(v.province, st.battles.at(v.id).province);
        const auto full = game::full_scenes({{"battle:" + std::to_string(v.id), true, v.attacker.men + v.defender.men}}, 6);
        EXPECT_EQ(full.size(), 1u);
    }
    // The two lines face each other across the province's point.
    const auto field = game::battle_field({2.0f}, {2.0f, 1.5f}, 3.0f);
    ASSERT_EQ(field.size(), 3u);
    EXPECT_LT(field[0].x, 0.0f);
    EXPECT_GT(field[1].x, 0.0f);
    EXPECT_GT(field[2].x, field[1].x) << "a second army of a side stands behind the first";
    EXPECT_GT(std::sin(field[0].yaw), 0.5f) << "the attackers face right";
    EXPECT_LT(std::sin(field[1].yaw), -0.5f) << "the defenders face left";
}

// 19. A siege has its scene: the city always, the camp, the engines as it advances, the breached
// walls at the breach; fewer pieces far away.
TEST(BattlesAndSieges, EverySiegeHasItsIndicatorAndItsScene) {
    const sim::MilitaryRules::Sieges::Phases ph;
    const game::WarSceneRules r;
    sim::SiegeView v;
    v.besiegers = 12'000;
    v.garrison = 6000;
    auto count = [](const game::SiegeScene& s, const std::string& c) {
        return std::count_if(s.props.begin(), s.props.end(), [&](const game::SceneProp& p) { return p.category == c; });
    };
    v.days = 3;
    v.progress = 20;
    v.phase = sim::SiegePhase::Encirclement;
    auto s = game::siege_scene(v, ph, game::MiniDetail::Near, r);
    EXPECT_EQ(count(s, "fortress"), 1);
    EXPECT_EQ(count(s, "tent"), 3) << "one tent per 4000 besiegers";
    EXPECT_EQ(count(s, "trebuchet"), 0) << "no engines while encircling";
    v.days = 30;
    v.progress = 100;
    v.phase = sim::SiegePhase::Preparation;
    EXPECT_EQ(count(game::siege_scene(v, ph, game::MiniDetail::Near, r), "trebuchet"), 1);
    v.progress = 600;
    v.phase = sim::SiegePhase::Pressure;
    s = game::siege_scene(v, ph, game::MiniDetail::Near, r);
    EXPECT_EQ(count(s, "trebuchet"), 2);
    EXPECT_EQ(count(s, "siege_tower"), 1);
    EXPECT_TRUE(s.shooting);
    EXPECT_TRUE(s.smoke);
    v.progress = 900;
    v.phase = sim::SiegePhase::Breach;
    s = game::siege_scene(v, ph, game::MiniDetail::Near, r);
    EXPECT_EQ(count(s, "fortress_breached"), 1);
    EXPECT_EQ(count(s, "fortress"), 0);
    EXPECT_EQ(s.damage, 2);
    v.phase = sim::SiegePhase::Stalled;
    s = game::siege_scene(v, ph, game::MiniDetail::Near, r);
    EXPECT_FALSE(s.shooting) << "a stalled siege keeps its engines, idle";
    EXPECT_EQ(count(s, "trebuchet"), 2);
    s = game::siege_scene(v, ph, game::MiniDetail::Far, r);
    EXPECT_EQ(s.props.size(), 2u) << "far: the city and one tent";
    // The scenery is in the manifest, with its licence, and loads.
    std::string error;
    const auto dir = test::source_dir() / "assets/armies/models";
    const auto m = game::load_model_manifest(dir / "manifest.json", error);
    ASSERT_TRUE(m.has_value()) << error;
    for (const std::string& c : game::generated_structures()) {
        const game::ModelEntry* e = m->find(c);
        ASSERT_NE(e, nullptr) << c;
        EXPECT_FALSE(e->license.empty());
        EXPECT_TRUE(game::read_gltf(dir / e->file, e->height, e->yaw_degrees, error).has_value()) << c << ": " << error;
    }
    EXPECT_GT(m->war.structure_scale, 0.0f);
}

// 20. The panels show what the simulation holds: men, losses, morale, the commander the battle
// counts; the garrison, the besiegers and the pace of a siege.
TEST(BattlesAndSieges, ThePanelsShowTheSimulationsData) {
    BattleAtD f(3, 3);
    sim::GameState& st = f.s.state();
    std::uint64_t c1 = 0, c2 = 0;
    ASSERT_TRUE(sim::hire_commander(st, f.w.er, f.w.mr, "BBB", &c1).ok);
    ASSERT_TRUE(sim::hire_commander(st, f.w.er, f.w.mr, "BBB", &c2).ok);
    st.commanders.at(c1).skill = 1;
    st.commanders.at(c2).skill = 3;
    // Commanders cannot be assigned during a battle by the rules: set as a saved game would hold them.
    const std::uint64_t second = sim::place_army_for_tests(st, f.w.mr, "BBB", "c", infantry(1));
    st.armies.at(f.came).commander = c1;
    st.commanders.at(c1).army = f.came;
    st.armies.at(second).commander = c2;
    st.commanders.at(c2).army = second;
    const sim::Battle& b = st.battles.begin()->second;
    auto v = game::battle_view(st, f.w.mr, b.id);
    ASSERT_TRUE(v.has_value());
    EXPECT_EQ(v->attacker.commander, c1) << "the second army is not in the battle";
    EXPECT_EQ(v->attacker.commander_skill, 1);
    EXPECT_EQ(v->defender.commander, 0u);
    EXPECT_EQ(v->attacker.losses, b.attacker_losses);
    EXPECT_EQ(v->defender.losses, b.defender_losses);
    EXPECT_EQ(v->attacker.men, men_of(st, b.attackers));
    std::int64_t morale = 0, full = 0;
    for (const std::uint64_t id : b.defenders)
        for (const sim::Regiment& r : st.armies.at(id).regiments) morale += r.morale, full += r.max_morale;
    EXPECT_EQ(v->defender.morale_permille, static_cast<int>(morale * 1000 / full));
    // A siege: the same numbers as the rule.
    sim::place_army_for_tests(st, f.w.mr, "AAA", "e", infantry(5));
    f.s.advance(2);
    const auto sv = sim::siege_view(st, f.w.mr, "e");
    ASSERT_TRUE(sv.has_value());
    EXPECT_EQ(sv->garrison, sim::garrison_of(st, f.w.mr, "e"));
    EXPECT_EQ(sv->besiegers, 5000);
    EXPECT_EQ(sv->daily_millionths, sim::siege_daily_millionths(f.w.mr, sv->besiegers, sv->garrison, sv->supply_permille, sv->days_at_parity));
    EXPECT_EQ(sv->daily, sv->daily_millionths / 1000);
    EXPECT_EQ(sv->level, sim::fortification_level(st, f.w.mr, "e"));
    EXPECT_EQ(sv->garrison_full, sim::full_garrison_of(st, f.w.mr, "e"));
    EXPECT_EQ(sv->garrison, sv->garrison_full - sv->garrison_losses);
    EXPECT_EQ(sv->progress, st.occupations.at("e").progress);
    EXPECT_EQ(sv->days, st.occupations.at("e").days);
}

// 21. What the map computes to draw never changes the simulation: the same campaign, once with all
// of it computed every day and once without, ends with the same checksum. The poses are bounded and
// depend on the clock and a seed only.
TEST(BattlesAndSieges, DrawingNeverChangesTheSimulation) {
    BattleAtD seen, unseen;
    sim::place_army_for_tests(seen.s.state(), seen.w.mr, "AAA", "e", infantry(5));
    sim::place_army_for_tests(unseen.s.state(), unseen.w.mr, "AAA", "e", infantry(5));
    const game::WarSceneRules r;
    for (int day = 0; day < 120; ++day) {
        const sim::GameState& st = seen.s.state();
        std::vector<game::SceneCandidate> candidates;
        for (const game::BattleView& v : game::battle_views(st, seen.w.mr)) {
            candidates.push_back({"battle:" + std::to_string(v.id), true, v.attacker.men + v.defender.men});
            (void)game::fallen_layout(v.id, game::fallen_figures(v.attacker.losses, v.attacker.engaged, 4),
                                      game::fallen_figures(v.defender.losses, v.defender.engaged, 4), r.battle_gap, 2.6f);
            for (int k = 0; k < 8; ++k) (void)game::combat_pose(k < 3, true, static_cast<float>(day) * 0.37f, static_cast<std::uint32_t>(k), 800);
        }
        for (const auto& [province, o] : st.occupations)
            if (const auto v = sim::siege_view(st, seen.w.mr, province)) (void)game::siege_scene(*v, seen.w.mr.sieges.phases, game::MiniDetail::Near, r);
        (void)game::full_scenes(candidates, 2);
        (void)game::battle_winner(st, "d");
        seen.s.advance(1);
        unseen.s.advance(1);
        ASSERT_EQ(seen.s.checksum(), unseen.s.checksum()) << "day " << day;
    }
    for (float t = 0; t < 20; t += 0.13f)
        for (const bool front : {false, true})
            for (const int morale : {100, 900}) {
                const game::FigurePose p = game::combat_pose(front, true, t, 42, morale);
                EXPECT_LE(std::abs(p.lunge), 0.45f);
                EXPECT_LE(std::abs(p.lean), 0.35f);
                const game::FigurePose q = game::combat_pose(front, true, t, 42, morale);
                EXPECT_EQ(p.lunge, q.lunge);
                EXPECT_EQ(p.lean, q.lean);
            }
    // Fallen in proportion to the losses, never more than asked.
    EXPECT_EQ(game::fallen_figures(0, 3000, 4), 0);
    EXPECT_EQ(game::fallen_figures(1500, 3000, 4), 2);
    EXPECT_EQ(game::fallen_figures(9000, 3000, 4), 4);
    EXPECT_EQ(game::fallen_layout(7, 2, 1, 3.0f, 2.0f).size(), 3u);
}

// 22. Many battles at once: only so many full scenes, the player's first, then the largest, the
// same every frame; the others keep their markers.
TEST(BattlesAndSieges, ManyBattlesAtOnce) {
    std::vector<game::SceneCandidate> c = {
        {"battle:1", false, 5000}, {"battle:2", false, 40'000}, {"battle:3", true, 2000}, {"battle:4", false, 40'000}, {"battle:5", false, 100},
    };
    const auto full = game::full_scenes(c, 3);
    ASSERT_EQ(full.size(), 3u);
    EXPECT_EQ(full[0], "battle:3") << "the player's battle first";
    EXPECT_EQ(full[1], "battle:2") << "then the largest, ties by key";
    EXPECT_EQ(full[2], "battle:4");
    std::reverse(c.begin(), c.end());
    EXPECT_EQ(game::full_scenes(c, 3), full) << "the same whatever the order";
    EXPECT_TRUE(game::full_scenes(c, 0).empty());
    // Several battles of the simulation at once: one view each.
    Line w;
    auto s = line_sim();
    install(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    for (const char* p : {"c", "d", "e"}) sim::place_army_for_tests(st, w.mr, "BBB", p, infantry(2));
    s.advance(1);
    for (const char* p : {"c", "d", "e"}) sim::place_army_for_tests(st, w.mr, "AAA", p, infantry(2));
    s.advance(1);
    const auto views = game::battle_views(st, w.mr);
    ASSERT_EQ(views.size(), 3u);
    std::set<std::string> provinces;
    for (const auto& v : views) provinces.insert(v.province);
    EXPECT_EQ(provinces.size(), 3u);
}

// The stretches of a siege are a configured reading, checked when the rules are read.
TEST(BattlesAndSieges, SiegePhasesAreConfiguredAndChecked) {
    const auto er = economy_rules();
    const auto mr = military_rules(er);
    EXPECT_EQ(mr.sieges.phases.encirclement_days, 10);
    EXPECT_EQ(mr.sieges.phases.preparation, 150);
    EXPECT_EQ(mr.sieges.phases.attrition, 500);
    EXPECT_EQ(mr.sieges.phases.pressure, 850);
    std::ifstream in(test::source_dir() / "data/rules/military.json");
    nlohmann::json j = nlohmann::json::parse(in);
    j["sieges"]["phases"]["attrition"] = 0.9;  // after the pressure: out of order
    const auto dir = test::temp_dir("siege_phases");
    std::ofstream(dir / "military.json") << j.dump();
    geo::IssueLog log;
    EXPECT_FALSE(sim::load_military_rules(dir / "military.json", log, &er).has_value());
    for (const sim::SiegePhase p : {sim::SiegePhase::Encirclement, sim::SiegePhase::Preparation, sim::SiegePhase::Attrition, sim::SiegePhase::Pressure,
                                    sim::SiegePhase::Breach, sim::SiegePhase::Stalled, sim::SiegePhase::Suspended})
        EXPECT_GT(std::string(sim::siege_phase_name(p)).size(), 3u);
}
