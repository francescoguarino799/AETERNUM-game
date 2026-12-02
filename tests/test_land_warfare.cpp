// Land warfare (docs/military.md): recruitment that takes time and money,
// armies of regiments, commanders, wars as relations, battles resolved a day at
// a time with the campaign's random streams, retreat and destruction,
// reinforcements, occupation apart from ownership, the military AI, saves.
//
// The scenario is a line of provinces a-b-c-d-e with a side road b-x-d; AAA
// holds a, b, x (capital a), BBB holds c, d, e (capital e). Links are one day of
// march: every unit marches 1 degree a day here.

#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>
#include <numbers>
#include <set>

#include <nlohmann/json.hpp>

#include "geo/geometry.hpp"
#include "sim/ai.hpp"
#include "sim/economy.hpp"
#include "sim/journal.hpp"
#include "sim/military.hpp"
#include "sim/save.hpp"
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
    EXPECT_TRUE(r.has_value()) << (log.items().empty() ? "" : log.items().front().message);
    if (!r) return {};
    for (sim::UnitType& u : r->units) u.km_per_day = kDegreeKm;  // one link a day in this scenario
    r->km_per_day = kDegreeKm;
    return *r;
}

std::shared_ptr<sim::MovementGraph> line_graph() {
    return std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_parts(
        {"a", "b", "c", "d", "e", "x"}, {{0, 0}, {0.5, 0}, {1.0, 0}, {1.5, 0}, {2.0, 0}, {1.0, 0.4}}, {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {1, 5}, {5, 3}}));
}

world::Campaign line_campaign() {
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
    c.nations = {a, b};
    for (const char* id : {"a", "b", "x"}) c.provinces[id].owner = "AAA";
    for (const char* id : {"c", "d", "e"}) c.provinces[id].owner = "BBB";
    return c;
}

sim::Simulation line_sim(const std::string& player = "AAA", std::uint64_t seed = 1444) {
    sim::Setup setup;
    setup.scenario = "test";
    setup.player = player;
    setup.seed = seed;
    return sim::Simulation(line_campaign(), setup);
}

struct Scenario {
    sim::EconomyRules er = economy_rules();
    sim::MilitaryRules mr = military_rules(er);
    std::shared_ptr<sim::MovementGraph> graph = line_graph();
};

void install(sim::Simulation& s, const Scenario& w) {
    sim::install_economy(s, w.er, nullptr);
    sim::install_military(s, w.mr, w.graph);
    for (auto& [tag, c] : s.state().countries) c.treasury = 1000 * sim::kDucat;
}

bool logged(const sim::GameState& s, const std::string& kind, const std::string& subject = "") {
    return std::any_of(s.log.begin(), s.log.end(), [&](const sim::LogEntry& e) { return e.kind == kind && (subject.empty() || e.subject == subject); });
}

// Runs day by day until no battle is left (at most `days`).
void until_battles_end(sim::Simulation& s, int days = 60) {
    for (int i = 0; i < days; ++i) {
        s.advance(1);
        if (s.state().battles.empty()) return;
    }
}

}  // namespace

TEST(LandWarfare, UnitCatalogueComesFromDataAndEveryUnitHasACost) {
    const Scenario w;
    ASSERT_NE(w.mr.unit("infantry"), nullptr);
    ASSERT_NE(w.mr.unit("cavalry"), nullptr);
    EXPECT_TRUE(w.mr.unit("infantry")->available);
    EXPECT_GT(w.mr.unit("cavalry")->attack, w.mr.unit("infantry")->attack) << "cavalry hits harder";
    ASSERT_NE(w.mr.unit("artillery"), nullptr);
    EXPECT_FALSE(w.mr.unit("artillery")->available) << "no technology in the simulation yet";
    for (const sim::UnitType& u : w.mr.units) EXPECT_NE(w.er.unit(u.id), nullptr) << u.id;
    // A unit without a price in economy.json is refused at load.
    sim::EconomyRules missing = w.er;
    missing.units.erase("cavalry");
    geo::IssueLog log;
    EXPECT_FALSE(sim::load_military_rules(test::source_dir() / "data/rules/military.json", log, &missing).has_value());
}

TEST(LandWarfare, RecruitmentChecksPaysTakesTimeAndCanBeCancelled) {
    const Scenario w;
    auto s = line_sim();
    install(s, w);
    auto& st = s.state();
    const auto& inf = *w.mr.unit("infantry");
    const auto& price = *w.er.unit("infantry");
    for (const char* id : {"a", "b", "x"}) st.provinces[id].development = 10;  // a limit of 3 regiments
    EXPECT_FALSE(sim::can_recruit(st, w.er, w.mr, "AAA", "c", "infantry").ok) << "not in another state's province";
    const auto artillery = sim::can_recruit(st, w.er, w.mr, "AAA", "a", "artillery");
    EXPECT_FALSE(artillery.ok);
    EXPECT_NE(artillery.reason.find("non disponibile"), std::string::npos);
    st.countries["AAA"].treasury = 0;
    const auto poor = sim::can_recruit(st, w.er, w.mr, "AAA", "a", "infantry");
    EXPECT_FALSE(poor.ok);
    EXPECT_NE(poor.reason.find("servono " + sim::format_money(price.recruit)), std::string::npos);
    EXPECT_NE(poor.reason.find("il tesoro ne ha 0,0"), std::string::npos);
    st.countries["AAA"].treasury = 100 * sim::kDucat;
    st.campaign.provinces["b"].controller = "BBB";
    EXPECT_FALSE(sim::can_recruit(st, w.er, w.mr, "AAA", "b", "infantry").ok) << "not in an occupied province";
    st.campaign.provinces["b"].controller.clear();

    std::uint64_t training = 0;
    ASSERT_TRUE(sim::recruit(st, w.er, w.mr, "AAA", "a", "infantry", &training).ok);
    EXPECT_EQ(st.countries["AAA"].treasury, 100 * sim::kDucat - price.recruit) << "paid at the start";
    EXPECT_TRUE(st.armies.empty()) << "no army appears by pressing a button";
    EXPECT_EQ(sim::regiments_in_training(st, "AAA"), 1);
    s.advance(inf.training_days - 1);
    EXPECT_TRUE(s.state().armies.empty()) << "one day before the end of the training";
    s.advance(1);
    ASSERT_EQ(s.state().armies.size(), 1u);
    const sim::Army& army = s.state().armies.begin()->second;
    EXPECT_EQ(army.province, "a");
    ASSERT_EQ(army.regiments.size(), 1u);
    EXPECT_EQ(army.regiments[0].men, inf.men);
    EXPECT_EQ(army.regiments[0].morale, inf.morale);
    EXPECT_TRUE(logged(s.state(), "recruit_done", "AAA"));
    // The limit counts the regiments in training; a cancelled training gives back half.
    while (sim::can_recruit(s.state(), w.er, w.mr, "AAA", "a", "infantry").ok) ASSERT_TRUE(sim::recruit(s.state(), w.er, w.mr, "AAA", "a", "infantry").ok);
    EXPECT_NE(sim::can_recruit(s.state(), w.er, w.mr, "AAA", "a", "infantry").reason.find("limite"), std::string::npos);
    EXPECT_EQ(sim::regiments_of(s.state(), "AAA") + sim::regiments_in_training(s.state(), "AAA"), sim::regiment_limit(s.state(), w.er, "AAA"));
    EXPECT_EQ(sim::regiment_limit(s.state(), w.er, "AAA"), 3);
    ASSERT_EQ(s.state().recruitments.size(), 2u);
    const std::uint64_t last = s.state().recruitments.rbegin()->first;
    const sim::Money before = s.state().countries.at("AAA").treasury;
    ASSERT_TRUE(sim::cancel_recruitment(s.state(), w.er, last).ok);
    EXPECT_EQ(s.state().countries.at("AAA").treasury, before + price.recruit * w.er.recruitment_refund_permille / 1000);
    EXPECT_EQ(s.state().recruitments.size(), 1u);
    EXPECT_TRUE(logged(s.state(), "recruit_cancelled", "AAA"));
    EXPECT_FALSE(sim::cancel_recruitment(s.state(), w.er, last).ok) << "only once";
}

TEST(LandWarfare, UpkeepByTypeAndCommandersIsPaidOnceAMonth) {
    const Scenario w;
    auto s = line_sim();
    install(s, w);
    auto& st = s.state();
    sim::place_army_for_tests(st, w.mr, "AAA", "a", {"infantry", "infantry", "cavalry"});
    std::uint64_t commander = 0;
    ASSERT_TRUE(sim::hire_commander(st, w.er, w.mr, "AAA", &commander).ok);
    const sim::Money expected = 2 * w.er.unit("infantry")->upkeep_monthly + w.er.unit("cavalry")->upkeep_monthly + w.er.commander_upkeep_monthly;
    const sim::Ledger l = sim::forecast(st, w.er, "AAA");
    EXPECT_EQ(l.military, expected);
    EXPECT_EQ(sim::military_upkeep(st, w.er, "AAA"), expected);
    const sim::Money before = st.countries["AAA"].treasury;
    s.advance(31);
    EXPECT_EQ(s.state().countries.at("AAA").treasury, before + l.balance()) << "charged once, with the accounts";
    EXPECT_EQ(s.state().countries.at("AAA").last_month.military, expected);
}

TEST(LandWarfare, SplitMergeAndDetachKeepEveryRegimentOnce) {
    const Scenario w;
    auto s = line_sim();
    install(s, w);
    auto& st = s.state();
    const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "a", {"infantry", "infantry", "cavalry", "infantry"});
    auto all_regiments = [&] {
        std::multiset<std::uint64_t> ids;
        for (const auto& [id, a] : st.armies)
            for (const sim::Regiment& r : a.regiments) ids.insert(r.id);
        return ids;
    };
    const auto before = all_regiments();
    std::uint64_t part = 0;
    ASSERT_TRUE(sim::split_army(st, army, &part).ok);
    EXPECT_EQ(st.armies.at(army).regiments.size(), 2u);
    EXPECT_EQ(st.armies.at(part).regiments.size(), 2u);
    EXPECT_EQ(st.armies.at(part).province, "a");
    EXPECT_EQ(st.armies.at(part).owner, "AAA");
    EXPECT_EQ(all_regiments(), before) << "nothing duplicated, nothing lost";
    // The cavalry left with the second half: the infantry half marches at infantry speed.
    std::uint64_t commander = 0;
    ASSERT_TRUE(sim::hire_commander(st, w.er, w.mr, "AAA", &commander).ok);
    ASSERT_TRUE(sim::assign_commander(st, commander, part).ok);
    ASSERT_TRUE(sim::merge_armies(st, army, part).ok);
    EXPECT_FALSE(st.armies.count(part));
    EXPECT_EQ(st.armies.at(army).regiments.size(), 4u);
    EXPECT_EQ(st.armies.at(army).commander, commander) << "the commander goes with the merged regiments";
    EXPECT_EQ(st.commanders.at(commander).army, army);
    EXPECT_EQ(all_regiments(), before);
    const std::uint64_t far = sim::place_army_for_tests(st, w.mr, "AAA", "b", {"infantry"});
    EXPECT_FALSE(sim::merge_armies(st, army, far).ok) << "not in the same province";
    const std::uint64_t foreign = sim::place_army_for_tests(st, w.mr, "BBB", "a", {"infantry"});
    EXPECT_FALSE(sim::merge_armies(st, army, foreign).ok) << "not of another state";
    const std::uint64_t one = st.armies.at(army).regiments.front().id;
    std::uint64_t alone = 0;
    ASSERT_TRUE(sim::detach_regiment(st, army, one, &alone).ok);
    EXPECT_EQ(st.armies.at(alone).regiments.size(), 1u);
    EXPECT_EQ(st.armies.at(alone).regiments[0].id, one);
    EXPECT_EQ(st.armies.at(army).regiments.size(), 3u);
}

TEST(LandWarfare, CommandersAreGeneratedByRuleAndAssignedOnce) {
    const Scenario w;
    auto s = line_sim();
    install(s, w);
    auto& st = s.state();
    st.countries["AAA"].treasury = 0;
    EXPECT_FALSE(sim::can_hire_commander(st, w.er, "AAA").ok);
    st.countries["AAA"].treasury = 100 * sim::kDucat;
    std::uint64_t c1 = 0;
    ASSERT_TRUE(sim::hire_commander(st, w.er, w.mr, "AAA", &c1).ok);
    EXPECT_EQ(st.countries["AAA"].treasury, 100 * sim::kDucat - w.er.commander_hire_cost);
    const sim::Commander& c = st.commanders.at(c1);
    EXPECT_FALSE(c.historical) << "the 1444 dataset documents no commander: never presented as historical";
    EXPECT_NE(c.name.find("generato"), std::string::npos);
    EXPECT_GE(c.skill, w.mr.commander_skill_min);
    EXPECT_LE(c.skill, w.mr.commander_skill_max);
    // Same seed, same commander.
    auto s2 = line_sim();
    install(s2, w);
    std::uint64_t again = 0;
    ASSERT_TRUE(sim::hire_commander(s2.state(), w.er, w.mr, "AAA", &again).ok);
    EXPECT_EQ(s2.state().commanders.at(again).skill, c.skill);
    const std::uint64_t a1 = sim::place_army_for_tests(st, w.mr, "AAA", "a", {"infantry"});
    const std::uint64_t a2 = sim::place_army_for_tests(st, w.mr, "AAA", "b", {"infantry"});
    const std::uint64_t foreign = sim::place_army_for_tests(st, w.mr, "BBB", "e", {"infantry"});
    EXPECT_FALSE(sim::assign_commander(st, c1, foreign).ok) << "a commander serves his own state";
    ASSERT_TRUE(sim::assign_commander(st, c1, a1).ok);
    EXPECT_FALSE(sim::assign_commander(st, c1, a2).ok) << "one army at a time";
    ASSERT_TRUE(sim::remove_commander(st, a1).ok);
    EXPECT_EQ(st.commanders.at(c1).army, 0u);
    ASSERT_TRUE(sim::assign_commander(st, c1, a2).ok);
    // A commander adds to the power of the army.
    const sim::Army& led = st.armies.at(a2);
    const sim::Army& plain = st.armies.at(a1);
    EXPECT_GE(sim::army_power(st, w.mr, led, false), sim::army_power(st, w.mr, plain, false));
}

TEST(LandWarfare, NoBattleWithoutAWar) {
    const Scenario w;
    auto s = line_sim();
    install(s, w);
    auto& st = s.state();
    const std::uint64_t stray = sim::place_army_for_tests(st, w.mr, "AAA", "c", {"infantry", "infantry"});
    sim::place_army_for_tests(st, w.mr, "BBB", "c", {"infantry", "infantry"});
    EXPECT_FALSE(sim::can_enter(st, w.mr, "AAA", "d")) << "no access to a state at peace";
    s.advance(10);
    EXPECT_TRUE(s.state().battles.empty()) << "armies of states at peace do not fight";
    EXPECT_FALSE(logged(s.state(), "battle_started"));
    // P1.2.3: at peace in BBB's lands, AAA's army went home (forced return), fighting no one.
    EXPECT_EQ(s.state().armies.at(stray).province, "b");
    ASSERT_TRUE(sim::declare_war(s.state(), w.mr, "AAA", "BBB").ok);
    EXPECT_TRUE(sim::at_war(s.state(), "BBB", "AAA"));
    EXPECT_TRUE(sim::can_enter(s.state(), w.mr, "AAA", "d")) << "at war, the enemy's lands are open";
    EXPECT_FALSE(sim::declare_war(s.state(), w.mr, "AAA", "BBB").ok) << "already at war";
    sim::place_army_for_tests(st, w.mr, "AAA", "c", {"infantry", "infantry"});
    s.advance(1);
    EXPECT_EQ(s.state().battles.size(), 1u);
    EXPECT_TRUE(logged(s.state(), "battle_started", "AAA"));
    // A white peace ends it at once.
    ASSERT_TRUE(sim::make_peace(s.state(), "AAA", "BBB").ok);
    EXPECT_TRUE(s.state().battles.empty());
    for (const auto& [id, a] : s.state().armies) EXPECT_EQ(a.battle, 0u);
    // Allies cannot be attacked.
    s.state().campaign.relations.push_back({"alliance", "AAA", "BBB", "1444", "draft", "low", "test"});
    EXPECT_FALSE(sim::can_declare_war(s.state(), w.mr, "AAA", "BBB").ok);
}

TEST(LandWarfare, BattleTakesDaysCostsMenAndMoraleAndEndsWithARetreat) {
    const Scenario w;
    auto s = line_sim();
    install(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    const std::uint64_t big = sim::place_army_for_tests(st, w.mr, "AAA", "c", {"infantry", "infantry", "infantry", "infantry", "infantry", "infantry"});
    const std::uint64_t small = sim::place_army_for_tests(st, w.mr, "BBB", "c", {"infantry", "infantry"});
    s.advance(1);
    ASSERT_EQ(s.state().battles.size(), 1u);
    const sim::Battle b = s.state().battles.begin()->second;
    EXPECT_EQ(b.days, 1) << "one round a day";
    EXPECT_LT(s.state().armies.at(small).men(), 2000);
    EXPECT_LT(s.state().armies.at(small).regiments[0].morale, s.state().armies.at(small).regiments[0].max_morale);
    EXPECT_FALSE(s.state().armies.at(big).moving());
    until_battles_end(s);
    ASSERT_TRUE(s.state().battles.empty());
    EXPECT_TRUE(logged(s.state(), "battle_won", "AAA"));
    EXPECT_TRUE(logged(s.state(), "battle_lost", "BBB"));
    ASSERT_TRUE(s.state().armies.count(big));
    EXPECT_LT(s.state().armies.at(big).men(), 6000) << "the winner lost men too";
    EXPECT_EQ(s.state().armies.at(big).province, "c");
    if (s.state().armies.count(small)) {
        const sim::Army& loser = s.state().armies.at(small);
        EXPECT_TRUE(loser.retreating || loser.province != "c") << "the loser leaves the field";
        EXPECT_NE(loser.order.destination, "c");
        s.advance(5);
        EXPECT_NE(s.state().armies.at(small).province, "c");
        EXPECT_FALSE(s.state().armies.at(small).retreating) << "the retreat ends on arrival";
    } else {
        EXPECT_TRUE(logged(s.state(), "army_destroyed", "BBB"));
    }
    // The player is told: a won battle is news, a lost one a warning (for BBB when it plays).
    const auto told = sim::notices(s.state());
    EXPECT_TRUE(std::any_of(told.begin(), told.end(), [](const sim::Notice& n) { return n.kind == "battle_won" && n.own; }));
}

TEST(LandWarfare, NumbersMatterButMoraleCompositionAndCommandDecide) {
    const Scenario w;
    auto battle = [&](bool tired_infantry) {
        auto s = line_sim();
        install(s, w);
        auto& st = s.state();
        EXPECT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
        const std::uint64_t riders = sim::place_army_for_tests(st, w.mr, "AAA", "c", {"cavalry", "cavalry", "cavalry"});
        std::uint64_t commander = 0;
        EXPECT_TRUE(sim::hire_commander(st, w.er, w.mr, "AAA", &commander).ok);
        st.commanders.at(commander).skill = w.mr.commander_skill_max;
        EXPECT_TRUE(sim::assign_commander(st, commander, riders).ok);
        const std::uint64_t foot = sim::place_army_for_tests(st, w.mr, "BBB", "c", {"infantry", "infantry", "infantry", "infantry", "infantry"});
        if (tired_infantry)
            for (sim::Regiment& r : st.armies.at(foot).regiments) r.morale = r.max_morale / 4;
        until_battles_end(s);
        return logged(s.state(), "battle_won", "AAA");
    };
    EXPECT_TRUE(battle(true)) << "3000 well-led horse beat 5000 tired foot";
    // And the larger side does win an even fight of fresh troops of the same kind.
    auto s = line_sim();
    install(s, w);
    ASSERT_TRUE(sim::declare_war(s.state(), w.mr, "AAA", "BBB").ok);
    sim::place_army_for_tests(s.state(), w.mr, "AAA", "c", {"infantry", "infantry"});
    sim::place_army_for_tests(s.state(), w.mr, "BBB", "c", {"infantry", "infantry", "infantry", "infantry", "infantry", "infantry"});
    until_battles_end(s);
    EXPECT_TRUE(logged(s.state(), "battle_won", "BBB"));
}

TEST(LandWarfare, BattlesAreReproducibleWithTheCampaignSeed) {
    const Scenario w;
    auto run = [&](std::uint64_t seed) {
        auto s = line_sim("AAA", seed);
        install(s, w);
        EXPECT_TRUE(sim::declare_war(s.state(), w.mr, "AAA", "BBB").ok);
        sim::place_army_for_tests(s.state(), w.mr, "AAA", "c", {"infantry", "infantry", "infantry"});
        sim::place_army_for_tests(s.state(), w.mr, "BBB", "c", {"infantry", "infantry", "infantry"});
        until_battles_end(s);
        s.advance(10);
        return s.checksum();
    };
    EXPECT_EQ(run(7), run(7)) << "same seed, same battle";
}

TEST(LandWarfare, ABeatenArmyWithNowhereToGoIsDestroyed) {
    const Scenario w;
    auto s = line_sim();
    install(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    // BBB's army at e: its only neighbour d is held by a strong AAA army.
    sim::place_army_for_tests(st, w.mr, "AAA", "d", {"infantry", "infantry", "infantry", "infantry"});
    const std::uint64_t trapped = sim::place_army_for_tests(st, w.mr, "BBB", "e", {"infantry"});
    for (sim::Regiment& r : st.armies.at(trapped).regiments) r.morale = r.max_morale / 10;
    sim::place_army_for_tests(st, w.mr, "AAA", "e", {"infantry", "infantry", "infantry"});
    until_battles_end(s);
    EXPECT_FALSE(s.state().armies.count(trapped)) << "no way out, no army";
    EXPECT_TRUE(logged(s.state(), "army_destroyed", "BBB"));
    s.advance(400);
    EXPECT_EQ(sim::regiments_of(s.state(), "BBB"), 0) << "a destroyed army does not come back by itself";
}

TEST(LandWarfare, ReinforcementsAndMoraleRecoveryCostAndTakeTime) {
    const Scenario w;
    auto s = line_sim();
    install(s, w);
    auto& st = s.state();
    const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "a", {"infantry", "infantry"});
    for (sim::Regiment& r : st.armies.at(army).regiments) {
        r.men = r.max_men / 2;
        r.morale = 0;
    }
    const sim::Ledger l = sim::forecast(st, w.er, "AAA");
    const int share = static_cast<int>(1000 * w.er.reinforcement_monthly_permille / 1000);
    EXPECT_EQ(l.reinforcement, 2 * (w.er.unit("infantry")->recruit * share / 1000) * w.er.reinforcement_cost_permille / 1000);
    const sim::Money before = st.countries["AAA"].treasury;
    s.advance(31);
    const sim::Army& a = s.state().armies.at(army);
    EXPECT_EQ(a.regiments[0].men, 500 + share) << "a tenth of full strength a month";
    EXPECT_EQ(s.state().countries.at("AAA").treasury, before + l.balance()) << "the men are paid with the accounts";
    EXPECT_GT(a.regiments[0].morale, 0);
    EXPECT_LE(a.regiments[0].morale, a.regiments[0].max_morale * w.mr.morale_recovery / 1000 * w.mr.war.city_morale / 1000) << "at most a month's recovery, in a whole city (E4.5)";
    // No reinforcement abroad, nor when the treasury cannot pay.
    s.state().armies.at(army).province = "c";
    EXPECT_EQ(sim::forecast(s.state(), w.er, "AAA").reinforcement, 0);
    s.state().armies.at(army).province = "a";
    s.state().countries["AAA"].treasury = -1000 * sim::kDucat;
    const int men = s.state().armies.at(army).regiments[0].men;
    s.advance(29);
    EXPECT_EQ(s.state().armies.at(army).regiments[0].men, men);
    EXPECT_EQ(s.state().countries.at("AAA").last_month.reinforcement, 0);
}

TEST(LandWarfare, OccupationIsNotOwnershipAndPeaceGivesItBack) {
    const Scenario w;
    auto s = line_sim();
    install(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    sim::place_army_for_tests(st, w.mr, "AAA", "d", {"infantry", "infantry"});
    const std::uint64_t at_capital = sim::place_army_for_tests(st, w.mr, "AAA", "e", {"infantry"});
    (void)at_capital;
    s.advance(w.mr.occupation_days - 1);
    EXPECT_TRUE(s.state().campaign.provinces.at("d").controller.empty()) << "not before the days of the rule";
    s.advance(1);
    EXPECT_EQ(s.state().campaign.provinces.at("d").controller, "AAA");
    EXPECT_EQ(s.state().campaign.provinces.at("d").owner, "BBB") << "occupied, still owned by BBB";
    // P1.1: a capital is taken by a siege, not by the days of an occupation (tests/test_sieges.cpp).
    EXPECT_TRUE(s.state().campaign.provinces.at("e").controller.empty()) << "a capital is not taken in the days of an occupation";
    EXPECT_TRUE(sim::occupiable(s.state(), w.mr, "e"));
    EXPECT_TRUE(sim::fortified(s.state(), w.mr, "e"));
    EXPECT_TRUE(sim::occupiable(s.state(), w.mr, "d"));
    EXPECT_FALSE(sim::fortified(s.state(), w.mr, "d"));
    EXPECT_TRUE(logged(s.state(), "province_occupied", "BBB"));
    EXPECT_FALSE(sim::can_recruit(s.state(), w.er, w.mr, "BBB", "d", "infantry").ok) << "the owner cannot recruit in an occupied province";
    ASSERT_TRUE(sim::make_peace(s.state(), "AAA", "BBB").ok);
    EXPECT_TRUE(s.state().campaign.provinces.at("d").controller.empty()) << "a white peace gives the province back";
}

TEST(LandWarfare, TheOwnerLiberatesAnOccupiedProvince) {
    const Scenario w;
    auto s = line_sim();
    install(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    st.campaign.provinces["d"].controller = "AAA";
    sim::place_army_for_tests(st, w.mr, "BBB", "d", {"infantry"});
    s.advance(w.mr.occupation_days);
    EXPECT_TRUE(s.state().campaign.provinces.at("d").controller.empty());
    EXPECT_TRUE(logged(s.state(), "liberated", "BBB"));
}

TEST(LandWarfare, MilitaryAiRecruitsWhatItCanPayAndFights) {
    const Scenario w;
    auto s = line_sim("AAA");
    install(s, w);
    sim::install_military_ai(s, w.er, w.mr, w.graph);
    auto& st = s.state();
    // Development so that BBB may raise a few regiments and pay them.
    for (const char* id : {"c", "d", "e"}) st.provinces[id].development = 12;
    st.countries["BBB"].treasury = 1000 * sim::kDucat;
    st.countries["AAA"].treasury = 1000 * sim::kDucat;
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    s.advance(31);
    EXPECT_GT(sim::regiments_in_training(s.state(), "BBB") + sim::regiments_of(s.state(), "BBB"), 0) << "at war, BBB recruits";
    EXPECT_EQ(sim::regiments_in_training(s.state(), "AAA") + sim::regiments_of(s.state(), "AAA"), 0) << "the player's state is left alone";
    s.advance(240);
    // Its army marched against the enemy: it stands in AAA's lands or has fought there.
    bool abroad = false;
    for (const auto& [id, a] : s.state().armies)
        if (a.owner == "BBB" && s.state().campaign.provinces.at(a.province).owner == "AAA") abroad = true;
    EXPECT_TRUE(abroad || logged(s.state(), "occupied", "BBB")) << "the AI fights the war it is in";
    // A poor state does not recruit: the accounts must stay positive with the new upkeep.
    auto poor = line_sim("AAA");
    install(poor, w);
    sim::install_military_ai(poor, w.er, w.mr, w.graph);
    poor.state().countries["BBB"].treasury = 0;
    ASSERT_TRUE(sim::declare_war(poor.state(), w.mr, "AAA", "BBB").ok);
    poor.advance(31);
    EXPECT_EQ(sim::regiments_in_training(poor.state(), "BBB"), 0);
    EXPECT_GE(poor.state().countries.at("BBB").treasury, 0);
}

TEST(LandWarfare, SavesKeepTrainingArmiesCommandersBattlesAndOccupation) {
    const Scenario w;
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    ASSERT_TRUE(c.has_value());
    // A real scenario (load_save rebuilds from data/campaigns) with this test's graph rules.
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    sim::Simulation s(std::move(*c), setup);
    sim::install_core_rules(s);
    sim::install_economy(s, w.er, nullptr);
    auto graph = std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_parts({"venezia", "padova", "verona"}, {{12.3, 45.4}, {11.9, 45.4}, {11.0, 45.4}},
                                                                                      {{0, 1}, {1, 2}}));
    sim::install_military(s, w.mr, graph);
    auto& st = s.state();
    st.countries["VEN"].treasury = 500 * sim::kDucat;
    st.countries["MIL"].treasury = 500 * sim::kDucat;
    ASSERT_TRUE(sim::recruit(st, w.er, w.mr, "VEN", "venezia", "cavalry").ok);
    std::uint64_t commander = 0;
    ASSERT_TRUE(sim::hire_commander(st, w.er, w.mr, "VEN", &commander).ok);
    const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "VEN", "verona", {"infantry", "infantry"});
    ASSERT_TRUE(sim::assign_commander(st, commander, army).ok);
    ASSERT_TRUE(sim::declare_war(st, w.mr, "VEN", "MIL").ok);
    sim::place_army_for_tests(st, w.mr, "MIL", "verona", {"infantry", "infantry"});
    st.occupations["padova"] = {"MIL", 7};
    s.advance(1);  // the battle starts
    ASSERT_EQ(s.state().battles.size(), 1u);
    const auto dir = test::temp_dir("land_warfare_save");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "guerra.json", error)) << error;
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "guerra.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    EXPECT_TRUE(warnings.empty()) << (warnings.empty() ? "" : warnings.front());
    EXPECT_EQ(back->checksum(), s.checksum());
    EXPECT_EQ(back->state().recruitments.size(), s.state().recruitments.size());
    EXPECT_EQ(back->state().commanders.at(commander).army, army);
    EXPECT_EQ(back->state().battles.size(), 1u);
    EXPECT_EQ(back->state().armies.at(army).regiments.size(), 2u);
    EXPECT_EQ(back->state().armies.at(army).regiments[0].morale, s.state().armies.at(army).regiments[0].morale);
    sim::install_core_rules(*back);
    sim::install_economy(*back, w.er, nullptr);
    sim::install_military(*back, w.mr, graph);
    s.advance(120);
    back->advance(120);
    EXPECT_EQ(back->checksum(), s.checksum()) << "the battle, the training and the march go on the same";
}

TEST(LandWarfare, SavesOfFormatThreeBecomeInfantry) {
    const Scenario w;
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    ASSERT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    sim::Simulation s(std::move(*c), setup);
    sim::install_economy(s, w.er, nullptr);
    sim::place_army_for_tests(s.state(), w.mr, "VEN", "venezia", {"infantry", "infantry", "infantry"});
    const auto dir = test::temp_dir("land_warfare_v3");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "v4.json", error)) << error;
    // Rewrite it as format 3 wrote it: an army had a number of regiments.
    nlohmann::json j;
    {
        std::ifstream in(dir / "v4.json");
        in >> j;
    }
    j["meta"]["format"] = 3;
    for (nlohmann::json& a : j["state"]["armies"]) a["regiments"] = static_cast<int>(a["regiments"].size());
    for (const char* key : {"next_regiment_id", "recruitments", "next_recruitment_id", "commanders", "next_commander_id", "battles", "next_battle_id", "occupations"})
        j["state"].erase(key);
    test::write_file(dir / "v3.json", j.dump());
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "v3.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    ASSERT_FALSE(warnings.empty());
    EXPECT_NE(warnings.front().find("formato 3"), std::string::npos);
    ASSERT_EQ(back->state().armies.size(), 1u);
    sim::install_military(*back, w.mr, line_graph());
    const sim::Army& a = back->state().armies.begin()->second;
    ASSERT_EQ(a.regiments.size(), 3u);
    for (const sim::Regiment& r : a.regiments) {
        EXPECT_EQ(r.type, "infantry");
        EXPECT_EQ(r.men, w.mr.unit("infantry")->men);
        EXPECT_EQ(r.morale, w.mr.unit("infantry")->morale);
    }
}
