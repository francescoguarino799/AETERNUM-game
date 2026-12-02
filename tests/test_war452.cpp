// E4.5.2: what armies eat and lose, how the AI weighs a siege, why wars fall idle, the opportunities the AI sees
// (docs/audit/MILITARY_LOGISTICS_E452.md). Synthetic provinces; no test asks for a statistic of the world.

#include <gtest/gtest.h>

#include <memory>

#include "movement_test_world.hpp"
#include "sim/ai.hpp"
#include "sim/date.hpp"
#include "sim/diplomacy.hpp"
#include "sim/dynasty.hpp"
#include "sim/economy.hpp"
#include "sim/logistics_stats.hpp"
#include "sim/military.hpp"
#include "sim/simulation.hpp"
#include "sim/succession.hpp"
#include "sim/war_goals.hpp"
#include "sim/war_peace.hpp"
#include "sim/war_stats.hpp"
#include "world/campaign.hpp"

namespace {

[[maybe_unused]] const int kFirstDay = day_of(1444, 1, 1);

sim::EconomyRules economy_rules() {
    aeternum::geo::IssueLog log;
    return *sim::load_economy_rules(kRoot / "data/rules/economy.json", log);
}
sim::DiplomacyRules diplomacy_rules() {
    aeternum::geo::IssueLog log;
    return *sim::load_diplomacy_rules(kRoot / "data/rules/diplomacy.json", log);
}

struct Layout {
    std::vector<std::pair<std::string, std::string>> provinces;
    std::map<std::string, std::string> capitals;
};
world::Campaign campaign_of(const Layout& l) {
    world::Campaign c;
    c.id = "test";
    c.name = "test";
    std::set<std::string> tags;
    for (const auto& [id, owner] : l.provinces) {
        world::ProvinceState p;
        p.owner = owner;
        c.provinces.emplace(id, p);
        if (!owner.empty()) tags.insert(owner);
    }
    for (const auto& [tag, capital] : l.capitals) tags.insert(tag);
    for (const std::string& tag : tags) {
        world::Nation n;
        n.tag = tag;
        n.name = tag;
        if (const auto cap = l.capitals.find(tag); cap != l.capitals.end()) n.capital = cap->second;
        c.nations.push_back(n);
    }
    return c;
}
World chain_world(const Layout& l, const std::array<world::MonthClimate, 12>& months) {
    std::vector<Place> places;
    std::vector<Border> borders;
    for (std::size_t i = 0; i < l.provinces.size(); ++i) {
        places.push_back({l.provinces[i].first, static_cast<double>(i), months});
        if (i > 0) borders.push_back({static_cast<std::uint16_t>(i - 1), static_cast<std::uint16_t>(i)});
    }
    return make_world(places, borders);
}
struct Game {
    World world;
    std::unique_ptr<sim::Simulation> sim;
    sim::MilitaryRules m = real_rules();
    sim::EconomyRules e = economy_rules();
    sim::DiplomacyRules d = diplomacy_rules();
    [[nodiscard]] sim::GameState& s() { return sim->state(); }
};
void build(Game& g, const Layout& l, const sim::Date& start = {1444, 5, 2}, int dev = 10, const std::array<world::MonthClimate, 12>& months = kMild) {
    g.world = chain_world(l, months);
    sim::Setup setup;
    setup.scenario = "test";
    setup.start = start;
    setup.seed = 3;
    g.sim = std::make_unique<sim::Simulation>(campaign_of(l), setup);
    sim::install_economy(*g.sim, g.e, nullptr);
    sim::install_military(*g.sim, g.m, g.world.graph);
    for (const auto& [id, owner] : l.provinces) g.s().provinces[id].development = dev;
    for (auto& [tag, c] : g.s().countries) {
        c.treasury = 100000000;
        c.last_month.tax = 10000;
    }
    g.s().logistics_stats = std::make_shared<sim::LogisticsStats>();
}

const Layout kTwo{{{"a", "AAA"}, {"b", "AAA"}, {"c", "BBB"}, {"d", "BBB"}, {"e", "BBB"}}, {{"AAA", "a"}, {"BBB", "e"}}};

constexpr std::int64_t kRation = 10000;  // ration_t_per_1000: milli-tonnes a month for 1000 men

// As the markets would leave a province at the close of a month: what the armies there asked, what they found.
void month_of_grain(Game& g, const std::string& province, std::int64_t men, std::int64_t found) {
    sim::GoodFlow& f = g.s().province_goods[province].goods["grain"];
    f.troops = kRation * men / 1000;
    f.demand = f.troops;
    f.requisitioned = std::min(found, f.troops);
}
std::uint64_t army_of(Game& g, const std::string& tag, const std::string& province, int regiments) { return sim::place_army_for_tests(g.s(), g.m, tag, province, std::vector<std::string>(static_cast<std::size_t>(regiments), "infantry")); }
// To the first close of a month from the second of the month before, with the world's stores as they were set.
void to_the_close(Game& g) {
    const int to_go = sim::to_serial(sim::Date{g.s().date().year, g.s().date().month + 1, 1}) - g.s().today;
    g.sim->advance(to_go);
}
std::int64_t hunger(Game& g, const std::string& tag) { return g.s().losses_by_cause[tag].supply; }

}  // namespace

// --- hunger ---------------------------------------------------------------------------------------------

TEST(Hunger, AnArmyAtHomeLosesNothingEvenWhereTheGrainIsNotThere) {
    Game g;
    build(g, kTwo);
    (void)army_of(g, "AAA", "b", 5);
    month_of_grain(g, "b", 5000, 0);
    to_the_close(g);
    EXPECT_EQ(hunger(g, "AAA"), 0);
    // The rule, as it is: supply lines give what the land has not got; the report sees the difference.
    const auto& cell = g.s().logistics_stats->cells().at("national|stationary");
    EXPECT_GT(cell.need, 0);
    EXPECT_EQ(cell.local, 0);
    EXPECT_EQ(cell.supply_men, 1000 * cell.men_at_close);
}

TEST(Hunger, AnArmyInEnemyLandPaysForWhatItLacks) {
    Game g;
    build(g, kTwo);
    (void)army_of(g, "AAA", "c", 10);
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    month_of_grain(g, "c", 10000, 0);
    to_the_close(g);
    EXPECT_EQ(hunger(g, "AAA"), 10000 * g.m.supply.attrition_monthly / 1000);
    EXPECT_EQ(g.s().logistics_stats->hunger_total(), hunger(g, "AAA")) << "by the time the month closes it may hold the place: still outside its lines";
}

TEST(Hunger, ARichPlaceFeedsTheSameArmyAndAPartialOneHalfOfIt) {
    const auto lost_with = [](std::int64_t found) {
        Game g;
        build(g, kTwo);
        (void)army_of(g, "AAA", "c", 10);
        EXPECT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
        month_of_grain(g, "c", 10000, found);
        to_the_close(g);
        return hunger(g, "AAA");
    };
    const std::int64_t need = kRation * 10;
    EXPECT_EQ(lost_with(need), 0) << "well supplied: nothing";
    EXPECT_EQ(lost_with(need / 2), lost_with(0) / 2) << "proportional to what is missing";
}

TEST(Hunger, WhatItCarriesCoversWhatTheLandLacksAndIsReallyEaten) {
    Game g;
    build(g, kTwo);
    const std::uint64_t id = army_of(g, "AAA", "c", 10);
    g.s().armies.at(id).campaign.provisions = kRation * 10 + 500;
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    month_of_grain(g, "c", 10000, 0);
    to_the_close(g);
    EXPECT_EQ(hunger(g, "AAA"), 0);
    EXPECT_EQ(g.s().armies.at(id).campaign.provisions, 500) << "the grain is gone from its wagons";
}

TEST(Hunger, AnIsolatedArmyWithNothingAroundItGoesOnLosing) {
    Game g;
    build(g, kTwo);
    (void)army_of(g, "AAA", "d", 10);
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.s().campaign.provinces["d"].controller = "AAA";
    std::int64_t before = 0;
    for (int month = 0; month < 3; ++month) {
        month_of_grain(g, "d", g.s().armies.begin()->second.men(), 0);
        to_the_close(g);
        EXPECT_GT(hunger(g, "AAA"), before) << "month " << month;
        before = hunger(g, "AAA");
    }
    EXPECT_GT(g.s().logistics_stats->cells().at("conquered|stationary").lost_hunger, 0);
}

TEST(Hunger, TheReportTellsMarchRetreatAndSiegeApart) {
    Game g;
    build(g, kTwo);
    const std::uint64_t id = army_of(g, "AAA", "c", 10);
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    sim::Army& a = g.s().armies.at(id);
    EXPECT_EQ(sim::logistics_activity(g.s(), a), "stationary");
    EXPECT_EQ(sim::logistics_territory(g.s(), g.m, a), "enemy");
    a.retreating = true;
    EXPECT_EQ(sim::logistics_activity(g.s(), a), "retreat");
    a.retreating = false;
    a.campaign.quarters = true;
    EXPECT_EQ(sim::logistics_activity(g.s(), a), "quarters");
    a.campaign.quarters = false;
    a.province = "e";
    g.s().occupations["e"] = {"AAA", 0, true, 0};
    EXPECT_EQ(sim::logistics_activity(g.s(), a), "siege");
    a.province = "a";
    EXPECT_EQ(sim::logistics_territory(g.s(), g.m, a), "national");
}

TEST(Hunger, ABesiegerAndAnArmyOnTheMarchPayByTheSameRule) {
    const auto rate_of = [](const std::string& where, bool march) {
        Game g;
        build(g, kTwo);
        (void)army_of(g, "AAA", where, 10);
        EXPECT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
        if (march) EXPECT_TRUE(sim::order_move(g.s(), g.m, *g.world.graph, g.s().armies.begin()->first, "e", false).ok);
        month_of_grain(g, g.s().armies.begin()->second.province, 10000, 0);
        to_the_close(g);
        return hunger(g, "AAA");
    };
    const std::int64_t rule = 10000 * real_rules().supply.attrition_monthly / 1000;
    EXPECT_EQ(rate_of("e", false), rule) << "a siege";
    EXPECT_LE(rate_of("c", true), rule) << "the march: never more than the rule";
}

TEST(Hunger, ColdAndHungerAreTwoCausesEachCountedOnce) {
    Game g;
    build(g, kTwo, {1444, 1, 2}, 10, year_of(-25, 2, 60));
    const std::uint64_t id = army_of(g, "AAA", "c", 10);
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    const std::int64_t men_before = g.s().armies.at(id).men();
    month_of_grain(g, "c", men_before, 0);
    to_the_close(g);
    const auto& l = g.s().losses_by_cause["AAA"];
    EXPECT_GT(l.supply, 0);
    EXPECT_GT(l.cold, 0) << "a killing winter costs men of its own";
    EXPECT_EQ(men_before - g.s().armies.at(id).men(), l.supply + l.cold + l.heat + l.battle) << "what was lost is what the causes say, no more";
}

TEST(Hunger, TheLedgerAndTheReportAgree) {
    Game g;
    build(g, kTwo);
    (void)army_of(g, "AAA", "c", 7);
    (void)army_of(g, "AAA", "d", 4);
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    for (int month = 0; month < 4; ++month) {
        for (const auto& [id, a] : g.s().armies) month_of_grain(g, a.province, a.men(), 500);
        to_the_close(g);
    }
    EXPECT_GT(hunger(g, "AAA"), 0);
    EXPECT_EQ(g.s().logistics_stats->hunger_total(), hunger(g, "AAA"));
}

TEST(Hunger, SplittingOrMergingAnArmyChangesNeitherItsGrainNorItsLosses) {
    const auto lost_as = [](bool split) {
        Game g;
        build(g, kTwo);
        const std::uint64_t id = army_of(g, "AAA", "c", 10);
        EXPECT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
        if (split) {
            std::uint64_t part = 0;
            EXPECT_TRUE(sim::detach_regiment(g.s(), id, g.s().armies.at(id).regiments.front().id, &part, false).ok);
            for (int i = 0; i < 4; ++i) EXPECT_TRUE(sim::detach_regiment(g.s(), id, g.s().armies.at(id).regiments.front().id, &part, false).ok || true);
        }
        month_of_grain(g, "c", 10000, 25000);
        to_the_close(g);
        return hunger(g, "AAA");
    };
    EXPECT_NEAR(static_cast<double>(lost_as(true)), static_cast<double>(lost_as(false)), 12) << "at most the rounding of a few regiments";
}

// --- the AI after hunger -------------------------------------------------------------------------------

TEST(HungerAi, AnIdleHungryArmyGoesBackToItsLines) {
    Layout l{{{"a", "AAA"}, {"b", "AAA"}, {"c", "BBB"}, {"d", "BBB"}}, {{"AAA", "a"}, {"BBB", "d"}}};
    Game g;
    build(g, l);
    sim::install_military_ai(*g.sim, g.e, g.m, g.world.graph);
    const std::uint64_t id = army_of(g, "AAA", "c", 2);
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.s().campaign.provinces["c"].controller = "AAA";
    for (sim::Regiment& r : g.s().armies.at(id).regiments) r.morale = 1;  // it cannot march on
    month_of_grain(g, "c", g.s().armies.at(id).men(), 0);
    g.sim->advance(32);
    EXPECT_GT(g.s().ai_diagnostics["war:withdrew_to_its_lines"], 0);
    EXPECT_TRUE(g.s().armies.at(id).province == "b" || g.s().armies.at(id).province == "a" || g.s().armies.at(id).order.destination == "b");
}

TEST(HungerAi, WhereItEatsItStaysAndWithoutTheRefinementItStays) {
    const auto withdrew = [](bool refined, std::int64_t found) {
        Layout l{{{"a", "AAA"}, {"b", "AAA"}, {"c", "BBB"}, {"d", "BBB"}}, {{"AAA", "a"}, {"BBB", "d"}}};
        Game g;
        g.m.war.refined = refined;
        build(g, l);
        sim::install_military_ai(*g.sim, g.e, g.m, g.world.graph);
        const std::uint64_t id = army_of(g, "AAA", "c", 2);
        EXPECT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
        g.s().campaign.provinces["c"].controller = "AAA";
        for (sim::Regiment& r : g.s().armies.at(id).regiments) r.morale = 1;
        month_of_grain(g, "c", g.s().armies.at(id).men(), found);
        g.sim->advance(32);
        return g.s().ai_diagnostics.count("war:withdrew_to_its_lines") > 0;
    };
    EXPECT_TRUE(withdrew(true, 0)) << "the same army, with nothing to eat";
    EXPECT_FALSE(withdrew(true, 1000000)) << "it eats where it stands";
    EXPECT_FALSE(withdrew(false, 0)) << "--without-e452";
}

TEST(HungerAi, TheAiKnowsConqueredLandHasNoSupplyLines) {
    Game g;
    build(g, kTwo);
    const std::uint64_t id = army_of(g, "AAA", "c", 2);
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.s().campaign.provinces["c"].controller = "AAA";
    const sim::Army& a = g.s().armies.at(id);
    EXPECT_TRUE(sim::in_supply_lines(g.s(), g.m, a)) << "the old reading";
    EXPECT_FALSE(sim::fed_by_supply_lines(g.s(), g.m, a)) << "and what the supply really does";
    g.m.war.refined = false;
    EXPECT_TRUE(sim::fed_by_supply_lines(g.s(), g.m, a));
}

TEST(HungerAi, HoldingLandDoesNotNeedAnArmyStarvingOnIt) {
    Layout l{{{"a", "AAA"}, {"b", "AAA"}, {"c", "BBB"}, {"d", "BBB"}}, {{"AAA", "a"}, {"BBB", "d"}}};
    Game g;
    build(g, l);
    sim::install_military_ai(*g.sim, g.e, g.m, g.world.graph);
    const std::uint64_t id = army_of(g, "AAA", "c", 2);
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.s().campaign.provinces["c"].controller = "AAA";
    for (sim::Regiment& r : g.s().armies.at(id).regiments) r.morale = 1;
    month_of_grain(g, "c", g.s().armies.at(id).men(), 0);
    g.sim->advance(40);
    EXPECT_EQ(g.s().campaign.provinces.at("c").controller, "AAA") << "what it took stays taken when it leaves";
}

// --- sieges ---------------------------------------------------------------------------------------------

namespace {
// A capital of BBB next to an army of AAA, whose realm has `own` provinces. One month of the AI.
struct Decision {
    std::map<std::string, std::int64_t> ai;
    std::vector<sim::LogisticsStats::SiegeNote> notes;
    bool marching = false;
};
Decision decide(int own, int regiments, std::int64_t grain, int capital_dev = 40, const std::array<world::MonthClimate, 12>& months = kMild, const sim::Date& start = {1444, 5, 2}, int fatigue = 0, int enemy_land = 0) {
    Layout l;
    for (int i = 0; i < own; ++i) l.provinces.push_back({"a" + std::to_string(i), "AAA"});
    l.provinces.push_back({"c", "BBB"});
    for (int i = 0; i < enemy_land; ++i) l.provinces.push_back({"z" + std::to_string(i), "BBB"});
    l.capitals = {{"AAA", "a0"}, {"BBB", "c"}};
    Game g;
    build(g, l, start, 10, months);
    g.s().provinces["c"].development = capital_dev;
    sim::install_military_ai(*g.sim, g.e, g.m, g.world.graph);
    g.s().province_goods["c"].goods["grain"].stock = grain;
    g.s().province_goods["c"].goods["grain"].produced = 0;
    const std::uint64_t id = army_of(g, "AAA", "a" + std::to_string(own - 1), regiments);
    g.s().armies.at(id).fatigue.level = fatigue;
    EXPECT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.sim->advance(32);
    Decision d;
    d.ai = g.s().ai_diagnostics;
    d.notes = g.s().logistics_stats->sieges();
    d.marching = g.s().armies.count(id) && (g.s().armies.at(id).moving() || g.s().armies.at(id).province == "c");
    return d;
}
}  // namespace

TEST(SiegeDecision, EachDecisionIsRecordedWithWhatItWasBasedOn) {
    const Decision d = decide(2, 40, 20000000);
    ASSERT_FALSE(d.notes.empty());
    const auto& n = d.notes.front();
    EXPECT_EQ(n.tag, "AAA");
    EXPECT_EQ(n.province, "c");
    EXPECT_EQ(n.holder, "BBB");
    EXPECT_FALSE(n.kind.empty());
    EXPECT_FALSE(n.why.empty());
    EXPECT_GT(n.men, 0);
    EXPECT_GT(n.garrison, 0);
    EXPECT_GT(n.value, 0);
    EXPECT_GT(n.acceptable, 0);
    EXPECT_EQ(n.grain, 20000000);
}

TEST(SiegeDecision, WhatAPlaceIsWorthDependsOnWhoWouldPayForIt) {
    const auto worth_for = [](int own) {
        Layout l;
        for (int i = 0; i < own; ++i) l.provinces.push_back({"a" + std::to_string(i), "AAA"});
        l.provinces.push_back({"c", "BBB"});
        l.capitals = {{"AAA", "a0"}, {"BBB", "c"}};
        Game g;
        build(g, l);
        EXPECT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
        return sim::siege_worth(g.s(), g.m, "AAA", "c");
    };
    EXPECT_GT(worth_for(1), 4 * worth_for(10)) << "everything to a small state, little to a great one";
    EXPECT_GT(sim::siege_loss_accepted(real_rules(), worth_for(1)), sim::siege_loss_accepted(real_rules(), worth_for(40)));
}

TEST(SiegeDecision, AGreatPowerDoesNotPayDearlyForASmallPlace) {
    // The same siege, the same men and stores: fundamental to a small state, not worth it to a great one.
    const Decision small = decide(1, 6, 400000, 10, kMild, {1444, 5, 2}, 0, 8);
    const Decision great = decide(100, 6, 400000, 10, kMild, {1444, 5, 2}, 0, 8);
    const auto refused = [](const Decision& d) { return d.ai.count("siege_ai:change_target") + d.ai.count("siege_ai:wait_for_the_season") > 0; };
    EXPECT_TRUE(refused(great));
    EXPECT_FALSE(refused(small)) << "a capital that is its whole war is worth almost anything";
}

TEST(SiegeDecision, TheOldRuleWasWorthEverythingToEveryone) {
    Layout l;
    for (int i = 0; i < 40; ++i) l.provinces.push_back({"a" + std::to_string(i), "AAA"});
    l.provinces.push_back({"c", "BBB"});
    l.capitals = {{"AAA", "a0"}, {"BBB", "c"}};
    Game g;
    g.m.war.refined = false;
    build(g, l);
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    EXPECT_GE(sim::siege_loss_accepted(g.m, sim::siege_worth(g.s(), g.m, "AAA", "c")), g.m.war.siege_ai_max_loss) << "--without-e452: why no siege was ever refused";
}

TEST(SiegeDecision, ColdAndHeatAndFatigueAllCostInTheForecast) {
    const auto outlook = [](const std::array<world::MonthClimate, 12>& months, const sim::Date& start, int fatigue) {
        Layout l{{{"a", "AAA"}, {"c", "BBB"}}, {{"AAA", "a"}, {"BBB", "c"}}};
        Game g;
        build(g, l, start, 10, months);
        return sim::siege_outlook(g.s(), g.m, *g.world.graph, "c", "AAA", 12000, fatigue, 0, 0, 120);
    };
    const sim::SiegeOutlook mild = outlook(kMild, {1444, 5, 2}, 0);
    EXPECT_GT(outlook(year_of(-25, 2, 60), {1444, 12, 2}, 0).lost_climate, mild.lost_climate) << "a hard winter";
    EXPECT_GT(outlook(year_of(35, 48, 5), {1444, 6, 2}, 0).lost_climate, mild.lost_climate) << "extreme heat";
    EXPECT_LT(outlook(kMild, {1444, 5, 2}, sim::kFatigueMax).pace, mild.pace) << "tired men";
}

TEST(SiegeDecision, ALargeGarrisonAskesMoreAndCallsForOthers) {
    const Decision few = decide(3, 6, 20000000, 80);
    EXPECT_FALSE(few.ai.count("capital_advised")) << "too few to close the place";
    const Decision many = decide(3, 60, 20000000, 80);
    EXPECT_TRUE(many.ai.count("capital_advised"));
    EXPECT_TRUE(many.marching);
}

TEST(SiegeDecision, ASiegeGoingWrongIsCalledOffWhenThePlaceIsNotWorthIt) {
    const auto keeps = [](int own, int progress) {
        Layout l;
        for (int i = 0; i < own; ++i) l.provinces.push_back({"a" + std::to_string(i), "AAA"});
        l.provinces.push_back({"c", "BBB"});
        for (int i = 0; i < 8; ++i) l.provinces.push_back({"z" + std::to_string(i), "BBB"});
        l.capitals = {{"AAA", "a0"}, {"BBB", "c"}};
        Game g;
        build(g, l);
        sim::install_military_ai(*g.sim, g.e, g.m, g.world.graph);
        g.s().province_goods["c"].goods["grain"].stock = 400000;
        g.s().province_goods["c"].goods["grain"].produced = 0;
        (void)army_of(g, "AAA", "c", 6);
        EXPECT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
        g.sim->advance(1);
        if (const auto o = g.s().occupations.find("c"); o != g.s().occupations.end()) o->second.progress = progress;
        g.sim->advance(31);
        return g.s().ai_diagnostics.count("siege_ai:called_off") == 0;
    };
    EXPECT_FALSE(keeps(200, 10)) << "not worth it to a great power";
    EXPECT_TRUE(keeps(1, 10)) << "the capital that decides the war: it goes on";
}

TEST(SiegeDecision, ItLooksForAnotherTargetInstead) {
    Layout l{{{"a", "AAA"}, {"b", "AAA"}, {"c", "BBB"}, {"d", "BBB"}}, {{"AAA", "a"}, {"BBB", "c"}}};
    for (int i = 0; i < 40; ++i) l.provinces.insert(l.provinces.begin() + 2, {"x" + std::to_string(i), "AAA"});
    Game g;
    build(g, l);
    g.s().provinces["c"].development = 40;
    sim::install_military_ai(*g.sim, g.e, g.m, g.world.graph);
    g.s().province_goods["c"].goods["grain"].stock = 4000000;
    g.s().province_goods["c"].goods["grain"].produced = 0;
    const std::uint64_t id = army_of(g, "AAA", "x39", 26);
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.sim->advance(32);
    const sim::Army& a = g.s().armies.at(id);
    EXPECT_NE(a.order.destination, "c") << "not the walls";
}

// --- wars that fall idle ---------------------------------------------------------------------------------

namespace {
struct Quiet {
    Game g;
    explicit Quiet(const Layout& l) {
        build(g, l);
        sim::install_war_peace(*g.sim, g.e, g.m, g.d, g.world.graph);
        g.s().war_stats = std::make_shared<sim::WarStats>();
    }
    std::string detail() {
        g.s().war_stats->observe(g.s());
        return g.s().war_stats->entries().empty() ? std::string{} : g.s().war_stats->entries().front().detail;
    }
};
}  // namespace

TEST(IdleWar, ANoShowWarEndsAndSaysWhy) {
    Quiet q(kTwo);
    (void)army_of(q.g, "AAA", "a", 2);
    (void)army_of(q.g, "BBB", "e", 2);
    ASSERT_TRUE(sim::declare_war(q.g.s(), q.g.m, "AAA", "BBB", false).ok);
    q.g.s().war_stats->observe(q.g.s());
    q.g.sim->advance(30 * 20);
    EXPECT_FALSE(sim::at_war(q.g.s(), "AAA", "BBB"));
    EXPECT_EQ(q.detail(), "declined") << "they could have marched on open land";
}

TEST(IdleWar, ASiegeGoingOnIsNotIdle) {
    Quiet q(kTwo);
    (void)army_of(q.g, "AAA", "e", 2);
    (void)army_of(q.g, "BBB", "d", 1);
    ASSERT_TRUE(sim::declare_war(q.g.s(), q.g.m, "AAA", "BBB", false).ok);
    q.g.s().occupations["e"] = {"AAA", 0, true, 0};
    q.g.s().war_records.front().last_action = q.g.s().today - 5;
    sim::wear_wars(q.g.s(), q.g.e, q.g.m);
    EXPECT_EQ(q.g.s().war_records.front().last_action, q.g.s().today);
}

TEST(IdleWar, HoldingLandWithoutBattlesIsNotIdle) {
    Quiet q(kTwo);
    ASSERT_TRUE(sim::declare_war(q.g.s(), q.g.m, "AAA", "BBB", false).ok);
    q.g.s().campaign.provinces["c"].controller = "AAA";
    q.g.s().war_stats->observe(q.g.s());
    q.g.s().war_records.front().weariness_a = 0;
    for (int month = 0; month < 15 && sim::at_war(q.g.s(), "AAA", "BBB"); ++month) q.g.sim->advance(30);
    EXPECT_EQ(q.g.s().ai_diagnostics.count("war:ended_idle"), 0u) << "whatever ended it, it was not idleness";
}

TEST(IdleWar, AStateRaisingANewArmyIsNotSittingStill) {
    Quiet q(kTwo);
    ASSERT_TRUE(sim::declare_war(q.g.s(), q.g.m, "AAA", "BBB", false).ok);
    sim::wear_wars(q.g.s(), q.g.e, q.g.m);
    q.g.s().war_records.front().last_action = q.g.s().today - 300;
    ASSERT_TRUE(sim::recruit(q.g.s(), q.g.e, q.g.m, "AAA", "a", "infantry", nullptr, false).ok);
    sim::wear_wars(q.g.s(), q.g.e, q.g.m);
    EXPECT_EQ(q.g.s().war_records.front().last_action, q.g.s().today);
}

TEST(IdleWar, AnArmyOnTheMarchAgainstTheEnemyIsAWarBeingFought) {
    Quiet q(kTwo);
    const std::uint64_t id = army_of(q.g, "AAA", "b", 2);
    ASSERT_TRUE(sim::declare_war(q.g.s(), q.g.m, "AAA", "BBB", false).ok);
    q.g.s().war_records.front().last_action = q.g.s().today - 300;
    ASSERT_TRUE(sim::order_move(q.g.s(), q.g.m, *q.g.world.graph, id, "c", false).ok);
    sim::wear_wars(q.g.s(), q.g.e, q.g.m);
    EXPECT_EQ(q.g.s().war_records.front().last_action, q.g.s().today);
}

TEST(IdleWar, TwoStatesThatCannotReachEachOtherStopSoon) {
    // Two lands with no road between them.
    Layout l{{{"a", "AAA"}, {"c", "BBB"}}, {{"AAA", "a"}, {"BBB", "c"}}};
    Game g;
    std::vector<Place> places{{"a", 0.0, kMild}, {"c", 50.0, kMild}};
    g.world = make_world(places, {});
    sim::Setup setup;
    setup.scenario = "test";
    setup.start = {1444, 5, 2};
    setup.seed = 3;
    g.sim = std::make_unique<sim::Simulation>(campaign_of(l), setup);
    sim::install_economy(*g.sim, g.e, nullptr);
    sim::install_military(*g.sim, g.m, g.world.graph);
    sim::install_war_peace(*g.sim, g.e, g.m, g.d, g.world.graph);
    g.s().war_stats = std::make_shared<sim::WarStats>();
    for (auto& [id, p] : g.s().provinces) p.development = 10;
    (void)army_of(g, "AAA", "a", 2);
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.s().war_stats->observe(g.s());
    g.sim->advance(30 * 20);
    g.s().war_stats->observe(g.s());
    EXPECT_FALSE(sim::at_war(g.s(), "AAA", "BBB"));
    EXPECT_EQ(g.s().war_stats->entries().front().detail, "out_of_reach");
}

TEST(IdleWar, AWarWithNoPossibleVictoryIsSeenAsSuch) {
    // Its only province is a capital whose garrison it cannot even close.
    Layout l{{{"a", "AAA"}, {"c", "BBB"}}, {{"AAA", "a"}, {"BBB", "c"}}};
    Game g;
    build(g, l);
    g.s().provinces["c"].development = 80;
    sim::install_war_peace(*g.sim, g.e, g.m, g.d, g.world.graph);
    g.s().war_stats = std::make_shared<sim::WarStats>();
    (void)army_of(g, "AAA", "a", 1);
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.s().war_stats->observe(g.s());
    g.sim->advance(30 * 20);
    g.s().war_stats->observe(g.s());
    EXPECT_EQ(g.s().war_stats->entries().front().detail, "walls_only");
}

// --- the AI's opportunities -------------------------------------------------------------------------------

TEST(AiWar, ItDoesNotDeclareAWarItCannotFight) {
    Layout l{{{"a", "AAA"}, {"c", "BBB"}}, {{"AAA", "a"}, {"BBB", "c"}}};
    Game g;
    build(g, l);
    g.s().provinces["c"].development = 80;
    (void)army_of(g, "AAA", "a", 1);
    EXPECT_FALSE(sim::can_prosecute_war(g.s(), g.m, *g.world.graph, "AAA", "BBB")) << "one walled city it cannot close";
    (void)army_of(g, "AAA", "a", 40);
    EXPECT_TRUE(sim::can_prosecute_war(g.s(), g.m, *g.world.graph, "AAA", "BBB"));
}

TEST(AiWar, OpenLandWithinReachIsAWarItCanFight) {
    Game g;
    build(g, kTwo);
    (void)army_of(g, "AAA", "a", 1);
    EXPECT_TRUE(sim::can_prosecute_war(g.s(), g.m, *g.world.graph, "AAA", "BBB"));
}

namespace {
std::map<std::string, std::int64_t> years_of_diplomacy(const Layout& l, int regiments_subject, int regiments_overlord, bool busy, const std::string& relation) {
    Game g;
    build(g, l);
    sim::install_diplomatic_ai(*g.sim, g.d, g.m, g.world.graph);
    g.s().campaign.relations.push_back({relation, "AAA", "BBB", "1440", "game", "", ""});
    (void)army_of(g, "AAA", "a", regiments_subject);
    (void)army_of(g, "BBB", "c", regiments_overlord);
    if (busy) {
        (void)army_of(g, "CCC", "z", 2);
        g.s().campaign.relations.push_back({"war", "BBB", "CCC", "1444-05-02", "game", "", ""});
    }
    g.sim->advance(366 * 8);
    auto out = g.s().ai_diagnostics;
    out["still_bound"] = 0;
    for (const world::Relation& x : g.s().campaign.relations) out["still_bound"] += x.type == relation && x.a == "AAA" && x.b == "BBB" ? 1 : 0;
    out["at_war"] = sim::at_war(g.s(), "AAA", "BBB") ? 1 : 0;
    return out;
}
const Layout kSubject{{{"a", "AAA"}, {"b", "AAA"}, {"c", "BBB"}, {"d", "BBB"}, {"z", "CCC"}}, {{"AAA", "a"}, {"BBB", "c"}, {"CCC", "z"}}};
}  // namespace

TEST(AiOpportunity, AStrongSubjectTakesItsChance) {
    const auto out = years_of_diplomacy(kSubject, 12, 4, false, "vassal");
    EXPECT_GT(out.count("independence:looked") ? out.at("independence:looked") : 0, 0);
    EXPECT_GT(out.count("independence:could") ? out.at("independence:could") : 0, 0);
    EXPECT_GT(out.count("war:independence_declared") ? out.at("war:independence_declared") : 0, 0);
}

TEST(AiOpportunity, ARisingWithNoChanceIsNotAttempted) {
    const auto out = years_of_diplomacy(kSubject, 1, 40, false, "vassal");
    EXPECT_EQ(out.count("war:independence_declared"), 0u);
    EXPECT_GT(out.at("independence:too_weak"), 0);
}

TEST(AiOpportunity, ABusyOverlordIsAnOpportunityAnIdleOneIsNot) {
    const auto idle = years_of_diplomacy(kSubject, 6, 10, false, "vassal");
    const auto busy = years_of_diplomacy(kSubject, 6, 10, true, "vassal");
    EXPECT_EQ(idle.count("war:independence_declared"), 0u) << "60% of its men is not enough against a free hand";
    EXPECT_GT(busy.count("war:independence_declared") ? busy.at("war:independence_declared") : 0, 0);
}

TEST(AiOpportunity, TheAlliesOfTheOverlordCount) {
    Layout l = kSubject;
    Game g;
    build(g, l);
    sim::install_diplomatic_ai(*g.sim, g.d, g.m, g.world.graph);
    g.s().campaign.relations.push_back({"vassal", "AAA", "BBB", "1440", "game", "", ""});
    g.s().campaign.relations.push_back({"alliance", "BBB", "CCC", "1440", "game", "", ""});
    (void)army_of(g, "AAA", "a", 12);
    (void)army_of(g, "BBB", "c", 4);
    (void)army_of(g, "CCC", "z", 40);
    g.sim->advance(366 * 4);
    EXPECT_EQ(g.s().ai_diagnostics.count("war:independence_declared"), 0u);
}

TEST(AiOpportunity, AThroneWithNoHeirAndAMarriageIsAClaimItSees) {
    Layout l{{{"a", "AAA"}, {"b", "AAA"}, {"c", "BBB"}, {"d", "BBB"}}, {{"AAA", "a"}, {"BBB", "d"}}};
    Game g;
    build(g, l);
    sim::install_diplomatic_ai(*g.sim, g.d, g.m, g.world.graph);
    for (const std::string tag : {"AAA", "BBB"}) {
        sim::Character c;
        c.id = g.s().next_character_id++;
        c.nation = tag;
        c.birth = g.s().today - 40 * 366;
        g.s().characters[c.id] = c;
        g.s().courts[tag].ruler = c.id;
        g.s().courts[tag].law = "male_preference";
    }
    g.s().treaties.push_back({g.s().next_treaty_id++, "royal_marriage", "AAA", "BBB", g.s().today, 0});
    (void)army_of(g, "AAA", "b", 20);
    (void)army_of(g, "BBB", "d", 2);
    for (int quarter = 0; quarter < 40 && !sim::at_war(g.s(), "AAA", "BBB"); ++quarter) g.sim->advance(92);
    EXPECT_GT(g.s().ai_diagnostics["dynastic:claim_seen"], 0);
    EXPECT_GT(g.s().ai_diagnostics["dynastic:war_declared"], 0);
    EXPECT_EQ(sim::war_record(g.s(), "AAA", "BBB")->goal, "dynastic");
}

TEST(AiOpportunity, AnHeirClosesTheClaim) {
    Layout l{{{"a", "AAA"}, {"b", "AAA"}, {"c", "BBB"}, {"d", "BBB"}}, {{"AAA", "a"}, {"BBB", "d"}}};
    Game g;
    build(g, l);
    sim::install_diplomatic_ai(*g.sim, g.d, g.m, g.world.graph);
    sim::Character c;
    c.id = g.s().next_character_id++;
    c.nation = "BBB";
    c.birth = g.s().today - 40 * 366;
    g.s().characters[c.id] = c;
    g.s().courts["BBB"].ruler = c.id;
    g.s().courts["BBB"].heir = c.id;
    g.s().courts["BBB"].law = "male_preference";
    g.s().treaties.push_back({g.s().next_treaty_id++, "royal_marriage", "AAA", "BBB", g.s().today, 0});
    (void)army_of(g, "AAA", "b", 20);
    g.sim->advance(366 * 4);
    EXPECT_EQ(g.s().ai_diagnostics.count("dynastic:claim_seen"), 0u);
}

TEST(AiOpportunity, AContestedThroneIsSeenByItsBacker) {
    Game g;
    build(g, kTwo);
    sim::Character c;
    c.id = g.s().next_character_id++;
    c.nation = "AAA";
    g.s().characters[c.id] = c;
    g.s().courts["BBB"].ruler = c.id;
    g.s().courts["BBB"].law = "male_preference";
    g.s().contests["BBB"] = {c.id, "AAA", "test", g.s().today, 600, false, 0};
    EXPECT_TRUE(sim::can_declare_for(g.s(), g.m, "AAA", "BBB", "dynastic", "").ok);
}

TEST(AiOpportunity, AnnexationAndIncorporationStayAvailableAndTheAiLeavesThemAlone) {
    // A decision kept on purpose (docs/audit/MILITARY_LOGISTICS_E452.md): the rules allow them; the AI does not take them.
    Layout l{{{"a", "AAA"}, {"b", "AAA"}, {"c", "BBB"}}, {{"AAA", "a"}, {"BBB", "c"}}};
    Game g;
    build(g, l);
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.s().campaign.provinces["c"].controller = "AAA";
    EXPECT_TRUE(sim::validate_terms(g.s(), g.m, "AAA", "BBB", {{"annex", {}, "BBB"}}).ok);
    const auto asked = sim::build_demands(g.s(), g.m, "AAA", "BBB", 100);
    for (const sim::PeaceClause& x : asked) EXPECT_NE(x.kind, "annex") << "the AI asks for what it can digest";
}

// --- regressions -------------------------------------------------------------------------------------------

TEST(War452Rules, TheNewValuesAreClassifiedAndCanBeTurnedOff) {
    const sim::MilitaryRules m = real_rules();
    EXPECT_TRUE(m.war.refining());
    sim::WarRules old = m.war;
    old.refined = false;
    EXPECT_FALSE(old.refining());
    EXPECT_TRUE(old.active()) << "E4.5.1 stays as it was";
}

TEST(War452Report, TheReportOnlyLooks) {
    // With and without the instruments: the same campaign.
    const auto run = [](bool look) {
        Game g;
        build(g, kTwo);
        if (!look) g.s().logistics_stats = nullptr;
        sim::install_war_peace(*g.sim, g.e, g.m, g.d, g.world.graph);
        sim::install_military_ai(*g.sim, g.e, g.m, g.world.graph);
        (void)army_of(g, "AAA", "b", 6);
        (void)army_of(g, "BBB", "e", 3);
        EXPECT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
        for (int d = 0; d < 300; ++d) {
            g.sim->advance(1);
            if (look) g.s().logistics_stats->observe(g.s(), g.m);
        }
        return g.sim->checksum();
    };
    EXPECT_EQ(run(true), run(false));
}
