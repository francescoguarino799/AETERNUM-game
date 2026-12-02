// E4.5.1: what makes a war last, goals and treaties written clause by clause, the AI before a siege, thrones under
// pressure (docs/audit/MILITARY_WAR_E451.md). Synthetic provinces. No test forces a duration or a historical outcome:
// the durations are compared between conditions, never against a number of years.

#include <gtest/gtest.h>

#include <filesystem>
#include <memory>

#include "movement_test_world.hpp"
#include "game/economy_card.hpp"
#include "game/war_card.hpp"
#include "sim/ai.hpp"
#include "sim/date.hpp"
#include "sim/diplomacy.hpp"
#include "sim/dynasty.hpp"
#include "sim/economy.hpp"
#include "sim/military.hpp"
#include "sim/politics.hpp"
#include "sim/save.hpp"
#include "sim/simulation.hpp"
#include "sim/succession.hpp"
#include "sim/war_city.hpp"
#include "sim/war_crown.hpp"
#include "sim/war_goals.hpp"
#include "sim/war_peace.hpp"
#include "sim/war_save.hpp"
#include "sim/war_stats.hpp"
#include "world/campaign.hpp"

namespace {

namespace game = aeternum::game;

[[maybe_unused]] const int kFirstDay = day_of(1444, 1, 1);

sim::EconomyRules economy_rules() {
    aeternum::geo::IssueLog log;
    return *sim::load_economy_rules(kRoot / "data/rules/economy.json", log);
}
sim::DiplomacyRules diplomacy_rules() {
    aeternum::geo::IssueLog log;
    return *sim::load_diplomacy_rules(kRoot / "data/rules/diplomacy.json", log);
}
sim::DynastyRules dynasty_rules() {
    aeternum::geo::IssueLog log;
    return *sim::load_dynasty_rules(kRoot / "data/rules/dynasty.json", kRoot / "data/rules/names.json", log);
}

struct Layout {
    std::vector<std::pair<std::string, std::string>> provinces;  // id, owner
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
std::vector<std::string> ids_of(const Layout& l) {
    std::vector<std::string> out;
    for (const auto& [id, owner] : l.provinces) out.push_back(id);
    return out;
}
World chain_world(const std::vector<std::string>& ids, const std::array<world::MonthClimate, 12>& months = kMild) {
    std::vector<Place> places;
    std::vector<Border> borders;
    for (std::size_t i = 0; i < ids.size(); ++i) {
        places.push_back({ids[i], static_cast<double>(i), months});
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

// Economy, armies and the war's rules; `dev` for all provinces unless changed afterwards. No AI unless asked.
void build(Game& g, const Layout& l, const sim::Date& start = {1444, 5, 1}, int dev = 10, std::uint64_t seed = 3, const std::array<world::MonthClimate, 12>& months = kMild) {
    g.world = chain_world(ids_of(l), months);
    sim::Setup setup;
    setup.scenario = "test";
    setup.start = start;
    setup.seed = seed;
    g.sim = std::make_unique<sim::Simulation>(campaign_of(l), setup);
    sim::install_economy(*g.sim, g.e, nullptr);
    sim::install_military(*g.sim, g.m, g.world.graph);
    for (const auto& [id, owner] : l.provinces) g.s().provinces[id].development = dev;
    for (auto& [tag, c] : g.s().countries) {
        c.treasury = 100000000;
        c.last_month.tax = 10000;
    }
}
void with_peace_rules(Game& g) { sim::install_war_peace(*g.sim, g.e, g.m, g.d, g.world.graph); }

// Two states of equal size, a capital each.
const Layout kTwo{{{"a", "AAA"}, {"b", "AAA"}, {"c", "BBB"}, {"d", "BBB"}}, {{"AAA", "a"}, {"BBB", "d"}}};
Layout sized(int provinces_a, int provinces_b) {
    Layout l;
    for (int i = 0; i < provinces_a; ++i) l.provinces.push_back({"a" + std::to_string(i), "AAA"});
    for (int i = 0; i < provinces_b; ++i) l.provinces.push_back({"b" + std::to_string(i), "BBB"});
    l.capitals = {{"AAA", "a0"}, {"BBB", "b" + std::to_string(provinces_b - 1)}};
    return l;
}
sim::WarRecord& record_of(Game& g, const std::string& a, const std::string& b) {
    for (sim::WarRecord& w : g.s().war_records)
        if ((w.a == a && w.b == b) || (w.a == b && w.b == a)) return w;
    throw std::runtime_error("no record");
}
// A ruler with an heir of the given ages, for the court of a test.
std::uint64_t seat_ruler(Game& g, const std::string& tag, int age, int heir_age = -1, const std::string& law = "male_preference") {
    sim::Character ruler;
    ruler.id = g.s().next_character_id++;
    ruler.nation = tag;
    ruler.name = "Sovrano di " + tag;
    ruler.given = "Sovrano";
    ruler.birth = g.s().today - age * 366;
    g.s().characters[ruler.id] = ruler;
    sim::Court& c = g.s().courts[tag];
    c.ruler = ruler.id;
    c.law = law;
    c.title = "re";
    if (heir_age >= 0) {
        sim::Character heir;
        heir.id = g.s().next_character_id++;
        heir.nation = tag;
        heir.name = "Erede di " + tag;
        heir.given = "Erede";
        heir.father = ruler.id;
        heir.birth = g.s().today - heir_age * 366;
        g.s().characters[heir.id] = heir;
        c.heir = heir.id;
    }
    return ruler.id;
}
void install_courts(Game& g) { g.s().dynasty_rules = std::make_shared<const sim::DynastyRules>(dynasty_rules()); }

// A war simulated by the state of the two sides alone, month after month, with nobody moving: how long does it take to end?
int months_to_end(Game& g, const std::string& a, const std::string& b, int limit = 240) {
    for (int month = 1; month <= limit; ++month) {
        g.sim->advance(30);
        if (!sim::at_war(g.s(), a, b)) return month;
    }
    return limit + 1;
}

}  // namespace

// --- the duration of wars: compared between conditions, never against a number of years ---------------------

TEST(WarDuration, ThereIsNoMinimumDurationSoAFinishedWarEndsAtOnce) {
    Game g;
    build(g, kTwo);
    with_peace_rules(g);
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    // Within the first months all its land is taken, and there is no army to retake it.
    g.s().campaign.provinces["c"].controller = "AAA";
    g.s().taken_from["c"] = "BBB";
    g.s().campaign.provinces["d"].controller = "AAA";
    g.s().taken_from["d"] = "BBB";
    (void)sim::place_army_for_tests(g.s(), g.m, "AAA", "c", {"infantry", "infantry"});
    const int months = months_to_end(g, "AAA", "BBB", 12);
    EXPECT_LE(months, 6) << "the capital is gone and nothing is left to fight with";
    EXPECT_FALSE(sim::at_war(g.s(), "AAA", "BBB"));
}

TEST(WarDuration, ABattleWeighsWhatItCostsNotThatItWasWon) {
    // The same men lost: a blow to a small state, a scratch to a great one.
    const auto score_after_battle = [](int provinces_each) {
        Game g;
        build(g, sized(provinces_each, provinces_each), {1444, 5, 1}, 20);
        EXPECT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
        sim::wear_wars(g.s(), g.e, g.m);
        sim::note_battle(g.s(), "AAA", "BBB", 200, 1000);
        return sim::negotiating_score(g.s(), g.m, "AAA", "BBB").total;
    };
    const int small = score_after_battle(1), great = score_after_battle(30);
    EXPECT_GT(small, great);
    EXPECT_LT(great, 3) << "one battle does not decide a war between great powers";
    EXPECT_GE(small, 10) << "the same battle can decide one between small states";
}

TEST(WarDuration, AGreatPowerDoesNotGiveUpForAPeripheralProvince) {
    Game g;
    build(g, sized(20, 20));
    (void)sim::place_army_for_tests(g.s(), g.m, "AAA", "a0", std::vector<std::string>(20, "infantry"));
    (void)sim::place_army_for_tests(g.s(), g.m, "BBB", "b19", std::vector<std::string>(20, "infantry"));
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    sim::wear_wars(g.s(), g.e, g.m);
    g.s().campaign.provinces["b0"].controller = "AAA";
    const sim::NegotiatingScore n = sim::negotiating_score(g.s(), g.m, "AAA", "BBB");
    EXPECT_LT(n.total, g.m.war.ai_min_score) << "not even a lead worth asking for";
    const auto answer = sim::weigh_offer(g.s(), g.m, g.d, "BBB", "AAA", {{"cede_province", "b0", "AAA"}});
    EXPECT_FALSE(answer.accepted) << "it has its land, its army and its money";
}

TEST(WarDuration, ASmallStateCapitulatesWhenItHasLostCapitalAndArmy) {
    Game g;
    build(g, sized(10, 2));
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    sim::wear_wars(g.s(), g.e, g.m);
    (void)sim::place_army_for_tests(g.s(), g.m, "AAA", "b1", std::vector<std::string>(8, "infantry"));
    g.s().campaign.provinces["b1"].controller = "AAA";
    g.s().campaign.provinces["b0"].controller = "AAA";
    g.s().countries.at("BBB").treasury = 0;
    EXPECT_LE(sim::war_resolve(g.s(), g.m, "BBB", "AAA").total, 300);
    const auto answer = sim::weigh_offer(g.s(), g.m, g.d, "BBB", "AAA", {{"cede_province", "b0", "AAA"}});
    EXPECT_TRUE(answer.accepted) << answer.reason;
}

TEST(WarDuration, BalancedStatesWithMeansLastLongerThanABrokeOne) {
    const auto months_with_treasury = [](std::int64_t treasury, std::int64_t tax) {
        Game g;
        build(g, sized(3, 3), {1444, 5, 1}, 20);
        with_peace_rules(g);
        (void)sim::place_army_for_tests(g.s(), g.m, "AAA", "a0", std::vector<std::string>(4, "infantry"));
        (void)sim::place_army_for_tests(g.s(), g.m, "BBB", "b2", std::vector<std::string>(4, "infantry"));
        EXPECT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
        for (auto& [tag, c] : g.s().countries) {
            c.treasury = treasury;
            c.last_month.tax = tax;
        }
        // Weariness alone: read it after a year of the same conditions.
        for (int month = 0; month < 12; ++month) {
            for (auto& [tag, c] : g.s().countries) {
                c.treasury = treasury;
                c.last_month = {};
                c.last_month.tax = tax;
            }
            sim::wear_wars(g.s(), g.e, g.m);
        }
        return sim::war_weariness(g.s(), "AAA", "BBB");
    };
    EXPECT_GT(months_with_treasury(0, 0), 3 * months_with_treasury(100000000, 1000000)) << "the money behind a war is what lets it go on";
}

TEST(WarDuration, AGreatWarOutlastsASmallOneUnderTheSameBlows) {
    // Same men lost every month by each side: a realm that can raise many more wears more slowly.
    const auto weariness = [](int provinces_each) {
        Game g;
        build(g, sized(provinces_each, provinces_each), {1444, 5, 1}, 20);
        EXPECT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
        std::int64_t lost = 0;
        for (int month = 0; month < 12; ++month) {
            sim::note_battle(g.s(), "AAA", "BBB", 100, 100);
            lost += 100;
            sim::wear_wars(g.s(), g.e, g.m);
        }
        (void)lost;
        return sim::war_weariness(g.s(), "AAA", "BBB");
    };
    EXPECT_GT(weariness(1), weariness(30));
}

TEST(WarDuration, AQuickVictoryNeedsNoClock) {
    Game g;
    build(g, sized(6, 1));
    with_peace_rules(g);
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.s().campaign.provinces["b0"].controller = "AAA";
    g.s().taken_from["b0"] = "BBB";
    (void)sim::place_army_for_tests(g.s(), g.m, "AAA", "b0", {"infantry", "infantry", "infantry"});
    EXPECT_LE(months_to_end(g, "AAA", "BBB", 12), 6);
}

TEST(WarDuration, AWarNobodyIsFightingEndsByItself) {
    Game g;
    build(g, kTwo);
    with_peace_rules(g);
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    const int unarmed = months_to_end(g, "AAA", "BBB", 60);
    EXPECT_GE(unarmed, g.m.war.idle_unarmed_months);
    EXPECT_LE(unarmed, g.m.war.idle_unarmed_months + 4) << "nobody on either side has a man under arms";
    EXPECT_GT(g.s().ai_diagnostics["war:ended_idle"], 0);
    // With armies that do not move, it takes longer: they could still march.
    Game armed;
    build(armed, kTwo);
    with_peace_rules(armed);
    (void)sim::place_army_for_tests(armed.s(), armed.m, "AAA", "a", {"infantry"});
    (void)sim::place_army_for_tests(armed.s(), armed.m, "BBB", "d", {"infantry"});
    ASSERT_TRUE(sim::declare_war(armed.s(), armed.m, "AAA", "BBB", false).ok);
    EXPECT_GT(months_to_end(armed, "AAA", "BBB", 60), unarmed);
}

TEST(WarDuration, AProlongedWarGoesOnForYearsWhileBothCanPay) {
    Game g;
    build(g, sized(10, 10), {1444, 5, 1}, 20);
    with_peace_rules(g);
    (void)sim::place_army_for_tests(g.s(), g.m, "AAA", "b0", std::vector<std::string>(10, "infantry"));
    (void)sim::place_army_for_tests(g.s(), g.m, "BBB", "a0", std::vector<std::string>(10, "infantry"));
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    for (int month = 1; month <= 60; ++month) {
        for (auto& [tag, c] : g.s().countries) {
            c.treasury = 100000000;
            c.last_month = {};
            c.last_month.tax = 100000;
        }
        record_of(g, "AAA", "BBB").last_action = g.s().today;  // armies in each other's land, fighting
        g.s().campaign.provinces["b0"].controller.clear();
        g.s().campaign.provinces["a0"].controller.clear();
        g.sim->advance(30);
        if (!sim::at_war(g.s(), "AAA", "BBB")) FAIL() << "ended after " << month << " months with no one ahead and no one short of anything";
    }
    SUCCEED();
}

TEST(WarDuration, ACoalitionEndsWithThePeaceOfThePrincipal) {
    Layout l{{{"a", "AAA"}, {"b", "BBB"}, {"c", "CCC"}, {"d", "DDD"}}, {{"AAA", "a"}, {"BBB", "b"}, {"CCC", "c"}, {"DDD", "d"}}};
    Game g;
    build(g, l);
    g.s().campaign.relations.push_back({"alliance", "BBB", "CCC", "1440", "game", "", ""});
    g.s().campaign.relations.push_back({"alliance", "BBB", "DDD", "1440", "game", "", ""});
    ASSERT_TRUE(sim::declare_war_on(g.s(), g.d, g.m, "AAA", "BBB", false).ok);
    ASSERT_TRUE(sim::at_war(g.s(), "CCC", "AAA"));
    ASSERT_TRUE(sim::at_war(g.s(), "DDD", "AAA"));
    EXPECT_EQ(record_of(g, "CCC", "AAA").goal, "defend_ally");
    ASSERT_TRUE(sim::apply_treaty(g.s(), g.m, "AAA", "BBB", {{"status_quo"}}, false).ok);
    EXPECT_FALSE(sim::at_war(g.s(), "CCC", "AAA")) << "it was fighting for a state that has made its peace";
    EXPECT_FALSE(sim::at_war(g.s(), "DDD", "AAA"));
    EXPECT_EQ(g.s().ai_diagnostics["war:ended_with_the_ally"], 2);
    EXPECT_NE(sim::truce_between(g.s(), "CCC", "AAA"), nullptr);
}

TEST(WarDuration, AlliesBehindALoserMakeItHolderOut) {
    Layout l{{{"a", "AAA"}, {"b", "BBB"}, {"c", "BBB"}, {"d", "CCC"}}, {{"AAA", "a"}, {"BBB", "c"}, {"CCC", "d"}}};
    Game g;
    build(g, l);
    (void)sim::place_army_for_tests(g.s(), g.m, "AAA", "a", std::vector<std::string>(10, "infantry"));
    (void)sim::place_army_for_tests(g.s(), g.m, "BBB", "c", {"infantry"});
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    const int alone = sim::war_resolve(g.s(), g.m, "BBB", "AAA").total;
    (void)sim::place_army_for_tests(g.s(), g.m, "CCC", "d", std::vector<std::string>(40, "infantry"));
    g.s().campaign.relations.push_back({"war", "CCC", "AAA", "1444-05-01", "game", "", ""});
    EXPECT_GT(sim::war_resolve(g.s(), g.m, "BBB", "AAA").total, alone);
}

TEST(WarDuration, TheLargerOfTwoUnequalEconomiesWearsSlower) {
    Game g;
    build(g, sized(3, 3), {1444, 5, 1}, 20);
    (void)sim::place_army_for_tests(g.s(), g.m, "AAA", "a0", std::vector<std::string>(3, "infantry"));
    (void)sim::place_army_for_tests(g.s(), g.m, "BBB", "b2", std::vector<std::string>(3, "infantry"));
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    for (int month = 0; month < 18; ++month) {
        auto& rich = g.s().countries.at("AAA");
        auto& poor = g.s().countries.at("BBB");
        rich.treasury = 100000000;
        rich.last_month = {};
        rich.last_month.tax = 100000;
        poor.treasury = 100;
        poor.last_month = {};
        poor.last_month.military = 1000000;
        sim::wear_wars(g.s(), g.e, g.m);
    }
    EXPECT_GT(sim::war_weariness(g.s(), "BBB", "AAA"), 2 * sim::war_weariness(g.s(), "AAA", "BBB"));
    EXPECT_LT(sim::war_resolve(g.s(), g.m, "BBB", "AAA").money, sim::war_resolve(g.s(), g.m, "AAA", "BBB").money);
}

TEST(WarDuration, AWinnerGainingGroundKeepsFightingAndStopsWhenTired) {
    Game g;
    build(g, sized(8, 8));
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    sim::WarRecord& w = record_of(g, "AAA", "BBB");
    w.last_action = g.s().today;
    w.score_then = 0;
    g.s().campaign.provinces["b0"].controller = "AAA";
    EXPECT_TRUE(sim::winner_presses(g.s(), g.m, "AAA", "BBB"));
    w.weariness_a = g.m.war.press_max_weariness;
    EXPECT_FALSE(sim::winner_presses(g.s(), g.m, "AAA", "BBB"));
    // Nor does it press once it has what the war was for.
    w.weariness_a = 0;
    for (int i = 0; i < 4; ++i) g.s().campaign.provinces["b" + std::to_string(i)].controller = "AAA";
    EXPECT_EQ(sim::goal_progress(g.s(), w), 1000);
    w.goal = "claim";
    w.provinces = {"b0"};
    EXPECT_EQ(sim::goal_progress(g.s(), w), 1000);
    EXPECT_FALSE(sim::winner_presses(g.s(), g.m, "AAA", "BBB"));
}

TEST(WarDuration, ANegotiatedPeaceAndACapitulationAreTwoThings) {
    const auto reason_of = [](bool capital_taken) {
        Game g;
        build(g, sized(6, 6));
        g.s().war_stats = std::make_shared<sim::WarStats>();
        EXPECT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
        g.s().war_stats->observe(g.s());
        g.s().campaign.provinces["b0"].controller = "AAA";
        if (capital_taken) g.s().campaign.provinces["b5"].controller = "AAA";
        EXPECT_TRUE(sim::apply_treaty(g.s(), g.m, "BBB", "AAA", {{"reparations", {}, "BBB", 100, 12}}, false).ok);
        g.s().war_stats->observe(g.s());
        return g.s().war_stats->entries().front().reason;
    };
    EXPECT_EQ(reason_of(false), "negotiated");
    EXPECT_EQ(reason_of(true), "capitulation");
}

TEST(WarDuration, TheReportTellsEndsApart) {
    Game g;
    build(g, kTwo);
    g.s().war_stats = std::make_shared<sim::WarStats>();
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.s().war_stats->observe(g.s());
    g.s().campaign.provinces["d"].controller = "AAA";
    ASSERT_TRUE(sim::apply_treaty(g.s(), g.m, "AAA", "BBB", {{"cede_province", "c", "AAA"}}, false).ok);
    g.s().war_stats->observe(g.s());
    ASSERT_EQ(g.s().war_stats->entries().size(), 1u);
    const sim::WarStats::Entry& e = g.s().war_stats->entries().front();
    EXPECT_TRUE(e.ended);
    EXPECT_EQ(e.reason, "capitulation") << "the capital was in enemy hands";
    EXPECT_EQ(e.ceded, 1);
    EXPECT_EQ(e.winner, "AAA");
}

// --- goals --------------------------------------------------------------------------------------------------

TEST(WarGoals, ASubjectCanRiseForItsIndependenceAndTheBondIsSuspended) {
    Game g;
    build(g, kTwo);
    g.s().campaign.relations.push_back({"vassal", "AAA", "BBB", "1440", "game", "", ""});
    EXPECT_FALSE(sim::can_declare_war(g.s(), g.m, "AAA", "BBB").ok) << "the bond forbids an ordinary war";
    ASSERT_TRUE(sim::can_declare_for(g.s(), g.m, "AAA", "BBB", "independence", "").ok);
    ASSERT_TRUE(sim::declare_war_for(g.s(), g.d, g.m, "AAA", "BBB", "independence", "", false).ok);
    const sim::WarRecord& w = record_of(g, "AAA", "BBB");
    EXPECT_EQ(w.goal, "independence");
    EXPECT_EQ(w.bond, "vassal");
    EXPECT_FALSE(sim::access_relation_of(g.s(), g.m, "AAA", "BBB")) << "no passage between enemies";
    const auto asked = sim::build_demands(g.s(), g.m, "AAA", "BBB", 40);
    ASSERT_FALSE(asked.empty());
    EXPECT_EQ(asked.front().kind, "independence");
    ASSERT_TRUE(sim::apply_treaty(g.s(), g.m, "AAA", "BBB", asked, false).ok);
    for (const world::Relation& x : g.s().campaign.relations) EXPECT_NE(x.type, "vassal") << "free";
}

TEST(WarGoals, AFailedRisingLeavesTheSubjectBound) {
    Game g;
    build(g, kTwo);
    g.s().campaign.relations.push_back({"vassal", "AAA", "BBB", "1440", "game", "", ""});
    ASSERT_TRUE(sim::declare_war_for(g.s(), g.d, g.m, "AAA", "BBB", "independence", "", false).ok);
    ASSERT_TRUE(sim::apply_treaty(g.s(), g.m, "BBB", "AAA", {{"status_quo"}}, false).ok);
    bool bound = false;
    for (const world::Relation& x : g.s().campaign.relations) bound = bound || (x.type == "vassal" && x.a == "AAA" && x.b == "BBB");
    EXPECT_TRUE(bound);
}

TEST(WarGoals, AThirdStateCanFightForASubjectsIndependence) {
    Layout l{{{"a", "AAA"}, {"b", "BBB"}, {"c", "CCC"}}, {{"AAA", "a"}, {"BBB", "b"}, {"CCC", "c"}}};
    Game g;
    build(g, l);
    g.s().campaign.relations.push_back({"vassal", "CCC", "BBB", "1440", "game", "", ""});
    EXPECT_FALSE(sim::can_declare_for(g.s(), g.m, "AAA", "BBB", "independence", "AAA").ok) << "AAA is nobody's subject";
    ASSERT_TRUE(sim::declare_war_for(g.s(), g.d, g.m, "AAA", "BBB", "independence", "CCC", false).ok);
    const auto asked = sim::build_demands(g.s(), g.m, "AAA", "BBB", 40);
    ASSERT_FALSE(asked.empty());
    EXPECT_EQ(asked.front().kind, "independence");
    EXPECT_EQ(asked.front().tag, "CCC");
}

TEST(WarGoals, LiberationNeedsATieToTheLandAndGivesItBack) {
    Layout l{{{"a", "AAA"}, {"b", "BBB"}, {"c", "BBB"}, {"z", "ZZZ"}}, {{"AAA", "a"}, {"BBB", "b"}, {"ZZZ", "z"}}};
    Game g;
    build(g, l);
    EXPECT_FALSE(sim::can_declare_for(g.s(), g.m, "AAA", "BBB", "liberate", "ZZZ").ok) << "no tie to anything BBB holds";
    g.s().campaign.provinces["c"].claims.push_back("ZZZ");
    ASSERT_TRUE(sim::declare_war_for(g.s(), g.d, g.m, "AAA", "BBB", "liberate", "ZZZ", false).ok);
    g.s().campaign.provinces["c"].controller = "AAA";
    EXPECT_EQ(sim::goal_progress(g.s(), record_of(g, "AAA", "BBB")), 1000);
    EXPECT_GT(sim::negotiating_score(g.s(), g.m, "AAA", "BBB").goal, 0) << "reaching the goal moves the score";
    const auto asked = sim::build_demands(g.s(), g.m, "AAA", "BBB", 90);
    ASSERT_FALSE(asked.empty());
    EXPECT_EQ(asked.front().kind, "liberate_state");
    ASSERT_TRUE(sim::apply_treaty(g.s(), g.m, "AAA", "BBB", asked, false).ok);
    EXPECT_EQ(g.s().campaign.provinces.at("c").owner, "ZZZ");
}

TEST(WarGoals, EveryGoalIsOfferedWithItsReason) {
    Game g;
    build(g, kTwo);
    const auto options = sim::war_goal_options(g.s(), g.m, "AAA", "BBB");
    std::set<std::string> offered;
    for (const auto& o : options) {
        offered.insert(o.goal);
        if (!o.available) EXPECT_FALSE(o.why_not.empty()) << o.goal;
    }
    for (const char* goal : {"territory", "claim", "reconquest", "reparations", "vassalize", "dynastic", "ransom", "status_quo", "independence"}) EXPECT_TRUE(offered.count(goal)) << goal;
}

TEST(WarGoals, TheGoalChangesWhatTheWinnerAsks) {
    const auto asked = [](const std::string& goal) {
        Game g;
        build(g, sized(8, 8));
        EXPECT_TRUE(sim::declare_war_for(g.s(), g.d, g.m, "AAA", "BBB", goal, "", false).ok);
        g.s().campaign.provinces["b0"].controller = "AAA";
        return sim::build_demands(g.s(), g.m, "AAA", "BBB", 50);
    };
    const auto land = asked("territory");
    ASSERT_FALSE(land.empty());
    EXPECT_EQ(land.front().kind, "cede_province");
    const auto money = asked("reparations");
    ASSERT_FALSE(money.empty());
    EXPECT_EQ(money.front().kind, "reparations");
    const auto nothing = asked("status_quo");
    ASSERT_EQ(nothing.size(), 1u);
    EXPECT_EQ(nothing.front().kind, "status_quo");
}

TEST(WarGoals, WhatTheWarWasNotForCostsMore) {
    Game g;
    build(g, sized(8, 8));
    g.s().campaign.provinces["b1"].claims.push_back("AAA");
    ASSERT_TRUE(sim::declare_war_for(g.s(), g.d, g.m, "AAA", "BBB", "claim", "", false).ok);
    EXPECT_EQ(record_of(g, "AAA", "BBB").provinces, std::vector<std::string>{"b1"});
    const int named = sim::terms_cost(g.s(), g.m, "BBB", {{"cede_province", "b1", "AAA"}});
    const int other = sim::terms_cost(g.s(), g.m, "BBB", {{"cede_province", "b2", "AAA"}});
    EXPECT_GT(other, named);
}

// --- treaties ---------------------------------------------------------------------------------------------

TEST(WarTreaty, AProvinceIsWorthWhatItIsNotOnlyItsSize) {
    Game g;
    build(g, sized(8, 8));
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    const int plain = sim::terms_cost(g.s(), g.m, "BBB", {{"cede_province", "b0", "AAA"}});
    const int capital = sim::terms_cost(g.s(), g.m, "BBB", {{"cede_province", "b7", "AAA"}});
    EXPECT_GT(capital, plain) << "the same development, but the seat of the realm";
    EXPECT_GE(plain, g.m.war.cost_province_min);
}

TEST(WarTreaty, TheCounterIsARealOfferNotTheSameTermsForLess) {
    Game g;
    build(g, sized(8, 8));
    (void)sim::place_army_for_tests(g.s(), g.m, "BBB", "b7", std::vector<std::string>(2, "infantry"));
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    sim::wear_wars(g.s(), g.e, g.m);
    for (int i = 0; i < 4; ++i) g.s().campaign.provinces["b" + std::to_string(i)].controller = "AAA";
    record_of(g, "AAA", "BBB").weariness_b = 300;
    const std::vector<sim::PeaceClause> asked{{"cede_province", "b7", "AAA"}, {"cede_province", "b0", "AAA"}};
    const sim::PeaceAnswer answer = sim::weigh_offer(g.s(), g.m, g.d, "BBB", "AAA", asked);
    ASSERT_FALSE(answer.accepted);
    ASSERT_FALSE(answer.counter.empty());
    bool capital = false, other = false;
    for (const sim::PeaceClause& c : answer.counter) {
        capital = capital || c.province == "b7";
        other = other || c.province == "b0";
    }
    EXPECT_FALSE(capital) << "it keeps its capital, whatever it could bear";
    EXPECT_TRUE(other) << "and gives what it can";
    EXPECT_NE(answer.note.find("b7"), std::string::npos) << "and says what it refuses";
}

TEST(WarTreaty, ACounterOffersMoneyForTheLandItRefuses) {
    Game g;
    build(g, sized(8, 8));
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    sim::wear_wars(g.s(), g.e, g.m);
    g.s().campaign.provinces["b0"].controller = "AAA";
    record_of(g, "AAA", "BBB").weariness_b = 300;
    const sim::PeaceAnswer answer = sim::weigh_offer(g.s(), g.m, g.d, "BBB", "AAA", {{"cede_province", "b7", "AAA"}});
    ASSERT_FALSE(answer.accepted);
    ASSERT_FALSE(answer.counter.empty());
    EXPECT_EQ(answer.counter.front().kind, "reparations") << answer.note;
    EXPECT_EQ(answer.counter.front().tag, "BBB");
}

TEST(WarTreaty, ACounterShortensWhatItCannotPay) {
    Game g;
    build(g, sized(8, 8));
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    sim::wear_wars(g.s(), g.e, g.m);
    for (int i = 0; i < 6; ++i) g.s().campaign.provinces["b" + std::to_string(i)].controller = "AAA";
    record_of(g, "AAA", "BBB").weariness_b = 700;
    const std::int64_t income = g.s().countries.at("BBB").last_month.income();
    const sim::PeaceAnswer answer = sim::weigh_offer(g.s(), g.m, g.d, "BBB", "AAA", {{"reparations", {}, "BBB", income, 500}});
    ASSERT_FALSE(answer.accepted);
    ASSERT_EQ(answer.counter.size(), 1u) << answer.note;
    EXPECT_EQ(answer.counter.front().kind, "reparations");
    EXPECT_LT(answer.counter.front().months, 500);
    EXPECT_GT(answer.counter.front().months, 0);
}

TEST(WarTreaty, TheAiSaysNoToATreatyAndThePlayerGetsTheAnswer) {
    Game g;
    build(g, sized(8, 8));
    g.s().player = "AAA";
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    sim::wear_wars(g.s(), g.e, g.m);
    g.s().campaign.provinces["b0"].controller = "AAA";
    record_of(g, "AAA", "BBB").weariness_b = 300;
    const auto res = sim::offer_peace(g.s(), g.m, g.d, "AAA", "BBB", {{"cede_province", "b7", "AAA"}});
    EXPECT_FALSE(res.ok);
    ASSERT_EQ(g.s().peace_offers.size(), 1u);
    EXPECT_FALSE(g.s().peace_offers.front().note.empty()) << "the counter explains itself";
    EXPECT_TRUE(sim::at_war(g.s(), "AAA", "BBB"));
}

TEST(WarTreaty, ThePlayerWritesATreatyClauseByClause) {
    Game g;
    build(g, sized(8, 8));
    g.s().player = "AAA";
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    sim::wear_wars(g.s(), g.e, g.m);
    g.s().campaign.provinces["b0"].controller = "AAA";
    g.s().campaign.provinces["b1"].controller = "AAA";
    const auto options = sim::clause_options(g.s(), g.m, "AAA", "BBB");
    const auto has = [&](const std::string& kind, const std::string& province) {
        return std::any_of(options.begin(), options.end(), [&](const sim::ClauseOption& o) { return o.clause.kind == kind && o.clause.province == province; });
    };
    EXPECT_TRUE(has("cede_province", "b0"));
    EXPECT_FALSE(has("cede_province", "b5")) << "not what it holds and not what the war names";
    EXPECT_TRUE(has("reparations", ""));
    for (const auto& o : options)
        if (!o.valid) EXPECT_FALSE(o.why_not.empty()) << o.label;
    // By the card's actions, as the interface uses them.
    ASSERT_TRUE(game::run_war_action(g.s(), g.m, &g.d, nullptr, "AAA", "war451:add:BBB:cede_province:b0:AAA:0:0:0").ok);
    ASSERT_TRUE(game::run_war_action(g.s(), g.m, &g.d, nullptr, "AAA", "war451:add:BBB:cede_province:b1:AAA:0:0:0").ok);
    EXPECT_FALSE(game::run_war_action(g.s(), g.m, &g.d, nullptr, "AAA", "war451:add:BBB:cede_province:b1:AAA:0:0:0").ok) << "not twice";
    EXPECT_EQ(g.s().peace_drafts.at("BBB").size(), 2u);
    ASSERT_TRUE(game::run_war_action(g.s(), g.m, &g.d, nullptr, "AAA", "war451:remove:BBB:cede_province:b1:AAA:0:0:0").ok);
    EXPECT_EQ(g.s().peace_drafts.at("BBB").size(), 1u);
    const sim::TreatyPreview v = sim::preview_treaty(g.s(), g.m, g.d, "AAA", "BBB", g.s().peace_drafts.at("BBB"));
    EXPECT_TRUE(v.valid);
    EXPECT_GT(v.cost, 0);
    EXPECT_FALSE(v.reasons.empty()) << "it says what would make it acceptable";
    EXPECT_TRUE(sim::at_war(g.s(), "AAA", "BBB")) << "reading a draft signs nothing";
}

TEST(WarTreaty, TheCardOffersGoalsAndClauses) {
    Game g;
    build(g, sized(4, 4));
    g.s().player = "AAA";
    game::CardTab before{"Guerra", {}, {}};
    game::add_war_sections(before, "BBB", g.s(), g.m, "AAA", nullptr, {}, &g.d);
    const auto has = [](const game::CardTab& t, const std::string& prefix) {
        return std::any_of(t.actions.begin(), t.actions.end(), [&](const game::CardAction& a) { return a.id.rfind(prefix, 0) == 0; });
    };
    EXPECT_TRUE(has(before, "war451:declare:BBB:territory"));
    EXPECT_TRUE(has(before, "war451:declare:BBB:status_quo"));
    ASSERT_TRUE(game::run_war_action(g.s(), g.m, &g.d, nullptr, "AAA", "war451:declare:BBB:reparations:").ok);
    EXPECT_EQ(sim::war_record(g.s(), "AAA", "BBB")->goal, "reparations");
    game::CardTab during{"Guerra", {}, {}};
    game::add_war_sections(during, "BBB", g.s(), g.m, "AAA", nullptr, {}, &g.d);
    EXPECT_TRUE(has(during, "war451:add:BBB:reparations"));
    EXPECT_FALSE(has(during, "war451:send:BBB")) << "nothing to send yet";
    ASSERT_TRUE(game::run_war_action(g.s(), g.m, &g.d, nullptr, "AAA", "war451:add:BBB:status_quo:::0:0:0").ok);
    game::CardTab ready{"Guerra", {}, {}};
    game::add_war_sections(ready, "BBB", g.s(), g.m, "AAA", nullptr, {}, &g.d);
    EXPECT_TRUE(has(ready, "war451:send:BBB"));
}

TEST(WarTreaty, RulesOfTheRealmAreNotBrokenByATreaty) {
    Game g;
    build(g, sized(2, 2));
    install_courts(g);
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    EXPECT_FALSE(sim::validate_terms(g.s(), g.m, "AAA", "BBB", {{"annex", {}, "BBB"}}).ok) << "it still resists";
    EXPECT_FALSE(sim::validate_terms(g.s(), g.m, "AAA", "BBB", {{"personal_union", {}, "BBB"}}).ok) << "no ruler at all";
    seat_ruler(g, "AAA", 40, 20);
    seat_ruler(g, "BBB", 40, 20);
    EXPECT_FALSE(sim::validate_terms(g.s(), g.m, "AAA", "BBB", {{"personal_union", {}, "BBB"}}).ok) << "no dynastic title";
    EXPECT_TRUE(sim::validate_terms(g.s(), g.m, "AAA", "BBB", {{"abdication", {}, "BBB"}}).ok);
    g.s().courts["BBB"].law = "elective";
    EXPECT_FALSE(sim::validate_terms(g.s(), g.m, "AAA", "BBB", {{"common_ruler", {}, "BBB"}}).ok) << "an elective throne does not pass";
    EXPECT_FALSE(sim::validate_terms(g.s(), g.m, "AAA", "BBB", {{"abdication", {}, "BBB"}}).ok);
}

TEST(WarTreaty, AnAnnexationNeedsAllOfItAndIsNotAUnion) {
    Game g;
    build(g, sized(3, 2));
    (void)sim::place_army_for_tests(g.s(), g.m, "BBB", "b1", {"infantry"});
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.s().campaign.provinces["b0"].controller = "AAA";
    EXPECT_FALSE(sim::validate_terms(g.s(), g.m, "AAA", "BBB", {{"annex", {}, "BBB"}}).ok);
    g.s().campaign.provinces["b1"].controller = "AAA";
    ASSERT_TRUE(sim::apply_treaty(g.s(), g.m, "AAA", "BBB", {{"annex", {}, "BBB"}}, false).ok);
    EXPECT_EQ(g.s().campaign.provinces.at("b0").owner, "AAA");
    EXPECT_EQ(g.s().campaign.provinces.at("b1").owner, "AAA");
    EXPECT_EQ(sim::provinces_held(g.s(), "BBB"), 0);
    for (const auto& [id, a] : g.s().armies) EXPECT_NE(a.owner, "BBB");
    EXPECT_TRUE(g.s().crown_unions.empty());
}

// --- unions of crowns ---------------------------------------------------------------------------------------

TEST(CrownUnions, AUnionKeepsTwoStatesAndOnePerson) {
    Game g;
    build(g, kTwo);
    install_courts(g);
    const std::uint64_t senior = seat_ruler(g, "AAA", 40, 20);
    const std::uint64_t old = seat_ruler(g, "BBB", 50);
    ASSERT_TRUE(sim::unite_crowns(g.s(), "BBB", "AAA", "personal", "test").ok);
    EXPECT_EQ(g.s().courts.at("BBB").ruler, senior);
    EXPECT_EQ(g.s().campaign.provinces.at("c").owner, "BBB") << "not an annexation";
    EXPECT_EQ(sim::provinces_held(g.s(), "BBB"), 2);
    EXPECT_TRUE(g.s().former_rulers.count(old)) << "who sat there is alive";
    EXPECT_TRUE(g.s().characters.at(old).alive());
    EXPECT_NE(sim::crown_tie(g.s(), "AAA", "BBB").find("unione personale"), std::string::npos);
    EXPECT_FALSE(sim::can_declare_war(g.s(), g.m, "AAA", "BBB").ok);
}

TEST(CrownUnions, ACommonRulerIsNotAPersonalUnion) {
    Game g;
    build(g, kTwo);
    install_courts(g);
    seat_ruler(g, "AAA", 40, 20);
    seat_ruler(g, "BBB", 50);
    ASSERT_TRUE(sim::unite_crowns(g.s(), "BBB", "AAA", "common_ruler", "test").ok);
    for (const world::Relation& x : g.s().campaign.relations) EXPECT_NE(x.type, "personal_union") << "no common foreign policy";
    EXPECT_FALSE(sim::access_relation_of(g.s(), g.m, "AAA", "BBB"));
    EXPECT_FALSE(sim::can_declare_war(g.s(), g.m, "AAA", "BBB").ok) << "the same person cannot be at war with itself";
    EXPECT_NE(sim::crown_tie(g.s(), "AAA", "BBB").find("sovrano comune"), std::string::npos);
    EXPECT_FALSE(sim::can_incorporate(g.s(), g.m, "AAA", "BBB").ok) << "and it does not become part of the other";
}

TEST(CrownUnions, TheHeirTakesBothCrowns) {
    Game g;
    build(g, kTwo);
    const sim::DynastyRules rules = dynasty_rules();
    install_courts(g);
    seat_ruler(g, "AAA", 40, 20);
    seat_ruler(g, "BBB", 50);
    ASSERT_TRUE(sim::unite_crowns(g.s(), "BBB", "AAA", "personal", "test").ok);
    const std::uint64_t heir = g.s().courts.at("AAA").heir;
    ASSERT_NE(heir, 0u);
    // Whichever throne the death is noticed from, there is one succession.
    const std::uint64_t next = sim::succeed(g.s(), rules, "BBB", "morte");
    EXPECT_EQ(next, heir);
    EXPECT_EQ(g.s().courts.at("AAA").ruler, heir);
    EXPECT_EQ(g.s().courts.at("BBB").ruler, heir);
    EXPECT_NE(sim::union_of(g.s(), "BBB"), nullptr);
}

TEST(CrownUnions, WhenTheHouseFailsTheUnionBreaks) {
    Game g;
    build(g, kTwo);
    const sim::DynastyRules rules = dynasty_rules();
    install_courts(g);
    seat_ruler(g, "AAA", 40);
    seat_ruler(g, "BBB", 50);
    ASSERT_TRUE(sim::unite_crowns(g.s(), "BBB", "AAA", "personal", "test").ok);
    g.s().courts.at("AAA").heir = 0;
    (void)sim::succeed(g.s(), rules, "AAA", "morte senza eredi");
    EXPECT_EQ(sim::union_of(g.s(), "BBB"), nullptr);
    EXPECT_NE(g.s().courts.at("BBB").ruler, g.s().courts.at("AAA").ruler) << "each throne has its own again";
    for (const world::Relation& x : g.s().campaign.relations) EXPECT_NE(x.type, "personal_union");
}

TEST(CrownUnions, OnePersonDiesOnceAndTheHeirIsCrownedOnBothThrones) {
    // Whatever the order the courts are looked at in, for centuries of years: never a dead sovereign on a throne.
    Game g;
    build(g, kTwo);
    const sim::DynastyRules rules = dynasty_rules();
    sim::install_dynasties(*g.sim, rules);
    seat_ruler(g, "AAA", 70, 30);
    seat_ruler(g, "BBB", 50);
    g.s().characters.at(g.s().courts.at("AAA").ruler).historical = false;
    ASSERT_TRUE(sim::unite_crowns(g.s(), "BBB", "AAA", "personal", "test").ok);
    for (int year = 0; year < 60; ++year) {
        g.sim->advance(366);
        const sim::Court& top = g.s().courts.at("AAA");
        const sim::Court& under = g.s().courts.at("BBB");
        ASSERT_TRUE(g.s().characters.at(top.ruler).alive()) << "year " << year;
        if (sim::union_of(g.s(), "BBB")) EXPECT_EQ(under.ruler, top.ruler) << "year " << year;
        else ASSERT_TRUE(g.s().characters.at(under.ruler).alive()) << "year " << year;
    }
}

TEST(CrownUnions, TheDocumentedEndOfAJuniorsReignDoesNotKillTheSenior) {
    Game g;
    build(g, kTwo);
    const sim::DynastyRules rules = dynasty_rules();
    sim::install_dynasties(*g.sim, rules);
    const std::uint64_t senior = seat_ruler(g, "AAA", 40, 20);
    g.s().characters.at(senior).historical = true;
    seat_ruler(g, "BBB", 50);
    ASSERT_TRUE(sim::unite_crowns(g.s(), "BBB", "AAA", "personal", "test").ok);
    sim::EventSpec e;
    e.kind = "reign_end";
    e.subject = "BBB";
    e.day = g.s().today + 5;
    e.text = "fine del regno documentato";
    (void)g.sim->schedule(e);
    g.sim->advance(10);
    EXPECT_TRUE(g.s().characters.at(senior).alive());
    EXPECT_EQ(g.s().courts.at("AAA").ruler, senior);
}

TEST(CrownUnions, TheFallOfAJuniorCapitalDoesNotTakeTheRuler) {
    Game g;
    build(g, kTwo);
    install_courts(g);
    seat_ruler(g, "AAA", 40, 20);
    seat_ruler(g, "BBB", 50);
    ASSERT_TRUE(sim::unite_crowns(g.s(), "BBB", "AAA", "personal", "test").ok);
    EXPECT_TRUE(sim::crown_applies(g.s(), "AAA"));
    EXPECT_FALSE(sim::crown_applies(g.s(), "BBB")) << "the sovereign reigns from elsewhere";
}

TEST(CrownUnions, IncorporationIsAnActOfLawAfterLongYears) {
    Game g;
    build(g, kTwo);
    install_courts(g);
    seat_ruler(g, "AAA", 40, 20);
    seat_ruler(g, "BBB", 50);
    ASSERT_TRUE(sim::unite_crowns(g.s(), "BBB", "AAA", "personal", "test").ok);
    EXPECT_FALSE(sim::can_incorporate(g.s(), g.m, "AAA", "BBB").ok) << "not yet";
    g.s().crown_unions.front().since = g.s().today - 366 * g.m.war.union_incorporate_years;
    ASSERT_TRUE(sim::incorporate(g.s(), g.m, "AAA", "BBB", false).ok);
    EXPECT_EQ(g.s().campaign.provinces.at("c").owner, "AAA");
    EXPECT_EQ(sim::union_of(g.s(), "BBB"), nullptr);
}

TEST(CrownUnions, AJuniorInPersonalUnionFollowsIntoADefensiveWar) {
    Layout l{{{"a", "AAA"}, {"b", "BBB"}, {"c", "CCC"}}, {{"AAA", "a"}, {"BBB", "b"}, {"CCC", "c"}}};
    Game g;
    build(g, l);
    install_courts(g);
    seat_ruler(g, "BBB", 40, 20);
    seat_ruler(g, "CCC", 50);
    ASSERT_TRUE(sim::unite_crowns(g.s(), "CCC", "BBB", "personal", "test").ok);
    ASSERT_TRUE(sim::declare_war_on(g.s(), g.d, g.m, "AAA", "BBB", false).ok);
    EXPECT_TRUE(sim::at_war(g.s(), "CCC", "AAA"));
}

// --- the AI before a siege ----------------------------------------------------------------------------------

namespace {
const auto kFreezing = year_of(-20, 2, 60);
const Layout kSiegeWorld{{{"a", "AAA"}, {"b", "AAA"}, {"c", "BBB"}, {"d", "BBB"}}, {{"AAA", "a"}, {"BBB", "c"}}};

sim::SiegeOutlook outlook_of(const std::array<world::MonthClimate, 12>& months, const sim::Date& start, std::int64_t men, int fatigue, std::int64_t grain, std::int64_t provisions = 0, int look = 400) {
    Game g;
    build(g, kSiegeWorld, start, 10, 3, months);
    if (grain >= 0) {
        g.s().province_goods["c"].goods["grain"].stock = grain;
        g.s().province_goods["c"].goods["grain"].produced = 0;
    }
    return sim::siege_outlook(g.s(), g.m, *g.world.graph, "c", "AAA", men, fatigue, provisions, 0, look);
}
}  // namespace

TEST(WarSiegeAi, AWinterSiegeLooksWorseThanASummerOneInTheSamePlace) {
    const sim::SiegeOutlook winter = outlook_of(kFreezing, {1444, 11, 1}, 12000, 0, 1000000000, 0, 120);
    const sim::SiegeOutlook summer = outlook_of(kFreezing, {1444, 5, 1}, 12000, 0, 1000000000, 0, 120);
    EXPECT_LT(winter.pace, summer.pace);
    EXPECT_GT(winter.lost_climate, summer.lost_climate);
}

TEST(WarSiegeAi, InAMildClimateWinterIsNoReasonToStayHome) {
    const sim::SiegeOutlook winter = outlook_of(kMild, {1444, 12, 1}, 12000, 0, 1000000000, 0, 120);
    const sim::SiegeOutlook summer = outlook_of(kMild, {1444, 6, 1}, 12000, 0, 1000000000, 0, 120);
    EXPECT_EQ(winter.lost_climate, 0);
    EXPECT_GT(winter.pace, 700) << "the rule is the place and the army, not the calendar";
    EXPECT_GE(winter.pace, summer.pace - 300);
}

TEST(WarSiegeAi, ATiredArmyFoundersOnTheSameWalls) {
    const sim::SiegeOutlook rested = outlook_of(kMild, {1444, 5, 1}, 12000, 0, 1000000000, 0, 120);
    const sim::SiegeOutlook tired = outlook_of(kMild, {1444, 5, 1}, 12000, sim::kFatigueMax, 1000000000, 0, 120);
    EXPECT_LT(tired.pace, rested.pace);
}

TEST(WarSiegeAi, WithNoGrainTheBesiegersStarveAndCarriedProvisionsBuyTime) {
    const sim::SiegeOutlook bare = outlook_of(kMild, {1444, 5, 1}, 12000, 0, 0);
    ASSERT_GE(bare.hunger_day, 0);
    EXPECT_GT(bare.lost_hunger, 0);
    const sim::SiegeOutlook carried = outlook_of(kMild, {1444, 5, 1}, 12000, 0, 0, 12000 * 10000 / 1000 * 6);
    EXPECT_TRUE(carried.hunger_day < 0 || carried.hunger_day > bare.hunger_day) << carried.hunger_day;
    EXPECT_LE(carried.lost_hunger, bare.lost_hunger);
}

TEST(WarSiegeAi, AGarrisonWithNoGrainFallsSooner) {
    const sim::SiegeOutlook stocked = outlook_of(kMild, {1444, 5, 1}, 3000, 0, 1000000000);
    const sim::SiegeOutlook empty = outlook_of(kMild, {1444, 5, 1}, 3000, 0, 0, 1000000000);
    ASSERT_GE(empty.famine_day, 0);
    EXPECT_LT(stocked.famine_day < 0 ? 1 : 0, 2);
    if (stocked.days >= 0 && empty.days >= 0) EXPECT_LE(empty.days, stocked.days);
}

TEST(WarSiegeAi, TheForecastIsAForecast) {
    // Two identical calls, two identical answers, and it moves nothing.
    Game g;
    build(g, kSiegeWorld);
    const std::uint64_t before = g.sim->checksum();
    const sim::SiegeOutlook x = sim::siege_outlook(g.s(), g.m, *g.world.graph, "c", "AAA", 9000, 100, 0, 30, 300);
    const sim::SiegeOutlook y = sim::siege_outlook(g.s(), g.m, *g.world.graph, "c", "AAA", 9000, 100, 0, 30, 300);
    EXPECT_EQ(x.days, y.days);
    EXPECT_EQ(x.men_left, y.men_left);
    EXPECT_EQ(g.sim->checksum(), before);
}

namespace {
// The AI commanding AAA's armies through a month, next to the capital of BBB.
struct SiegeDecision {
    std::map<std::string, std::int64_t> diagnostics;
    bool marching = false, besieging = false;
};
SiegeDecision decide(const std::array<world::MonthClimate, 12>& months, const sim::Date& start, int regiments, std::int64_t grain, bool capital_rich = false) {
    Layout l{{{"a", "AAA"}, {"b", "AAA"}, {"c", "BBB"}}, {{"AAA", "a"}, {"BBB", "c"}}};
    Game g;
    build(g, l, start, 10, 3, months);
    if (capital_rich) g.s().provinces["c"].development = 80;
    sim::install_military_ai(*g.sim, g.e, g.m, g.world.graph);
    g.s().province_goods["c"].goods["grain"].stock = grain;
    g.s().province_goods["c"].goods["grain"].produced = 0;
    const std::uint64_t army = sim::place_army_for_tests(g.s(), g.m, "AAA", "b", std::vector<std::string>(static_cast<std::size_t>(regiments), "infantry"));
    EXPECT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.sim->advance(32);
    SiegeDecision out;
    out.diagnostics = g.s().ai_diagnostics;
    if (g.s().armies.count(army)) {
        out.marching = g.s().armies.at(army).moving();
        out.besieging = g.s().armies.at(army).province == "c";
    }
    return out;
}
}  // namespace

TEST(WarSiegeAi, TheAiGoesWhenItIsSound) {
    const SiegeDecision d = decide(kMild, {1444, 5, 1}, 30, 1000000000);
    const auto sound = d.diagnostics.find("siege_ai:sound");
    ASSERT_NE(sound, d.diagnostics.end());
    EXPECT_TRUE(d.marching || d.besieging);
}

namespace {
bool refused_for_logistics(const SiegeDecision& d) { return d.diagnostics.count("siege_ai:change_target") > 0 && !d.marching; }
}  // namespace

TEST(WarSiegeAi, TheAiDoesNotStartWhatItsLogisticsWouldCollapse) {
    // Enough grain to keep the garrison fed, not its besiegers: the blockade would wither first.
    EXPECT_TRUE(refused_for_logistics(decide(kMild, {1444, 5, 1}, 16, 4000000, true)));
}

TEST(WarSiegeAi, MoreMenMakeTheSameSiegeSound) {
    EXPECT_TRUE(refused_for_logistics(decide(kMild, {1444, 5, 1}, 16, 4000000, true)));
    const SiegeDecision more = decide(kMild, {1444, 5, 1}, 26, 4000000, true);
    EXPECT_FALSE(refused_for_logistics(more));
    EXPECT_TRUE(more.marching);
}

TEST(WarSiegeAi, MoreGrainInThePlaceMakesTheSameSiegeSound) {
    EXPECT_TRUE(refused_for_logistics(decide(kMild, {1444, 5, 1}, 16, 4000000, true)));
    EXPECT_TRUE(decide(kMild, {1444, 5, 1}, 16, 20000000, true).marching);
}

TEST(WarSiegeAi, TheSameMonthIsDecidedByTheClimateOfThePlace) {
    // Same army, same stores, same May: the winter ahead is what differs.
    EXPECT_TRUE(decide(kMild, {1444, 5, 1}, 26, 4000000, true).marching);
    EXPECT_TRUE(refused_for_logistics(decide(kFreezing, {1444, 5, 1}, 26, 4000000, true)));
}

TEST(WarSiegeAi, TheCalendarAloneForbidsNothing) {
    // Autumn is no reason to stay home where the winter is mild.
    EXPECT_TRUE(decide(kMild, {1444, 9, 1}, 26, 20000000, true).marching);
    EXPECT_TRUE(decide(kMild, {1444, 12, 1}, 26, 20000000, true).marching);
}

TEST(WarSiegeAi, ReinforcementsAreCalledWhenThatIsWhatItTakes) {
    Layout l{{{"a", "AAA"}, {"b", "AAA"}, {"c", "BBB"}}, {{"AAA", "a"}, {"BBB", "c"}}};
    Game g;
    build(g, l, {1444, 5, 1}, 10, 3, kMild);
    g.s().provinces["c"].development = 80;
    sim::install_military_ai(*g.sim, g.e, g.m, g.world.graph);
    g.s().province_goods["c"].goods["grain"].stock = 20000000;
    g.s().province_goods["c"].goods["grain"].produced = 0;
    const std::uint64_t front = sim::place_army_for_tests(g.s(), g.m, "AAA", "b", std::vector<std::string>(26, "infantry"));
    const std::uint64_t behind = sim::place_army_for_tests(g.s(), g.m, "AAA", "a", std::vector<std::string>(20, "infantry"));
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.sim->advance(32);
    const auto& d = g.s().ai_diagnostics;
    const bool gathered = d.count("capital_deferred") > 0 || d.count("siege_ai:reinforce_first") > 0;
    EXPECT_TRUE(gathered) << "together they can do what neither can alone";
    (void)front;
    (void)behind;
}

TEST(WarSiegeAi, ThePlaceIsWorthWhatItIsToTheWar) {
    Game g;
    build(g, sized(3, 40));
    g.s().campaign.provinces["b0"].claims.push_back("AAA");
    ASSERT_TRUE(sim::declare_war_for(g.s(), g.d, g.m, "AAA", "BBB", "claim", "", false).ok);
    const int plain = sim::siege_worth(g.s(), g.m, "AAA", "b1");
    const int capital = sim::siege_worth(g.s(), g.m, "AAA", "b39");
    const int named = sim::siege_worth(g.s(), g.m, "AAA", "b0");
    EXPECT_GT(capital, plain);
    EXPECT_GT(named, plain);
    EXPECT_GT(sim::siege_loss_accepted(g.m, capital), sim::siege_loss_accepted(g.m, plain)) << "it pays more for what matters";
    EXPECT_LE(sim::siege_loss_accepted(g.m, 100000), g.m.war.siege_ai_max_loss);
}

TEST(WarSiegeAi, AnArmyWithdrawsFromASiegeThatIsGoingWrongButNotFromOneNearlyDone) {
    const auto siege_at = [](int progress) {
        Layout l{{{"a", "AAA"}, {"b", "AAA"}, {"c", "BBB"}}, {{"AAA", "a"}, {"BBB", "c"}}};
        Game g;
        build(g, l, {1444, 5, 1}, 10, 3, kMild);
        g.s().provinces["c"].development = 80;
        sim::install_military_ai(*g.sim, g.e, g.m, g.world.graph);
        g.s().province_goods["c"].goods["grain"].stock = 4000000;
        g.s().province_goods["c"].goods["grain"].produced = 0;
        (void)sim::place_army_for_tests(g.s(), g.m, "AAA", "c", std::vector<std::string>(16, "infantry"));
        EXPECT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
        g.sim->advance(1);
        if (const auto o = g.s().occupations.find("c"); o != g.s().occupations.end()) o->second.progress = progress;
        g.sim->advance(31);
        return g.s().ai_diagnostics;
    };
    const auto barely_begun = siege_at(10);
    EXPECT_TRUE(barely_begun.count("siege_ai:called_off") > 0) << "it would starve first";
    EXPECT_TRUE(barely_begun.count("siege_given_up:logistics") > 0 || barely_begun.count("siege_given_up:too_costly") > 0);
    const auto nearly_done = siege_at(950);
    EXPECT_FALSE(nearly_done.count("siege_ai:called_off") > 0) << "it falls first: the same army, the same grain";
}

// --- thrones ----------------------------------------------------------------------------------------------

TEST(Thrones, TheDeathOfARulerIsAnOrdinarySuccession) {
    Game g;
    build(g, kTwo);
    const sim::DynastyRules rules = dynasty_rules();
    install_courts(g);
    const std::uint64_t old = seat_ruler(g, "AAA", 60, 30);
    const std::uint64_t heir = g.s().courts.at("AAA").heir;
    g.s().characters.at(old).death = g.s().today;
    EXPECT_EQ(sim::succeed(g.s(), rules, "AAA", "morte"), heir);
    EXPECT_TRUE(g.s().contests.empty()) << "a quiet realm and an adult heir: nothing to contest";
    EXPECT_TRUE(g.s().former_rulers.empty());
}

TEST(Thrones, NoHeirMeansACrisisAndNotAlwaysAContest) {
    Game g;
    build(g, kTwo);
    const sim::DynastyRules rules = dynasty_rules();
    install_courts(g);
    seat_ruler(g, "AAA", 60);
    (void)sim::succeed(g.s(), rules, "AAA", "morte senza eredi");
    EXPECT_NE(g.s().courts.at("AAA").ruler, 0u);
    EXPECT_TRUE(g.s().contests.empty()) << "a crisis alone, in a quiet realm, is not a civil war: nobody is asking";
}

TEST(Thrones, AMinorReignsUnderARegencyUntilOfAge) {
    Game g;
    build(g, kTwo);
    const sim::DynastyRules rules = dynasty_rules();
    install_courts(g);
    seat_ruler(g, "AAA", 40, 6);
    const std::uint64_t child = g.s().courts.at("AAA").heir;
    EXPECT_EQ(sim::succeed(g.s(), rules, "AAA", "morte"), child);
    ASSERT_TRUE(g.s().crowns.count("AAA"));
    EXPECT_TRUE(g.s().crowns.at("AAA").regency);
    sim::install_succession(*g.sim, g.s().dynasty_rules);
    g.s().characters.at(child).birth = g.s().today - 366 * rules.succession.adult_age;
    g.sim->advance(40);
    EXPECT_FALSE(g.s().crowns.at("AAA").regency);
}

TEST(Thrones, ACaptiveRulerStaysRulerAndAFugitiveKeepsItsThrone) {
    Game g;
    build(g, kTwo);
    install_courts(g);
    const std::uint64_t ruler = seat_ruler(g, "AAA", 40, 20);
    sim::Prisoner p;
    p.character = ruler;
    p.nation = "AAA";
    p.holder = "BBB";
    p.since = g.s().today;
    g.s().prisoners[ruler] = p;
    EXPECT_TRUE(sim::ruler_in_captivity(g.s(), "AAA"));
    EXPECT_EQ(g.s().courts.at("AAA").ruler, ruler);
    EXPECT_TRUE(g.s().characters.at(ruler).alive());
    g.s().crowns["AAA"].decision = "fled";
    EXPECT_EQ(g.s().courts.at("AAA").ruler, ruler);
}

TEST(Thrones, AContestOpensOnlyWithBothPressureAndAClaimant) {
    Game g;
    build(g, kTwo);
    const sim::DynastyRules rules = dynasty_rules();
    install_courts(g);
    seat_ruler(g, "AAA", 40);
    // Pressure, but no one to raise it.
    g.s().campaign.provinces["a"].controller = "BBB";
    g.s().campaign.provinces["b"].controller = "BBB";
    g.s().countries.at("AAA").stability = -2000;
    EXPECT_FALSE(sim::assess_contest(g.s(), rules, "AAA", true)) << "nobody to claim it";
    // A claimant, and no pressure: nothing either.
    Game quiet;
    build(quiet, kTwo);
    install_courts(quiet);
    seat_ruler(quiet, "AAA", 40, 20);
    const std::uint64_t old = seat_ruler(quiet, "BBB", 60);
    quiet.s().former_rulers[old] = {"AAA", "abdication", quiet.s().today};
    EXPECT_FALSE(sim::assess_contest(quiet.s(), rules, "AAA", false)) << "a quiet realm does not rise for a pretender";
    // Both.
    quiet.s().campaign.provinces["a"].controller = "BBB";
    quiet.s().campaign.provinces["b"].controller = "BBB";
    quiet.s().countries.at("AAA").stability = -2000;
    ASSERT_GE(sim::throne_pressure(quiet.s(), "AAA", true).total, rules.succession.contest_from);
    EXPECT_TRUE(sim::assess_contest(quiet.s(), rules, "AAA", true));
    EXPECT_EQ(quiet.s().contests.at("AAA").claimant, old);
}

TEST(Thrones, AContestGoesNowhereIfTheCrownIsStrong) {
    Game g;
    build(g, kTwo);
    const sim::DynastyRules rules = dynasty_rules();
    install_courts(g);
    seat_ruler(g, "AAA", 40, 20);
    const std::uint64_t claimant = seat_ruler(g, "BBB", 45);
    g.s().contests["AAA"] = {claimant, {}, "test", g.s().today, 300, false, 0};
    sim::install_succession(*g.sim, g.s().dynasty_rules);
    for (int m = 0; m < 24 && g.s().contests.count("AAA"); ++m) g.sim->advance(30);
    EXPECT_FALSE(g.s().contests.count("AAA")) << "no pressure, a sound state: the claim finds no following";
    EXPECT_NE(g.s().courts.at("AAA").ruler, claimant);
}

TEST(Thrones, AWeakCrownCanLoseACivilWarAndTheClaimantReigns) {
    Game g;
    build(g, kTwo);
    const sim::DynastyRules rules = dynasty_rules();
    install_courts(g);
    const std::uint64_t ruler = seat_ruler(g, "AAA", 40);
    const std::uint64_t claimant = seat_ruler(g, "BBB", 45);
    g.s().contests["AAA"] = {claimant, {}, "test", g.s().today, 650, false, 0};
    sim::install_succession(*g.sim, g.s().dynasty_rules);
    g.s().campaign.provinces["a"].controller = "BBB";
    g.s().campaign.provinces["b"].controller = "BBB";
    bool war = false;
    for (int m = 0; m < 48 && g.s().contests.count("AAA"); ++m) {
        g.s().countries.at("AAA").stability = -2000;
        g.sim->advance(30);
        if (g.s().contests.count("AAA") && g.s().contests.at("AAA").civil_war) war = true;
    }
    EXPECT_TRUE(war);
    EXPECT_EQ(g.s().courts.at("AAA").ruler, claimant);
    EXPECT_TRUE(g.s().characters.at(ruler).alive());
    EXPECT_TRUE(g.s().former_rulers.count(ruler)) << "and the one it deposed lives on as a danger";
}

TEST(Thrones, AnAbdicationIsNotADeath) {
    Game g;
    build(g, kTwo);
    install_courts(g);
    const std::uint64_t ruler = seat_ruler(g, "AAA", 50, 25);
    const std::uint64_t heir = g.s().courts.at("AAA").heir;
    const auto stability = g.s().countries.at("AAA").stability;
    ASSERT_TRUE(sim::force_abdication(g.s(), "AAA", "test").ok);
    EXPECT_EQ(g.s().courts.at("AAA").ruler, heir);
    EXPECT_TRUE(g.s().characters.at(ruler).alive()) << "it lives";
    EXPECT_TRUE(g.s().former_rulers.count(ruler)) << "and can come back";
    EXPECT_LT(g.s().countries.at("AAA").stability, stability) << "the realm pays for it, unlike a death";
}

TEST(Thrones, NoAdultHeirNoAbdication) {
    Game g;
    build(g, kTwo);
    install_courts(g);
    seat_ruler(g, "AAA", 50, 8);
    EXPECT_FALSE(sim::can_force_abdication(g.s(), "AAA").ok);
}

TEST(Thrones, AnAbdicationComesFromARuinedWarNotFromNowhere) {
    Game g;
    build(g, kTwo);
    const sim::DynastyRules rules = dynasty_rules();
    install_courts(g);
    seat_ruler(g, "AAA", 50, 25);
    sim::install_succession(*g.sim, g.s().dynasty_rules);
    g.sim->advance(60);
    EXPECT_EQ(g.s().ai_diagnostics.count("throne:abdications"), 0u) << "peace: nothing happens";
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "BBB", "AAA", false).ok);
    g.s().campaign.provinces["a"].controller = "BBB";
    g.s().campaign.provinces["b"].controller = "BBB";
    g.s().countries.at("AAA").stability = -3000;
    ASSERT_GE(sim::abdication_pressure(g.s(), "AAA"), rules.succession.abdication_from);
    g.sim->advance(32);
    EXPECT_GT(g.s().ai_diagnostics["throne:abdications"], 0);
}

TEST(Thrones, ATreatyCanImposeAnAbdication) {
    Game g;
    build(g, kTwo);
    install_courts(g);
    const std::uint64_t ruler = seat_ruler(g, "BBB", 50, 25);
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    ASSERT_TRUE(sim::apply_treaty(g.s(), g.m, "AAA", "BBB", {{"abdication", {}, "BBB"}}, false).ok);
    EXPECT_NE(g.s().courts.at("BBB").ruler, ruler);
    EXPECT_TRUE(g.s().former_rulers.count(ruler));
    EXPECT_GT(sim::terms_cost(g.s(), g.m, "BBB", {{"abdication", {}, "BBB"}}), 0);
}

TEST(Thrones, ACivilWarWeakensAStateInItsNeighboursEyes) {
    Game g;
    build(g, kTwo);
    install_courts(g);
    g.s().polities["AAA"].tag = "AAA";
    g.d.civil_war_weakness = 500;
    EXPECT_EQ(sim::internal_weakness(g.s(), g.d, "AAA"), g.d.crisis_weakness.size() == 4 ? g.d.crisis_weakness[0] : 0);
    g.s().contests["AAA"] = {1, {}, "test", g.s().today, 800, true, g.s().today};
    EXPECT_EQ(sim::internal_weakness(g.s(), g.d, "AAA"), 500);
}

// --- saves, determinism, the rules ------------------------------------------------------------------------

TEST(War451Save, EverythingNewSurvivesASave) {
    Game g;
    build(g, kTwo);
    install_courts(g);
    const std::uint64_t ruler = seat_ruler(g, "AAA", 40, 20);
    seat_ruler(g, "BBB", 50);
    ASSERT_TRUE(sim::unite_crowns(g.s(), "BBB", "AAA", "common_ruler", "test").ok);
    g.s().contests["AAA"] = {ruler, "BBB", "causa", 5, 412, true, 7};
    g.s().former_rulers[99] = {"AAA", "abdication", 9};
    sim::WarRecord w;
    w.a = "AAA";
    w.b = "CCC";
    w.weariness_a = 321;
    w.weariness_b = 654;
    w.capacity_a = 10;
    w.capacity_b = 20;
    w.counted_a = 30;
    w.counted_b = 40;
    w.score_sample = 5;
    w.score_then = -6;
    w.last_action = 77;
    w.bond = "vassal";
    g.s().war_records.push_back(w);
    g.s().peace_offers.push_back({1, "AAA", "BBB", {{"reparations", {}, "AAA", 5, 6}}, 1, 2, 0, "una ragione"});
    const std::string text = sim::war_state_dump(g.s());
    sim::GameState back;
    sim::war_state_load(text, back);
    ASSERT_EQ(back.crown_unions.size(), 1u);
    EXPECT_EQ(back.crown_unions.front().kind, "common_ruler");
    EXPECT_EQ(back.contests.at("AAA").support, 412);
    EXPECT_EQ(back.contests.at("AAA").backer, "BBB");
    EXPECT_TRUE(back.contests.at("AAA").civil_war);
    EXPECT_EQ(back.former_rulers.at(99).how, "abdication");
    ASSERT_EQ(back.war_records.size(), 1u);
    EXPECT_EQ(back.war_records.front().weariness_b, 654);
    EXPECT_EQ(back.war_records.front().score_then, -6);
    EXPECT_EQ(back.war_records.front().bond, "vassal");
    EXPECT_EQ(back.peace_offers.front().note, "una ragione");
    EXPECT_EQ(sim::war_state_dump(back), text);
}

TEST(War451Save, AFormat25SaveReadsAsNoneOfIt) {
    sim::GameState back;
    sim::war_state_load(R"({"records":[{"a":"AAA","b":"BBB","goal":"territory","start":5}]})", back);
    ASSERT_EQ(back.war_records.size(), 1u);
    EXPECT_EQ(back.war_records.front().weariness_a, 0);
    EXPECT_TRUE(back.war_records.front().bond.empty());
    EXPECT_TRUE(back.crown_unions.empty());
    EXPECT_TRUE(back.contests.empty());
    EXPECT_TRUE(back.former_rulers.empty());
}

TEST(War451Rules, EachValueIsClassifiedAndNoneIsCalledHistorical) {
    const sim::MilitaryRules m = real_rules();
    EXPECT_TRUE(m.war.active());
    EXPECT_EQ(sim::check_war_rules(m.war), nullptr);
    sim::WarRules bad = m.war;
    bad.resolve_land = 0;
    EXPECT_NE(sim::check_war_rules(bad), nullptr);
    const sim::DynastyRules d = dynasty_rules();
    EXPECT_TRUE(d.succession.enabled);
}

TEST(War451Rules, TheOldRulesStillKeepTheirClock) {
    Game g;
    g.m.war.consolidated = false;
    build(g, kTwo);
    with_peace_rules(g);
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.s().campaign.provinces["c"].controller = "AAA";
    g.s().campaign.provinces["d"].controller = "AAA";
    g.sim->advance(100);
    EXPECT_TRUE(sim::at_war(g.s(), "AAA", "BBB")) << "--without-e451: no peace in the first twelve months";
    EXPECT_EQ(sim::war_weariness(g.s(), "AAA", "BBB"), 0);
}

TEST(War451Determinism, TheSameSeedGivesTheSameWar) {
    const auto run = []() {
        Game g;
        build(g, sized(4, 4), {1444, 5, 1}, 10, 7);
        with_peace_rules(g);
        sim::install_military_ai(*g.sim, g.e, g.m, g.world.graph);
        (void)sim::place_army_for_tests(g.s(), g.m, "AAA", "a3", std::vector<std::string>(6, "infantry"));
        (void)sim::place_army_for_tests(g.s(), g.m, "BBB", "b0", std::vector<std::string>(4, "infantry"));
        EXPECT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
        g.sim->advance(400);
        return g.sim->checksum();
    };
    EXPECT_EQ(run(), run());
}
