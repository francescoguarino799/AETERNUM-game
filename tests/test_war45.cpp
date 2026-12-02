// E4.5: wars with a reason and an end, sieges in their season, cities, scorched earth, the fate of the crown
// (docs/military.md). Synthetic provinces, except those named Real*. No test forces a historical outcome.

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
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
#include "sim/save.hpp"
#include "sim/simulation.hpp"
#include "sim/war_city.hpp"
#include "sim/war_crown.hpp"
#include "sim/war_peace.hpp"
#include "sim/war_save.hpp"
#include "world/campaign.hpp"
#include "world/world_map_io.hpp"

namespace {

namespace game = aeternum::game;

[[maybe_unused]] const int kFirstDay = day_of(1444, 1, 1);

sim::EconomyRules economy_rules() {
    aeternum::geo::IssueLog log;
    return *sim::load_economy_rules(kRoot / "data/rules/economy.json", log);
}
std::shared_ptr<sim::DynastyRules> dynasty_rules() {
    aeternum::geo::IssueLog log;
    return std::make_shared<sim::DynastyRules>(*sim::load_dynasty_rules(kRoot / "data/rules/dynasty.json", kRoot / "data/rules/names.json", log));
}
sim::DiplomacyRules diplomacy_rules() {
    aeternum::geo::IssueLog log;
    return *sim::load_diplomacy_rules(kRoot / "data/rules/diplomacy.json", log);
}

// States by tag; each province to its owner, in order of the map.
struct Layout {
    std::vector<std::pair<std::string, std::string>> provinces;  // id, owner
    std::map<std::string, std::string> capitals;                 // tag -> province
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

// AAA with a, b; BBB with c, d, e. Economy and the war's rules, no AI unless asked.
void build(Game& g, const Layout& l, const sim::Date& start, std::uint64_t seed = 3) {
    sim::Setup setup;
    setup.scenario = "test";
    setup.start = start;
    setup.seed = seed;
    g.sim = std::make_unique<sim::Simulation>(campaign_of(l), setup);
    sim::install_economy(*g.sim, g.e, nullptr);
    sim::install_military(*g.sim, g.m, g.world.graph);
    for (const auto& [id, owner] : l.provinces) g.s().provinces[id].development = 10;
    for (auto& [tag, c] : g.s().countries) c.treasury = 100000000;
}

const Layout kTwoStates{{{"a", "AAA"}, {"b", "AAA"}, {"c", "BBB"}, {"d", "BBB"}, {"e", "BBB"}}, {{"AAA", "a"}, {"BBB", "e"}}};
std::vector<std::string> ids_of(const Layout& l) {
    std::vector<std::string> out;
    for (const auto& [id, owner] : l.provinces) out.push_back(id);
    return out;
}

}  // namespace

// --- war goals --------------------------------------------------------------------------------------

TEST(WarPeace, AWarOfConquestHasThatGoalFromItsFirstDay) {
    Game g;
    g.world = chain_world(ids_of(kTwoStates));
    build(g, kTwoStates, {1444, 5, 1});
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    const sim::WarRecord* w = sim::war_record(g.s(), "BBB", "AAA");
    ASSERT_NE(w, nullptr);
    EXPECT_EQ(w->goal, "territory");
    EXPECT_EQ(w->a, "AAA");
    EXPECT_EQ(w->start, g.s().today);
}

TEST(WarPeace, AClaimNamesItsProvinces) {
    Game g;
    g.world = chain_world(ids_of(kTwoStates));
    build(g, kTwoStates, {1444, 5, 1});
    g.s().campaign.provinces["d"].claims.push_back("AAA");
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    const sim::WarRecord* w = sim::war_record(g.s(), "AAA", "BBB");
    EXPECT_EQ(w->goal, "claim");
    EXPECT_EQ(w->provinces, std::vector<std::string>{"d"});
}

TEST(WarPeace, ADynasticWarAsksForTheThroneNotForLand) {
    Game g;
    g.world = chain_world(ids_of(kTwoStates));
    build(g, kTwoStates, {1444, 5, 1});
    sim::Character ruler;
    ruler.id = g.s().next_character_id++;
    ruler.nation = "BBB";
    g.s().characters[ruler.id] = ruler;
    g.s().courts["BBB"].ruler = ruler.id;
    g.s().courts["BBB"].law = "male_preference";
    g.s().treaties.push_back({g.s().next_treaty_id++, "royal_marriage", "AAA", "BBB", g.s().today, 0});
    sim::Character own;
    own.id = g.s().next_character_id++;
    own.nation = "AAA";
    g.s().characters[own.id] = own;
    g.s().courts["AAA"].ruler = own.id;  // E4.5.1: a union needs someone to wear both crowns
    g.s().courts["AAA"].law = "male_preference";
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    ASSERT_EQ(sim::war_record(g.s(), "AAA", "BBB")->goal, "dynastic");
    g.s().campaign.provinces["c"].controller = "AAA";
    const auto asked = sim::build_demands(g.s(), g.m, "AAA", "BBB", 40);
    ASSERT_FALSE(asked.empty());
    EXPECT_EQ(asked.front().kind, "personal_union");
    for (const sim::PeaceClause& c : asked) EXPECT_NE(c.kind, "cede_province") << "a war for a throne does not end like a war for land";
}

TEST(WarPeace, TheWarsOfTheDataHaveNoInventedGoal) {
    Game g;
    g.world = chain_world(ids_of(kTwoStates));
    build(g, kTwoStates, {1444, 5, 1});
    g.s().campaign.relations.push_back({"war", "AAA", "BBB", "1440-01-01", "", "", ""});
    sim::install_war_peace(*g.sim, g.e, g.m, g.d, g.world.graph);
    g.sim->advance(40);
    ASSERT_NE(sim::war_record(g.s(), "AAA", "BBB"), nullptr);
    EXPECT_EQ(sim::war_record(g.s(), "AAA", "BBB")->goal, "unstated");
}

// --- the score --------------------------------------------------------------------------------------

TEST(WarPeace, MoreArmiesAloneDoNotWinAWar) {
    Game g;
    g.world = chain_world(ids_of(kTwoStates));
    build(g, kTwoStates, {1444, 5, 1});
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    (void)sim::place_army_for_tests(g.s(), g.m, "AAA", "a", std::vector<std::string>(20, "infantry"));
    const sim::NegotiatingScore big = sim::negotiating_score(g.s(), g.m, "AAA", "BBB");
    EXPECT_EQ(big.strength, g.m.war.strength_points);
    EXPECT_EQ(big.total, g.m.war.strength_points) << "a few points, not the war";
    EXPECT_LT(big.total, g.m.war.ai_min_score) << "nothing to ask for with armies alone";
    // The smaller side that holds the land and the capital is ahead.
    g.s().campaign.provinces["a"].controller = "BBB";
    g.s().campaign.provinces["b"].controller = "BBB";
    EXPECT_GT(sim::negotiating_score(g.s(), g.m, "BBB", "AAA").total, 0);
}

TEST(WarPeace, BattlesLossesAndTheCapitalCount) {
    Game g;
    g.world = chain_world(ids_of(kTwoStates));
    build(g, kTwoStates, {1444, 5, 1});
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    sim::note_battle(g.s(), "AAA", "BBB", 100, 900);
    sim::NegotiatingScore n = sim::negotiating_score(g.s(), g.m, "AAA", "BBB");
    EXPECT_EQ(n.battles, g.m.war.battle_points);
    EXPECT_GT(n.losses, 0);
    g.s().campaign.provinces["e"].controller = "AAA";
    n = sim::negotiating_score(g.s(), g.m, "AAA", "BBB");
    EXPECT_EQ(n.capital, g.m.war.capital_points);
    EXPECT_GT(n.occupation, 0);
    const sim::NegotiatingScore other = sim::negotiating_score(g.s(), g.m, "BBB", "AAA");
    EXPECT_EQ(other.total, -n.total) << "one war, one score";
}

// --- treaties ---------------------------------------------------------------------------------------

TEST(WarPeace, ACessionMovesTheProvinceAndNothingElse) {
    Game g;
    g.world = chain_world(ids_of(kTwoStates));
    build(g, kTwoStates, {1444, 5, 1});
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.s().campaign.provinces["c"].controller = "AAA";
    g.s().campaign.provinces["d"].controller = "AAA";
    g.s().taken_from["c"] = "BBB";
    g.s().taken_from["d"] = "BBB";
    ASSERT_TRUE(sim::apply_treaty(g.s(), g.m, "AAA", "BBB", {{"cede_province", "c", "AAA"}}, false).ok);
    EXPECT_FALSE(sim::at_war(g.s(), "AAA", "BBB"));
    const auto& p = g.s().campaign.provinces;
    EXPECT_EQ(p.at("c").owner, "AAA");
    EXPECT_TRUE(p.at("c").controller.empty()) << "no owner and controller out of step";
    EXPECT_EQ(p.at("d").owner, "BBB") << "occupied, not ceded: it goes back";
    EXPECT_TRUE(p.at("d").controller.empty());
    EXPECT_EQ(g.s().ceded_from.at("c"), "BBB");
    EXPECT_EQ(sim::war_record(g.s(), "AAA", "BBB"), nullptr);
    EXPECT_NE(sim::truce_between(g.s(), "AAA", "BBB"), nullptr);
    EXPECT_FALSE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok) << "the truce holds";
}

TEST(WarPeace, ACededCapitalGivesTheLoserAnother) {
    Game g;
    g.world = chain_world(ids_of(kTwoStates));
    build(g, kTwoStates, {1444, 5, 1});
    g.s().provinces["d"].development = 20;
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    ASSERT_TRUE(sim::apply_treaty(g.s(), g.m, "AAA", "BBB", {{"cede_province", "e", "AAA"}}, false).ok);
    EXPECT_EQ(g.s().campaign.nation("BBB")->capital, "d") << "the most developed left";
}

TEST(WarPeace, ATreatyThatMakesNoSenseIsRefused) {
    Game g;
    g.world = chain_world(ids_of(kTwoStates));
    build(g, kTwoStates, {1444, 5, 1});
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    const auto bad = [&](const std::vector<sim::PeaceClause>& terms) { return !sim::validate_terms(g.s(), g.m, "AAA", "BBB", terms).ok; };
    EXPECT_TRUE(bad({{"cede_province", "c", "AAA"}, {"cede_province", "c", "AAA"}})) << "twice";
    EXPECT_TRUE(bad({{"cede_province", "nowhere", "AAA"}}));
    EXPECT_TRUE(bad({{"cede_province", "a", "AAA"}})) << "already its own";
    EXPECT_TRUE(bad({{"cede_province", "c", "AAA"}, {"cede_province", "d", "AAA"}, {"cede_province", "e", "AAA"}})) << "its last province";
    EXPECT_TRUE(bad({{"liberate_state", "c", "ZZZ"}})) << "a state that does not exist";
    EXPECT_TRUE(bad({{"reparations", {}, "AAA", 0, 10}}));
    EXPECT_TRUE(bad({{"ransom", {}, {}, 100, 0, 999}})) << "no such prisoner";
    EXPECT_TRUE(bad({{"made_up"}}));
    g.s().campaign.provinces["c"].controller = "CCC";
    EXPECT_TRUE(bad({{"cede_province", "c", "AAA"}})) << "held by a third state";
    EXPECT_FALSE(sim::validate_terms(g.s(), g.m, "AAA", "CCC", {}).ok) << "not at war";
    EXPECT_FALSE(sim::apply_treaty(g.s(), g.m, "AAA", "BBB", {{"made_up"}}, false).ok);
    EXPECT_TRUE(sim::at_war(g.s(), "AAA", "BBB")) << "a refused treaty ends no war";
}

TEST(WarPeace, ReparationsArePaidMonthByMonthAndMakeNoMoney) {
    Game g;
    g.world = chain_world(ids_of(kTwoStates));
    build(g, kTwoStates, {1444, 5, 28});
    sim::install_war_peace(*g.sim, g.e, g.m, g.d, g.world.graph);
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    ASSERT_TRUE(sim::apply_treaty(g.s(), g.m, "AAA", "BBB", {{"reparations", {}, "BBB", 1000, 3}}, false).ok);
    ASSERT_EQ(g.s().reparations.size(), 1u);
    // Direct: what one loses the other gets.
    const std::int64_t a0 = g.s().countries["AAA"].treasury, b0 = g.s().countries["BBB"].treasury;
    EXPECT_EQ(sim::pay_between_states(g.s(), "BBB", "AAA", 1000, "reparations"), 1000);
    EXPECT_EQ(g.s().countries["AAA"].treasury - a0, b0 - g.s().countries["BBB"].treasury);
    g.sim->advance(100);
    EXPECT_TRUE(g.s().reparations.empty()) << "three months and it is over";
    // A broke state pays what it has.
    g.s().countries["BBB"].treasury = 300;
    EXPECT_EQ(sim::pay_between_states(g.s(), "BBB", "AAA", 1000, "reparations"), 300);
    EXPECT_EQ(g.s().countries["BBB"].treasury, 0);
}

TEST(WarPeace, AStateIsFreedOnlyWhereItHasARight) {
    Game g;
    Layout l = kTwoStates;
    l.capitals["FRE"] = "";
    g.world = chain_world(ids_of(l));
    build(g, l, {1444, 5, 1});
    g.s().countries["FRE"];
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    EXPECT_FALSE(sim::validate_terms(g.s(), g.m, "AAA", "BBB", {{"liberate_state", "c", "FRE"}}).ok) << "no tie to it";
    g.s().campaign.provinces["c"].claims.push_back("FRE");
    ASSERT_TRUE(sim::apply_treaty(g.s(), g.m, "AAA", "BBB", {{"liberate_state", "c", "FRE"}}, false).ok);
    EXPECT_EQ(g.s().campaign.provinces.at("c").owner, "FRE");
    EXPECT_EQ(sim::provinces_held(g.s(), "FRE"), 1);
}

TEST(WarPeace, VassalageAndIndependenceAreRelations) {
    Game g;
    g.world = chain_world(ids_of(kTwoStates));
    build(g, kTwoStates, {1444, 5, 1});
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    ASSERT_TRUE(sim::apply_treaty(g.s(), g.m, "AAA", "BBB", {{"vassalize", {}, "BBB"}}, false).ok);
    bool bound = false;
    for (const auto& r : g.s().campaign.relations) bound = bound || (r.type == "vassal" && r.a == "BBB" && r.b == "AAA");
    EXPECT_TRUE(bound);
    // No truce is needed to see that a bond now stands between them.
    EXPECT_FALSE(sim::declare_war(g.s(), g.m, "BBB", "AAA", false).ok);
}

// --- negotiation ------------------------------------------------------------------------------------

TEST(WarPeace, ALoserRefusesTooMuchAndSaysWhatItWouldSign) {
    Game g;
    g.world = chain_world(ids_of(kTwoStates));
    build(g, kTwoStates, {1444, 5, 1});
    for (auto& [tag, c] : g.s().countries) c.last_month.tax = 10000;
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.s().campaign.provinces["c"].controller = "AAA";
    const sim::PeaceAnswer too_much = sim::weigh_offer(g.s(), g.m, g.d, "BBB", "AAA", {{"cede_province", "c", "AAA"}, {"cede_province", "d", "AAA"}});
    EXPECT_FALSE(too_much.accepted);
    EXPECT_FALSE(too_much.reason.empty());
    ASSERT_FALSE(too_much.counter.empty()) << "a counter-offer";
    EXPECT_LT(sim::terms_cost(g.s(), g.m, "BBB", too_much.counter), sim::terms_cost(g.s(), g.m, "BBB", {{"cede_province", "c", "AAA"}, {"cede_province", "d", "AAA"}}));
    // Worse off, it bears more.
    g.s().campaign.provinces["d"].controller = "AAA";
    g.s().campaign.provinces["e"].controller = "AAA";
    EXPECT_TRUE(sim::weigh_offer(g.s(), g.m, g.d, "BBB", "AAA", {{"cede_province", "c", "AAA"}}).accepted);
}

TEST(WarPeace, AWinnerWantsSomethingForStopping) {
    Game g;
    g.m.war.consolidated = false;  // the rule of E4.5, by the clock (--without-e451); E4.5.1 in test_war451.cpp
    g.world = chain_world(ids_of(kTwoStates));
    build(g, kTwoStates, {1444, 5, 1});
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.s().campaign.provinces["c"].controller = "AAA";
    g.s().campaign.provinces["d"].controller = "AAA";
    EXPECT_FALSE(sim::weigh_offer(g.s(), g.m, g.d, "AAA", "BBB", {{"status_quo"}}).accepted);
    // After years of war, even that.
    g.s().war_records.front().start = g.s().today - 365 * 5;
    EXPECT_TRUE(sim::weigh_offer(g.s(), g.m, g.d, "AAA", "BBB", {{"status_quo"}}).accepted);
}

TEST(WarPeace, TheAiEndsAWarItHasWonByTreaty) {
    Game g;
    g.m.war.consolidated = false;  // the rule of E4.5, by the clock (--without-e451); E4.5.1 in test_war451.cpp
    g.world = chain_world(ids_of(kTwoStates));
    build(g, kTwoStates, {1444, 5, 1});
    for (auto& [tag, c] : g.s().countries) c.last_month.tax = 10000;
    sim::install_war_peace(*g.sim, g.e, g.m, g.d, g.world.graph);
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.s().war_records.front().start = g.s().today - 400;
    g.s().campaign.provinces["c"].controller = "AAA";
    g.s().taken_from["c"] = "BBB";
    g.s().campaign.provinces["d"].controller = "AAA";
    g.s().taken_from["d"] = "BBB";
    (void)sim::place_army_for_tests(g.s(), g.m, "AAA", "c", {"infantry", "infantry"});
    g.sim->advance(100);
    EXPECT_FALSE(sim::at_war(g.s(), "AAA", "BBB"));
    EXPECT_GT(g.s().ai_diagnostics["war:treaties_on_demand"] + g.s().ai_diagnostics["war:treaties_on_counter"], 0);
    EXPECT_EQ(g.s().campaign.provinces.at("c").owner, "AAA");
}

TEST(WarPeace, AWinnerDoesNotStopToTalkWithACapitalAboutToFall) {
    Game g;
    g.m.war.consolidated = false;  // the rule of E4.5, by the clock (--without-e451); E4.5.1 in test_war451.cpp
    g.world = chain_world(ids_of(kTwoStates));
    build(g, kTwoStates, {1444, 5, 1});
    for (auto& [tag, c] : g.s().countries) c.last_month.tax = 10000;
    sim::install_war_peace(*g.sim, g.e, g.m, g.d, g.world.graph);
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.s().war_records.front().start = g.s().today - 400;
    g.s().campaign.provinces["c"].controller = "AAA";
    g.s().campaign.provinces["d"].controller = "AAA";
    (void)sim::place_army_for_tests(g.s(), g.m, "AAA", "e", std::vector<std::string>(10, "infantry"));
    g.sim->advance(62);
    EXPECT_GT(g.s().ai_diagnostics["war:waits_for_the_siege"], 0);
    EXPECT_TRUE(sim::at_war(g.s(), "AAA", "BBB")) << "still fighting";
    // Worn out, it stops waiting.
    g.s().war_records.front().start = g.s().today - 365 * 6;
    const std::int64_t waited = g.s().ai_diagnostics["war:waits_for_the_siege"];
    g.sim->advance(100);
    EXPECT_EQ(g.s().ai_diagnostics["war:waits_for_the_siege"], waited);
}

TEST(WarPeace, ThePlayerAnswersForItself) {
    Game g;
    g.world = chain_world(ids_of(kTwoStates));
    build(g, kTwoStates, {1444, 5, 1});
    g.s().player = "AAA";
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    ASSERT_TRUE(sim::offer_peace(g.s(), g.m, g.d, "BBB", "AAA", {{"status_quo"}}).ok);
    ASSERT_EQ(g.s().peace_offers.size(), 1u);
    EXPECT_TRUE(sim::at_war(g.s(), "AAA", "BBB")) << "nothing signed yet";
    const std::uint64_t first = g.s().peace_offers.front().id;
    ASSERT_TRUE(sim::answer_peace_offer(g.s(), g.m, first, false).ok);
    EXPECT_TRUE(sim::at_war(g.s(), "AAA", "BBB"));
    EXPECT_TRUE(g.s().peace_offers.empty());
    ASSERT_TRUE(sim::offer_peace(g.s(), g.m, g.d, "BBB", "AAA", {{"status_quo"}}).ok);
    ASSERT_TRUE(sim::answer_peace_offer(g.s(), g.m, g.s().peace_offers.front().id, true).ok);
    EXPECT_FALSE(sim::at_war(g.s(), "AAA", "BBB"));
    // The player's offer that the AI refuses comes back as a counter-offer.
    g.s().truces.clear();
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.s().campaign.provinces["a"].controller = "BBB";
    g.s().campaign.provinces["b"].controller = "BBB";
    EXPECT_FALSE(sim::offer_peace(g.s(), g.m, g.d, "AAA", "BBB", {{"status_quo"}}).ok);
    EXPECT_FALSE(g.s().peace_offers.empty()) << "what it would sign instead";
}

// --- demobilisation ---------------------------------------------------------------------------------

namespace {
int regiments(Game& g, const std::string& tag) { return sim::regiments_of(g.s(), tag); }
}  // namespace

TEST(WarPeace, AfterThePeaceAnArmyGoesDownLittleByLittle) {
    Game g;
    g.world = chain_world(ids_of(kTwoStates));
    build(g, kTwoStates, {1444, 5, 1});
    for (auto& [tag, c] : g.s().countries) c.last_month.tax = 2000;
    sim::install_war_peace(*g.sim, g.e, g.m, g.d, g.world.graph);
    (void)sim::place_army_for_tests(g.s(), g.m, "AAA", "a", std::vector<std::string>(12, "infantry"));
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.sim->advance(35);
    EXPECT_EQ(regiments(g, "AAA"), 12) << "at war nobody stands down";
    ASSERT_TRUE(sim::make_peace(g.s(), "AAA", "BBB", false).ok);
    g.sim->advance(35);
    EXPECT_EQ(regiments(g, "AAA"), 12) << "not at once";
    int previous = 12, largest_step = 0;
    for (int month = 0; month < 30; ++month) {
        g.sim->advance(30);
        largest_step = std::max(largest_step, previous - regiments(g, "AAA"));
        previous = regiments(g, "AAA");
    }
    EXPECT_LT(previous, 12);
    EXPECT_GE(previous, 1) << "a garrison stays";
    EXPECT_LE(largest_step, 3) << "never disbanded all at once";
    EXPECT_EQ(previous, sim::establishment_target(g.s(), "AAA", -1));
}

TEST(WarPeace, AThreatenedStateKeepsMoreThanOneWithNoEnemies) {
    const auto target_with = [](int neighbour_regiments, int opinion_points) {
        Game g;
        g.world = chain_world(ids_of(kTwoStates));
        build(g, kTwoStates, {1444, 5, 1});
        for (auto& [tag, c] : g.s().countries) c.last_month.tax = 200000;
        for (auto& [id, pe] : g.s().provinces) pe.development = 100;  // a realm with room for the difference
        if (neighbour_regiments > 0) (void)sim::place_army_for_tests(g.s(), g.m, "BBB", "c", std::vector<std::string>(static_cast<std::size_t>(neighbour_regiments), "infantry"));
        g.s().opinion_events["AAA>BBB"] = opinion_points;
        return sim::weigh_establishment(g.s(), g.e, g.m, g.d, *g.world.graph, "AAA").target;
    };
    EXPECT_GT(target_with(60, -100), target_with(0, 0));
    EXPECT_GT(target_with(60, -100), target_with(60, 100)) << "a friend frightens less";
}

TEST(WarPeace, APoorStateCutsDeeper) {
    const auto target_with = [](std::int64_t income, bool debts) {
        Game g;
        g.world = chain_world(ids_of(kTwoStates));
        build(g, kTwoStates, {1444, 5, 1});
        g.s().countries["AAA"].last_month.tax = income;
        for (auto& [id, pe] : g.s().provinces) pe.development = 100;
        if (debts) g.s().countries["AAA"].loans.push_back(1000);
        return sim::weigh_establishment(g.s(), g.e, g.m, g.d, *g.world.graph, "AAA").target;
    };
    EXPECT_LT(target_with(1000, false), target_with(500000, false));
    EXPECT_LE(target_with(20000, true), target_with(20000, false));
    EXPECT_GE(target_with(0, false), 1) << "never below a garrison of its lands";
}

TEST(WarPeace, ThePlayerIsNeverStoodDown) {
    Game g;
    g.world = chain_world(ids_of(kTwoStates));
    build(g, kTwoStates, {1444, 5, 1});
    g.s().player = "AAA";
    sim::install_war_peace(*g.sim, g.e, g.m, g.d, g.world.graph);
    (void)sim::place_army_for_tests(g.s(), g.m, "AAA", "a", std::vector<std::string>(40, "infantry"));
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.sim->advance(35);
    ASSERT_TRUE(sim::make_peace(g.s(), "AAA", "BBB", false).ok);
    g.sim->advance(400);
    EXPECT_EQ(regiments(g, "AAA"), 40) << "it pays for them, it keeps them";
}

TEST(WarPeace, TheStateRearmsWhenTheWorldChanges) {
    Game g;
    g.world = chain_world(ids_of(kTwoStates));
    build(g, kTwoStates, {1444, 5, 1});
    for (auto& [tag, c] : g.s().countries) c.last_month.tax = 200000;
    const int quiet = sim::weigh_establishment(g.s(), g.e, g.m, g.d, *g.world.graph, "AAA").target;
    (void)sim::place_army_for_tests(g.s(), g.m, "BBB", "c", std::vector<std::string>(60, "infantry"));
    g.s().opinion_events["AAA>BBB"] = -100;
    EXPECT_GT(sim::weigh_establishment(g.s(), g.e, g.m, g.d, *g.world.graph, "AAA").target, quiet);
}

// --- saves ------------------------------------------------------------------------------------------

TEST(WarPeace, ATreatyAtWorkSurvivesASave) {
    const World w = chain_world(ids_of(kTwoStates));
    sim::GameState s;
    {
        sim::WarRecord record;
        record.a = "AAA";
        record.b = "BBB";
        record.goal = "claim";
        record.provinces = {"c"};
        record.start = 5;
        record.battles_a = 1;
        record.battles_b = 2;
        record.losses_a = 30;
        record.losses_b = 40;
        s.war_records.push_back(record);
    }
    s.peace_offers.push_back({7, "AAA", "BBB", {{"cede_province", "c", "AAA"}}, 3, 9, 0, {}});
    s.next_peace_offer_id = 8;
    s.reparations.push_back({"BBB", "AAA", 500, 11});
    s.establishments["AAA"] = {12, 44, 300, true};
    s.ceded_from["c"] = "BBB";
    sim::GameState back;
    sim::war_state_load(sim::war_state_dump(s), back);
    ASSERT_EQ(back.war_records.size(), 1u);
    EXPECT_EQ(back.war_records[0].goal, "claim");
    EXPECT_EQ(back.war_records[0].provinces, std::vector<std::string>{"c"});
    EXPECT_EQ(back.war_records[0].losses_b, 40);
    ASSERT_EQ(back.peace_offers.size(), 1u);
    EXPECT_EQ(back.peace_offers[0].clauses[0].province, "c");
    EXPECT_EQ(back.next_peace_offer_id, 8u);
    EXPECT_EQ(back.reparations[0].months_left, 11);
    EXPECT_EQ(back.establishments["AAA"].target, 12);
    EXPECT_TRUE(back.establishments["AAA"].at_war);
    EXPECT_EQ(back.ceded_from["c"], "BBB");
}

TEST(WarPeace, RulesAreClassified) {
    const sim::MilitaryRules m = real_rules();
    EXPECT_TRUE(m.war.enabled);
    EXPECT_EQ(sim::check_war_rules(m.war), nullptr);
    std::ifstream in(kRoot / "data/rules/military.json");
    auto j = nlohmann::json::parse(in);
    const auto dir = std::filesystem::temp_directory_path() / "aeternum_e45_rules";
    std::filesystem::create_directories(dir);
    j["war"]["classification"].erase("demand_share");
    std::ofstream(dir / "military.json") << j.dump();
    aeternum::geo::IssueLog log;
    EXPECT_FALSE(sim::load_military_rules(dir / "military.json", log).has_value());
    std::filesystem::remove_all(dir);
    // Those taken from another rule of the game stay equal to it.
    std::ifstream din(kRoot / "data/rules/diplomacy.json");
    const auto dip = nlohmann::json::parse(din);
    (void)dip;
    EXPECT_EQ(m.war.garrison_ration_per_1000, m.campaign.ration_per_1000);
    EXPECT_EQ(m.war.garrison_fuel_per_1000, m.campaign.fuel_per_1000);
    EXPECT_EQ(m.war.city_men_per_development, m.campaign.men_per_development);
}


// --- sieges in their place and season -------------------------------------------------------------------

namespace {
const auto kFrozen = year_of(-38, -20, 20);   // cold all year round
const auto kSummer = year_of(25, 26, 30);     // nothing to complain of
const Layout kCapitalWar{{{"a", "AAA"}, {"b", "AAA"}, {"c", "BBB"}, {"d", "BBB"}}, {{"AAA", "a"}, {"BBB", "c"}}};

struct Siege {
    int progress = 0, garrison_losses = 0, pace = 0;
    bool under = false;
};
// AAA's strong army under the walls of BBB's capital, days days.
Siege besiege(const std::array<world::MonthClimate, 12>& months, const sim::Date& start, int days, int fatigue = 0, std::int64_t grain = -1, std::int64_t wood = -1, bool enabled = true) {
    Game g;
    g.world = chain_world(ids_of(kCapitalWar), months);
    g.m.war.enabled = enabled;
    build(g, kCapitalWar, start);
    if (enabled) sim::install_war_city(*g.sim, g.m, g.world.graph);
    const std::uint64_t army = sim::place_army_for_tests(g.s(), g.m, "AAA", "c", std::vector<std::string>(10, "infantry"));
    g.s().armies.at(army).fatigue.level = fatigue;
    if (grain >= 0) g.s().province_goods["c"].goods["grain"].stock = grain;
    if (wood >= 0) g.s().province_goods["c"].goods["wood"].stock = wood;
    EXPECT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    for (int d = 0; d < days; ++d) {
        if (fatigue > 0 && g.s().armies.count(army)) g.s().armies.at(army).fatigue.level = fatigue;  // held there, to read its effect alone
        g.sim->advance(1);
    }
    Siege out;
    const auto o = g.s().occupations.find("c");
    if (o != g.s().occupations.end()) {
        out.under = o->second.fortified;
        out.progress = o->second.progress;
        out.garrison_losses = o->second.garrison_losses;
        out.pace = o->second.pace;
    }
    return out;
}
}  // namespace

TEST(WarSiege, TheSeasonSlowsTheWorkAndNeverStopsIt) {
    const sim::WarRules& r = real_rules().war;
    EXPECT_EQ(sim::siege_pace_permille(r, 1000, 0, 0, 0), 1000) << "a dry summer on a plain, with fresh men: as before";
    EXPECT_LT(sim::siege_pace_permille(r, 1500, 0, 0, 0), 1000) << "mud, snow, height: E4.1's harshness";
    EXPECT_LT(sim::siege_pace_permille(r, 1000, 2000, 0, 0), 1000) << "frozen ground";
    EXPECT_LT(sim::siege_pace_permille(r, 1000, 0, 1500, 0), 1000) << "heat";
    EXPECT_LT(sim::siege_pace_permille(r, 1000, 0, 0, 80000), 1000) << "tired besiegers";
    EXPECT_EQ(sim::siege_pace_permille(r, 5000, 3000, 2000, 100000), r.siege_min_pace) << "never stopped by the season alone";
}

TEST(WarSiege, ASummerSiegeGoesFasterThanAWinterOne) {
    const Siege summer = besiege(kSummer, {1444, 6, 2}, 40);
    const Siege winter = besiege(kFrozen, {1444, 12, 2}, 40);
    ASSERT_TRUE(summer.under);
    ASSERT_TRUE(winter.under);
    EXPECT_GT(summer.progress, winter.progress);
    EXPECT_LT(winter.pace, summer.pace);
}

TEST(WarSiege, HighGroundIsHarderToBesiege) {
    const auto with_height = [](int height) {
        Game g;
        g.world = make_world({{"a", 0, kMild}, {"c", 1, kMild}}, {{0, 1, static_cast<std::int16_t>(height), static_cast<std::int16_t>(height)}});
        const Layout l{{{"a", "AAA"}, {"c", "BBB"}}, {{"AAA", "a"}, {"BBB", "c"}}};
        build(g, l, {1444, 7, 1});
        return sim::siege_pace_today(g.s(), g.m, *g.world.graph, "c", "AAA");
    };
    EXPECT_LE(with_height(3000), with_height(100));
}

TEST(WarSiege, TiredBesiegersWorkLess) {
    EXPECT_GT(besiege(kSummer, {1444, 6, 2}, 30).progress, besiege(kSummer, {1444, 6, 2}, 30, 90000).progress);
}

TEST(WarSiege, AGarrisonWithStoresOutlastsOneWithout) {
    const Siege fed = besiege(kSummer, {1444, 6, 2}, 65, 0, 100000000, 100000000);
    const Siege starving = besiege(kSummer, {1444, 6, 2}, 65, 0, 0, 0);
    ASSERT_TRUE(fed.under);
    EXPECT_GT(starving.garrison_losses, fed.garrison_losses);
}

TEST(WarSiege, InTheColdAGarrisonNeedsFuelNotAnArmysExposure) {
    const Siege warm = besiege(kFrozen, {1444, 12, 2}, 65, 0, 100000000, 100000000);
    const Siege freezing = besiege(kFrozen, {1444, 12, 2}, 65, 0, 100000000, 0);
    EXPECT_GT(freezing.garrison_losses, warm.garrison_losses);
}

TEST(WarSiege, TheGarrisonEatsRealGrain) {
    Game g;
    g.world = chain_world(ids_of(kCapitalWar), kSummer);
    build(g, kCapitalWar, {1444, 6, 2});
    sim::install_war_city(*g.sim, g.m, g.world.graph);
    (void)sim::place_army_for_tests(g.s(), g.m, "AAA", "c", std::vector<std::string>(10, "infantry"));
    auto& grain = g.s().province_goods["c"].goods["grain"];
    grain.stock = 1000000;
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.sim->advance(32);
    EXPECT_LT(grain.stock, 1000000);
    EXPECT_EQ(grain.foraged, 1000000 - grain.stock) << "an outflow of its own, as for armies";
}

TEST(WarSiege, AReliefArmySuspendsTheSiege) {
    Game g;
    g.world = chain_world(ids_of(kCapitalWar), kSummer);
    build(g, kCapitalWar, {1444, 6, 2});
    (void)sim::place_army_for_tests(g.s(), g.m, "AAA", "c", std::vector<std::string>(10, "infantry"));
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.sim->advance(20);
    (void)sim::place_army_for_tests(g.s(), g.m, "BBB", "c", {"infantry"});
    const auto view = sim::siege_view(g.s(), g.m, "c");  // as long as it stands there
    ASSERT_TRUE(view.has_value());
    EXPECT_EQ(view->daily, 0);
    EXPECT_EQ(view->phase, sim::SiegePhase::Suspended);
}

TEST(WarSiege, WithoutTheRulesASiegeIsWhatItWas) {
    const Siege old = besiege(kSummer, {1444, 6, 2}, 40, 0, -1, -1, false);
    EXPECT_EQ(old.pace, 1000);
    EXPECT_GT(old.progress, 0);
}

// --- cities -------------------------------------------------------------------------------------------

namespace {
const Layout kCities{{{"cap", "AAA"}, {"town", "AAA"}, {"farm", "AAA"}, {"far", "BBB"}, {"ecap", "BBB"}}, {{"AAA", "cap"}, {"BBB", "ecap"}}};
Game cities_game(const sim::Date& start = {1444, 6, 2}) {
    Game g;
    g.world = chain_world(ids_of(kCities), kSummer);
    build(g, kCities, start);
    sim::install_war_city(*g.sim, g.m, g.world.graph);
    g.s().provinces["town"].development = 10;
    g.s().provinces["farm"].development = 2;  // below the threshold: no town here
    return g;
}
}  // namespace

TEST(WarCity, NotEveryProvinceIsACity) {
    Game g = cities_game();
    EXPECT_EQ(sim::urban_class(g.s(), g.m.war, "cap"), sim::UrbanClass::Capital);
    EXPECT_EQ(sim::urban_class(g.s(), g.m.war, "town"), sim::UrbanClass::Town);
    EXPECT_EQ(sim::urban_class(g.s(), g.m.war, "farm"), sim::UrbanClass::None);
    EXPECT_EQ(sim::city_capacity(g.s(), g.m.war, "farm"), 0);
    EXPECT_GT(sim::city_capacity(g.s(), g.m.war, "cap"), sim::city_capacity(g.s(), g.m.war, "town")) << "a capital of the same size holds more";
}

TEST(WarCity, TheTiersFollowWhatStands) {
    const sim::WarRules& r = real_rules().war;
    EXPECT_EQ(sim::city_tier(r, 1000), sim::CityTier::Intact);
    EXPECT_EQ(sim::city_tier(r, 600), sim::CityTier::Damaged);
    EXPECT_EQ(sim::city_tier(r, 300), sim::CityTier::Devastated);
    EXPECT_EQ(sim::city_tier(r, 50), sim::CityTier::Ruined);
}

TEST(WarCity, AWholeCityGivesMoreThanARuin) {
    Game g = cities_game();
    const std::uint64_t army = sim::place_army_for_tests(g.s(), g.m, "AAA", "town", {"infantry"});
    const sim::Army& a = g.s().armies.at(army);
    const int whole = sim::city_shelter(g.s(), g.m.war, a);
    EXPECT_EQ(whole, 1000);
    g.s().cities["town"].integrity = 600;
    const int damaged = sim::city_shelter(g.s(), g.m.war, a);
    g.s().cities["town"].integrity = 300;
    const int devastated = sim::city_shelter(g.s(), g.m.war, a);
    EXPECT_GT(whole, damaged);
    EXPECT_GT(damaged, devastated);
    g.s().armies.at(army).province = "farm";
    EXPECT_EQ(sim::city_shelter(g.s(), g.m.war, g.s().armies.at(army)), 0) << "no town, no roof";
}

TEST(WarCity, AnArmyTooLargeForTheCityGetsLess) {
    Game g = cities_game();
    const std::uint64_t small = sim::place_army_for_tests(g.s(), g.m, "AAA", "town", {"infantry"});
    EXPECT_EQ(sim::city_shelter(g.s(), g.m.war, g.s().armies.at(small)), 1000);
    (void)sim::place_army_for_tests(g.s(), g.m, "AAA", "town", std::vector<std::string>(30, "infantry"));
    const int crowded = sim::city_shelter(g.s(), g.m.war, g.s().armies.at(small));
    EXPECT_LT(crowded, 200) << "the room is the city's, shared";
    EXPECT_GT(crowded, 0);
}

TEST(WarCity, AnArmyRecoversFasterInACity) {
    const auto rest = [](const char* where, int integrity) {
        Game g = cities_game();
        if (integrity < 1000) g.s().cities["town"].integrity = integrity;
        const std::uint64_t army = sim::place_army_for_tests(g.s(), g.m, "AAA", where, {"infantry"});
        g.s().armies.at(army).fatigue.level = 80000;
        g.sim->advance(5);
        return g.s().armies.at(army).fatigue.level;
    };
    const int city = rest("town", 1000), ruin = rest("town", 100), field = rest("farm", 1000);
    EXPECT_LT(city, ruin);
    EXPECT_LE(ruin, field);
    EXPECT_GT(city, 0) << "progressive, not at once";
}

TEST(WarCity, ACityGivesARoofAgainstTheCold) {
    const auto frozen = [](const char* where) {
        Game g;
        g.world = chain_world(ids_of(kCities), kFrozen);
        build(g, kCities, {1444, 12, 2});
        sim::install_war_city(*g.sim, g.m, g.world.graph);
        g.s().provinces["farm"].development = 2;
        const std::uint64_t army = sim::place_army_for_tests(g.s(), g.m, "AAA", where, {"infantry"});
        g.sim->advance(45);
        return g.s().armies.count(army) ? g.s().armies.at(army).exposure.cold : 1000000;
    };
    EXPECT_LT(frozen("town"), frozen("farm"));
}

TEST(WarCity, AConqueredPlaceFeedsAnArmyOnlyWithWhatItHas) {
    const auto supply_in = [](std::int64_t grain) {
        Game g = cities_game();
        ([&] {
            EXPECT_TRUE(sim::declare_war(g.s(), g.m, "BBB", "AAA", false).ok);
            g.s().campaign.provinces["town"].controller = "BBB";
            g.s().taken_from["town"] = "AAA";
        })();
        const std::uint64_t army = sim::place_army_for_tests(g.s(), g.m, "BBB", "town", {"infantry"});
        g.s().province_goods["town"].goods["grain"].stock = grain;
        g.s().province_goods["town"].goods["grain"].troops = 10000;
        g.s().province_goods["town"].goods["grain"].requisitioned = std::min<std::int64_t>(grain, 10000);
        return sim::supply_of(g.s(), g.m, g.s().armies.at(army));
    };
    EXPECT_EQ(supply_in(100000), 1000) << "full stores, fed";
    EXPECT_EQ(supply_in(0), 0) << "stores burnt or eaten, nothing: taking a place is not a supply line";
}

TEST(WarCity, AnArmyTopsUpFromTheStoresOfACityItTook) {
    Game g = cities_game();
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "BBB", "AAA", false).ok);
    g.s().campaign.provinces["town"].controller = "BBB";
    const std::uint64_t army = sim::place_army_for_tests(g.s(), g.m, "BBB", "town", {"infantry"});
    auto& grain = g.s().province_goods["town"].goods["grain"];
    grain.stock = 1000000;
    const std::int64_t money = g.s().countries["BBB"].treasury;
    ASSERT_GT(money, 0);
    g.sim->advance(32);
    EXPECT_GT(g.s().armies.at(army).campaign.provisions, 0);
    EXPECT_LE(g.s().armies.at(army).campaign.provisions + grain.stock, 1000000) << "no grain made";
    EXPECT_GT(g.s().ai_diagnostics["war:armies_supplied_in_cities"], 0);
    // Nothing there, nothing taken.
    Game h = cities_game();
    ASSERT_TRUE(sim::declare_war(h.s(), h.m, "BBB", "AAA", false).ok);
    h.s().campaign.provinces["town"].controller = "BBB";
    const std::uint64_t other = sim::place_army_for_tests(h.s(), h.m, "BBB", "town", {"infantry"});
    h.s().province_goods["town"].goods["grain"].stock = 0;
    h.sim->advance(32);
    EXPECT_EQ(h.s().armies.at(other).campaign.provisions, 0);
}

// Under a roof it already has, quarters spare no men: where lodging is dearer than what it saves, the AI does not pay
// for it. (In the worst cold the fuel and fodder saved can pay for it anyway: that is a fair bargain, not a mistake.)
TEST(WarCity, TheAiDoesNotPayForQuartersUnderACitysRoof) {
    const auto plan_in = [](const char* where, int lodging_tenths) {
        Game g;
        g.m.campaign.lodging_per_1000 = g.m.campaign.lodging_per_1000 * lodging_tenths / 10;
        g.world = chain_world(ids_of(kCities), kFrozen);
        build(g, kCities, {1444, 11, 2});
        g.s().provinces["farm"].development = 6;
        const std::uint64_t army = sim::place_army_for_tests(g.s(), g.m, "AAA", where, {"infantry", "infantry"});
        for (auto& [tag, c] : g.s().countries) c.last_month.tax = 100000;
        return sim::season_plan(g.s(), g.m, *g.world.graph, g.s().armies.at(army), g.s().countries["AAA"].last_month);
    };
    // There is a price at which it pays for a roof it lacks and not for one it has; and never the other way round.
    bool found = false;
    for (int tenths = 10; tenths <= 60; ++tenths) {
        const bool farm = plan_in("farm", tenths).quarters, town = plan_in("town", tenths).quarters;
        EXPECT_FALSE(town && !farm) << "at " << tenths;
        found = found || (farm && !town);
    }
    EXPECT_TRUE(found);
}

TEST(WarCity, RegimentsRefitOnlyInACityThatStands) {
    Game g = cities_game();
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "BBB", "AAA", false).ok);
    g.s().campaign.provinces["town"].controller = "BBB";
    const std::uint64_t army = sim::place_army_for_tests(g.s(), g.m, "BBB", "town", {"infantry"});
    const sim::Army& a = g.s().armies.at(army);
    EXPECT_TRUE(sim::city_can_refit(g.s(), a));
    g.s().cities["town"].integrity = g.m.war.city_refit_integrity - 1;
    EXPECT_FALSE(sim::city_can_refit(g.s(), a));
    g.s().cities["town"].integrity = 1000;
    g.s().campaign.provinces["town"].controller.clear();
    EXPECT_FALSE(sim::city_can_refit(g.s(), a)) << "not while the enemy holds it";
}

TEST(WarCity, AStormDamagesACitySurrenderDoesNot) {
    Game g;
    g.world = chain_world(ids_of(kCapitalWar), kSummer);
    build(g, kCapitalWar, {1444, 6, 2});
    (void)sim::place_army_for_tests(g.s(), g.m, "AAA", "c", std::vector<std::string>(30, "infantry"));
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.sim->advance(1);
    g.s().occupations.at("c").progress = 999;
    g.sim->advance(3);
    ASSERT_EQ(g.s().campaign.provinces.at("c").controller, "AAA");
    EXPECT_EQ(sim::city_integrity(g.s(), "c"), 1000 - g.m.war.siege_storm_damage);
    EXPECT_EQ(g.s().campaign.provinces.at("c").owner, "BBB") << "control is not ownership";
}

// --- scorched earth -----------------------------------------------------------------------------------

namespace {
std::int64_t stock_of(Game& g, const char* province, const char* good) { return g.s().province_goods[province].goods[good].stock; }
Game at_war_stocked() {
    Game g = cities_game({1444, 6, 25});
    for (const char* p : {"cap", "town", "farm"}) {
        g.s().province_goods[p].market = "m";
        for (const char* good : {"grain", "wood"}) g.s().province_goods[p].goods[good].stock = 1000000;
    }
    EXPECT_TRUE(sim::declare_war(g.s(), g.m, "BBB", "AAA", false).ok);
    return g;
}
}  // namespace

TEST(WarScorch, EvacuationMovesTheStoresAndMakesNothing) {
    Game g = at_war_stocked();
    ASSERT_TRUE(sim::order_scorch(g.s(), g.m, "AAA", "town", 1, false).ok);
    EXPECT_EQ(g.s().cities["town"].order_level, 1);
    g.sim->advance(40);
    const std::int64_t here = stock_of(g, "town", "grain"), elsewhere = stock_of(g, "cap", "grain") + stock_of(g, "farm", "grain");
    EXPECT_LT(here, 1000000);
    EXPECT_EQ(here + elsewhere, 3000000) << "not a ton made or lost";
    EXPECT_GT(g.s().cities["town"].evacuated_stock, 0);
    EXPECT_GE(sim::city_integrity(g.s(), "town"), 900) << "limited damage";
}

TEST(WarScorch, SabotageBurnsPartOfTheStores) {
    Game g = at_war_stocked();
    ASSERT_TRUE(sim::order_scorch(g.s(), g.m, "AAA", "town", 2, false).ok);
    g.sim->advance(40);
    EXPECT_EQ(stock_of(g, "town", "grain"), 1000000 - 1000000 * g.m.war.scorch_stock[1] / 1000);
    EXPECT_EQ(sim::city_integrity(g.s(), "town"), 1000 - g.m.war.scorch_integrity[1]);
}

TEST(WarScorch, EachLevelDoesMoreHarm) {
    const auto after = [](int level) {
        Game g = at_war_stocked();
        EXPECT_TRUE(sim::order_scorch(g.s(), g.m, "AAA", "town", level, false).ok);
        g.sim->advance(75);
        return std::tuple{sim::city_integrity(g.s(), "town"), g.s().provinces["town"].development, stock_of(g, "town", "grain")};
    };
    const auto [i2, d2, s2] = after(2);
    const auto [i3, d3, s3] = after(3);
    const auto [i4, d4, s4] = after(4);
    EXPECT_GT(i2, i3);
    EXPECT_GT(i3, i4);
    EXPECT_GT(d2, d3);
    EXPECT_GT(d3, d4);
    EXPECT_GT(s2, s3);
    EXPECT_GT(s3, s4);
    EXPECT_LT(i4, 300) << "total: hardly anything left";
}

TEST(WarScorch, OnlyACityCanBeRazed) {
    Game g = at_war_stocked();
    EXPECT_FALSE(sim::can_order_scorch(g.s(), g.m, "AAA", "farm", 4).ok) << "no town to raze";
    EXPECT_TRUE(sim::can_order_scorch(g.s(), g.m, "AAA", "farm", 3).ok);
    EXPECT_TRUE(sim::can_order_scorch(g.s(), g.m, "AAA", "town", 4).ok);
}

TEST(WarScorch, ItIsTheOwnersAndNotAtPeace) {
    Game g = at_war_stocked();
    EXPECT_FALSE(sim::can_order_scorch(g.s(), g.m, "BBB", "town", 2).ok) << "not its province";
    g.s().campaign.provinces["town"].controller = "BBB";
    EXPECT_FALSE(sim::can_order_scorch(g.s(), g.m, "AAA", "town", 2).ok) << "already in the enemy's hands";
    g.s().campaign.provinces["town"].controller.clear();
    ASSERT_TRUE(sim::make_peace(g.s(), "AAA", "BBB", false).ok);
    EXPECT_FALSE(sim::can_order_scorch(g.s(), g.m, "AAA", "town", 2).ok);
}

TEST(WarScorch, TooLateIsTooLate) {
    Game g = at_war_stocked();
    g.s().occupations["town"] = sim::Occupation{"BBB", g.m.occupation_days - 5, false, 0};
    EXPECT_FALSE(sim::can_order_scorch(g.s(), g.m, "AAA", "town", 3).ok) << "it would be taken first";
    g.s().occupations["cap"] = sim::Occupation{"BBB", 100, true, g.m.war.scorch_late_progress};
    EXPECT_FALSE(sim::can_order_scorch(g.s(), g.m, "AAA", "cap", 1).ok);
}

TEST(WarScorch, ACityTakenBeforeTheOrderIsLeftWhole) {
    Game g = at_war_stocked();
    ASSERT_TRUE(sim::order_scorch(g.s(), g.m, "AAA", "town", 3, false).ok);
    EXPECT_TRUE(sim::city_integrity(g.s(), "town") == 1000) << "an order is not yet its execution";
    g.s().campaign.provinces["town"].controller = "BBB";
    g.sim->advance(40);
    EXPECT_EQ(stock_of(g, "town", "grain"), 1000000) << "the enemy finds everything";
    EXPECT_EQ(sim::city_integrity(g.s(), "town"), 1000);
    EXPECT_GT(g.s().ai_diagnostics["war:scorch_overtaken"], 0);
}

TEST(WarScorch, AnOrderCanBeRevoked) {
    Game g = at_war_stocked();
    ASSERT_TRUE(sim::order_scorch(g.s(), g.m, "AAA", "town", 4, false).ok);
    ASSERT_TRUE(sim::cancel_scorch(g.s(), "AAA", "town", false).ok);
    g.sim->advance(60);
    EXPECT_EQ(sim::city_integrity(g.s(), "town"), 1000);
}

TEST(WarScorch, TheOwnerPaysDearly) {
    Game g = at_war_stocked();
    const int dev = g.s().provinces["town"].development;
    const std::int64_t stability = g.s().countries["AAA"].stability;
    ASSERT_TRUE(sim::order_scorch(g.s(), g.m, "AAA", "town", 4, false).ok);
    const std::int64_t cost = sim::scorch_cost(g.s(), g.m.war, "town", 4);
    EXPECT_GT(cost, 0);
    g.sim->advance(75);
    EXPECT_LT(g.s().provinces["town"].development, dev) << "production and income follow it";
    EXPECT_LT(g.s().countries["AAA"].stability, stability);
    const auto c = g.s().cities.at("town");
    EXPECT_EQ(g.s().provinces["town"].development + c.development_lost, dev) << "what it lost, on record";
    EXPECT_EQ(c.devastated_by, "AAA");
    bool paid = g.s().countries["AAA"].last_month.war > 0 || g.s().war_due.count("AAA") > 0;
    EXPECT_TRUE(paid);
}

TEST(WarScorch, TheInvaderFindsLessOfEverything) {
    const auto invaded = [](bool burnt) {
        Game g = at_war_stocked();
        if (burnt) {
            EXPECT_TRUE(sim::order_scorch(g.s(), g.m, "AAA", "town", 3, false).ok);
            g.sim->advance(40);
        }
        g.s().campaign.provinces["town"].controller = "BBB";
        const std::uint64_t army = sim::place_army_for_tests(g.s(), g.m, "BBB", "town", std::vector<std::string>(5, "infantry"));
        return std::tuple{sim::city_shelter(g.s(), g.m.war, g.s().armies.at(army)), stock_of(g, "town", "grain"), sim::city_capacity(g.s(), g.m.war, "town")};
    };
    const auto [roof_whole, stores_whole, room_whole] = invaded(false);
    const auto [roof_burnt, stores_burnt, room_burnt] = invaded(true);
    EXPECT_GT(roof_whole, roof_burnt);
    EXPECT_GT(stores_whole, stores_burnt);
    EXPECT_GT(room_whole, room_burnt);
}

TEST(WarScorch, ACityStaysHurtAfterThePeaceAndRebuildsSlowly) {
    Game g = at_war_stocked();
    ASSERT_TRUE(sim::order_scorch(g.s(), g.m, "AAA", "town", 4, false).ok);
    g.sim->advance(75);
    ASSERT_TRUE(sim::make_peace(g.s(), "AAA", "BBB", false).ok);
    const int after_war = sim::city_integrity(g.s(), "town");
    const int dev_after = g.s().provinces["town"].development;
    g.sim->advance(365);
    const int a_year_on = sim::city_integrity(g.s(), "town");
    EXPECT_GT(a_year_on, after_war) << "it rebuilds";
    EXPECT_LT(a_year_on, g.m.war.tier_devastated + 200) << "not in a few months";
    EXPECT_GE(g.s().provinces["town"].development, dev_after);
    const sim::RebuildView view = sim::rebuild_view(g.s(), g.m.war, "town");
    EXPECT_GT(view.months_left, 60);
    EXPECT_TRUE(view.can_rebuild);
}

TEST(WarScorch, InvestingRebuildsFasterAndCosts) {
    const auto year = [](bool invest, std::int64_t* spent) {
        Game g = at_war_stocked();
        EXPECT_TRUE(sim::order_scorch(g.s(), g.m, "AAA", "town", 3, false).ok);
        g.sim->advance(60);
        EXPECT_TRUE(sim::make_peace(g.s(), "AAA", "BBB", false).ok);
        if (invest) EXPECT_TRUE(sim::set_rebuild_investment(g.s(), "AAA", "town", true).ok);
        g.sim->advance(365);
        *spent = g.s().cities.count("town") ? g.s().cities.at("town").spent_rebuilding : 0;
        return sim::city_integrity(g.s(), "town");
    };
    std::int64_t paid = 0, none = 0;
    EXPECT_GT(year(true, &paid), year(false, &none));
    EXPECT_GT(paid, 0);
    EXPECT_EQ(none, 0);
}

TEST(WarScorch, TheDevelopmentComesBackWithTheCity) {
    Game g = at_war_stocked();
    const int dev = g.s().provinces["town"].development;
    ASSERT_TRUE(sim::order_scorch(g.s(), g.m, "AAA", "town", 3, false).ok);
    g.sim->advance(60);
    ASSERT_TRUE(sim::make_peace(g.s(), "AAA", "BBB", false).ok);
    ASSERT_TRUE(sim::set_rebuild_investment(g.s(), "AAA", "town", true).ok);
    g.sim->advance(365 * 4);
    EXPECT_EQ(g.s().provinces["town"].development, dev);
    EXPECT_EQ(sim::city_integrity(g.s(), "town"), 1000);
    EXPECT_FALSE(g.s().cities.count("town") && g.s().cities.at("town").development_lost > 0);
}

TEST(WarScorch, TheAiBurnsOnlyWhereItPaysAndWithinALimit) {
    Game g = at_war_stocked();
    for (auto& [tag, c] : g.s().countries) c.last_month.court = 100;
    // Losing badly, an invader in its province and nobody to fight it.
    for (const char* p : {"farm", "town"}) g.s().campaign.provinces[p].controller.clear();
    (void)sim::place_army_for_tests(g.s(), g.m, "BBB", "town", std::vector<std::string>(5, "infantry"));
    // Its capital and half its realm occupied.
    g.s().campaign.provinces["cap"].controller = "BBB";
    g.sim->advance(40);
    EXPECT_GT(g.s().ai_diagnostics["war:scorch_orders"], 0);
    int ordered = 0;
    for (const auto& [id, c] : g.s().cities) ordered += c.order_level != 0 || c.level != 0 ? 1 : 0;
    EXPECT_LE(ordered, 2) << "not the whole state";
    // At peace, or winning: never.
    Game h = at_war_stocked();
    (void)sim::place_army_for_tests(h.s(), h.m, "BBB", "town", std::vector<std::string>(5, "infantry"));
    h.sim->advance(40);
    EXPECT_EQ(h.s().ai_diagnostics["war:scorch_orders"], 0) << "not losing badly";
}

TEST(WarScorch, AnArmyInTheProvinceHoldsTheHandOfTheAi) {
    Game g = at_war_stocked();
    for (auto& [tag, c] : g.s().countries) c.last_month.court = 100;
    g.s().campaign.provinces["cap"].controller = "BBB";
    (void)sim::place_army_for_tests(g.s(), g.m, "BBB", "town", std::vector<std::string>(5, "infantry"));
    (void)sim::place_army_for_tests(g.s(), g.m, "AAA", "town", std::vector<std::string>(5, "infantry"));
    g.sim->advance(32);
    EXPECT_EQ(g.s().ai_diagnostics["war:scorch_orders"], 0) << "it can fight for it";
}

// --- the crown ----------------------------------------------------------------------------------------

namespace {
struct Crown {
    Game g;
    std::uint64_t ruler = 0, heir = 0;
};
// BBB's capital c under siege by AAA, with a ruler and, if asked, an heir of age; d is safe.
Crown crown_game(bool with_heir = true, const sim::Date& start = {1444, 6, 2}, std::uint64_t seed = 3) {
    Crown out;
    Game& g = out.g;
    g.world = chain_world(ids_of(kCapitalWar), kSummer);
    build(g, kCapitalWar, start, seed);
    sim::install_war_crown(*g.sim, g.e, g.m, g.world.graph, dynasty_rules());
    sim::Character r;
    r.id = g.s().next_character_id++;
    r.nation = "BBB";
    r.name = "Re di BBB";
    r.birth = g.s().today - 40 * 365;
    g.s().characters[r.id] = r;
    out.ruler = r.id;
    sim::Court court;
    court.ruler = r.id;
    court.law = "male_preference";
    if (with_heir) {
        sim::Character h;
        h.id = g.s().next_character_id++;
        h.nation = "BBB";
        h.name = "Erede di BBB";
        h.birth = g.s().today - 25 * 365;
        h.father = r.id;
        g.s().characters[h.id] = h;
        court.heir = h.id;
        out.heir = h.id;
    }
    g.s().courts["BBB"] = court;
    (void)sim::place_army_for_tests(g.s(), g.m, "AAA", "c", std::vector<std::string>(10, "infantry"));
    EXPECT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.sim->advance(2);
    g.s().occupations.at("c").progress = g.m.war.crown_threat_progress;
    g.s().player = "BBB";  // these tests decide for it
    return out;
}
}  // namespace

TEST(WarCrown, AStateWithNoIndividualRulerHasNoQuestion) {
    Game g;
    g.world = chain_world(ids_of(kCapitalWar), kSummer);
    build(g, kCapitalWar, {1444, 6, 2});
    EXPECT_FALSE(sim::crown_applies(g.s(), "BBB"));
    EXPECT_FALSE(sim::can_stay_in_capital(g.s(), g.m, "BBB").ok);
    EXPECT_FALSE(sim::can_flee_capital(g.s(), g.m, *g.world.graph, "BBB").ok);
    const std::size_t characters = g.s().characters.size();
    sim::install_war_crown(*g.sim, g.e, g.m, g.world.graph, nullptr);
    (void)sim::place_army_for_tests(g.s(), g.m, "AAA", "c", std::vector<std::string>(30, "infantry"));
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.sim->advance(1);
    g.s().occupations.at("c").progress = 999;
    g.sim->advance(5);
    EXPECT_EQ(g.s().campaign.provinces.at("c").controller, "AAA");
    EXPECT_EQ(g.s().characters.size(), characters) << "no person invented";
    EXPECT_TRUE(g.s().prisoners.empty());
}

TEST(WarCrown, TheQuestionArisesOnlyUnderRealThreat) {
    Crown c = crown_game();
    EXPECT_TRUE(sim::crown_threatened(c.g.s(), c.g.m, "BBB"));
    c.g.s().occupations.at("c").progress = c.g.m.war.crown_threat_progress - 1;
    EXPECT_FALSE(sim::crown_threatened(c.g.s(), c.g.m, "BBB"));
    EXPECT_FALSE(sim::can_stay_in_capital(c.g.s(), c.g.m, "BBB").ok);
}

TEST(WarCrown, ARulerWhoStaysSlowsTheSiegeForALimitedTime) {
    Crown c = crown_game();
    const int before = sim::siege_pace_today(c.g.s(), c.g.m, *c.g.world.graph, "c", "AAA");
    ASSERT_TRUE(sim::stay_in_capital(c.g.s(), c.g.m, "BBB", false).ok);
    EXPECT_LT(sim::siege_pace_today(c.g.s(), c.g.m, *c.g.world.graph, "c", "AAA"), before);
    EXPECT_EQ(c.g.s().crowns.at("BBB").decision, "stay");
    EXPECT_FALSE(sim::stay_in_capital(c.g.s(), c.g.m, "BBB", false).ok) << "it has chosen";
    c.g.s().crowns.at("BBB").stay_until = c.g.s().today;  // the bonus ends
    EXPECT_EQ(sim::siege_pace_today(c.g.s(), c.g.m, *c.g.world.graph, "c", "AAA"), before);
}

TEST(WarCrown, TheBonusIsTheCapitalsNotTheWholeArmys) {
    Crown c = crown_game();
    ASSERT_TRUE(sim::stay_in_capital(c.g.s(), c.g.m, "BBB", false).ok);
    const std::uint64_t home = sim::place_army_for_tests(c.g.s(), c.g.m, "BBB", "c", {"infantry"});
    const std::uint64_t away = sim::place_army_for_tests(c.g.s(), c.g.m, "BBB", "d", {"infantry"});
    c.g.s().provinces["d"].development = 1;
    EXPECT_GT(sim::war_morale_permille(c.g.s(), c.g.m.war, c.g.s().armies.at(home)), sim::war_morale_permille(c.g.s(), c.g.m.war, c.g.s().armies.at(away)));
    EXPECT_EQ(sim::war_morale_permille(c.g.s(), c.g.m.war, c.g.s().armies.at(away)), 1000);
}

TEST(WarCrown, ARulerWhoFleesGoesSomewhereSafeAndItCosts) {
    Crown c = crown_game();
    const int base = sim::siege_pace_today(c.g.s(), c.g.m, *c.g.world.graph, "c", "AAA");
    const std::int64_t stability = c.g.s().countries["BBB"].stability;
    int days = 0;
    EXPECT_EQ(sim::crown_refuge(c.g.s(), c.g.m, *c.g.world.graph, "BBB", &days), "d");
    EXPECT_GT(days, 0) << "not at once";
    ASSERT_TRUE(sim::flee_capital(c.g.s(), c.g.m, *c.g.world.graph, "BBB", false).ok);
    const sim::CrownState& crown = c.g.s().crowns.at("BBB");
    EXPECT_EQ(crown.decision, "fled");
    EXPECT_EQ(crown.seat, "d");
    EXPECT_GT(crown.seat_arrival, c.g.s().today);
    EXPECT_LT(c.g.s().countries["BBB"].stability, stability);
    EXPECT_GT(sim::siege_pace_today(c.g.s(), c.g.m, *c.g.world.graph, "c", "AAA"), base * 999 / 1000) << "no presence bonus";
    c.g.s().provinces["d"].development = 1;  // no town to rest in: only the court's absence is at work
    const std::uint64_t army = sim::place_army_for_tests(c.g.s(), c.g.m, "BBB", "d", {"infantry"});
    EXPECT_LT(sim::war_morale_permille(c.g.s(), c.g.m.war, c.g.s().armies.at(army)), 1000) << "the court on the road";
}

TEST(WarCrown, NoRefugeInEnemyHandsOrThroughThem) {
    Crown c = crown_game();
    c.g.s().campaign.provinces["d"].controller = "AAA";
    EXPECT_EQ(sim::crown_refuge(c.g.s(), c.g.m, *c.g.world.graph, "BBB"), "");
    EXPECT_FALSE(sim::can_flee_capital(c.g.s(), c.g.m, *c.g.world.graph, "BBB").ok);
    c.g.s().campaign.provinces["d"].controller.clear();
    c.g.s().occupations["d"] = sim::Occupation{"AAA", 1, false, 0};
    EXPECT_EQ(sim::crown_refuge(c.g.s(), c.g.m, *c.g.world.graph, "BBB"), "") << "enemies already there";
    c.g.s().occupations.erase("d");
    c.g.s().occupations.at("c").progress = c.g.m.war.crown_flee_closed_progress;
    EXPECT_FALSE(sim::can_flee_capital(c.g.s(), c.g.m, *c.g.world.graph, "BBB").ok) << "too late to leave";
}

TEST(WarCrown, TheFateFollowsTheCircumstances) {
    const sim::WarRules& r = real_rules().war;
    const sim::CrownFall open{false, true, 0}, closed{false, true, 400}, no_way{false, false, 0}, gave_up{true, true, 0};
    EXPECT_GT(sim::crown_escape_chance(r, open), sim::crown_escape_chance(r, closed)) << "a long blockade closes the roads";
    EXPECT_GT(sim::crown_escape_chance(r, open), sim::crown_escape_chance(r, no_way));
    EXPECT_GT(sim::crown_death_chance(r, open), sim::crown_death_chance(r, gave_up)) << "a storm kills more than a surrender";
    EXPECT_EQ(sim::crown_fate_from(r, open, 0, 999), sim::CrownFate::Escaped);
    EXPECT_EQ(sim::crown_fate_from(r, open, 999, 999), sim::CrownFate::Captured);
    EXPECT_EQ(sim::crown_fate_from(r, open, 999, 0), sim::CrownFate::Died);
    EXPECT_LT(sim::crown_death_chance(r, open), 1000) << "the fall of a capital is not the death of its ruler";
}

namespace {
// The capital falls with the ruler in it; the seed picks among what the circumstances allow.
sim::CrownFate fall_with_seed(std::uint64_t seed, Crown& out) {
    out = crown_game(true, {1444, 6, 2}, seed);
    out.g.s().occupations.at("c").progress = 999;
    out.g.sim->advance(5);
    EXPECT_EQ(out.g.s().campaign.provinces.at("c").controller, "AAA");
    if (out.g.s().prisoners.count(out.ruler)) return sim::CrownFate::Captured;
    if (!out.g.s().characters.at(out.ruler).alive()) return sim::CrownFate::Died;
    return sim::CrownFate::Escaped;
}
}  // namespace

TEST(WarCrown, ACaptiveIsAPrisonerAndTheHeirGoverns) {
    Crown c;
    bool seen = false;
    for (std::uint64_t seed = 1; seed < 60 && !seen; ++seed) {
        if (fall_with_seed(seed, c) != sim::CrownFate::Captured) continue;
        seen = true;
        const sim::Prisoner& p = c.g.s().prisoners.at(c.ruler);
        EXPECT_EQ(p.nation, "BBB");
        EXPECT_EQ(p.holder, "AAA");
        EXPECT_GT(p.ransom, 0);
        EXPECT_TRUE(c.g.s().characters.at(c.ruler).alive());
        EXPECT_EQ(c.g.s().courts.at("BBB").ruler, c.ruler) << "still its ruler";
        EXPECT_TRUE(c.g.s().crowns.at("BBB").regency);
        EXPECT_EQ(c.g.s().crowns.at("BBB").regent, c.heir);
        EXPECT_TRUE(sim::ruler_in_captivity(c.g.s(), "BBB"));
        EXPECT_GT(sim::provinces_held(c.g.s(), "BBB"), 0) << "the state goes on";
        EXPECT_GT(sim::negotiating_score(c.g.s(), c.g.m, "AAA", "BBB").captive, 0) << "a lever at the table";
    }
    EXPECT_TRUE(seen);
}

TEST(WarCrown, ADeathGoesThroughTheSuccession) {
    Crown c;
    bool seen = false;
    for (std::uint64_t seed = 1; seed < 200 && !seen; ++seed) {
        if (fall_with_seed(seed, c) != sim::CrownFate::Died) continue;
        seen = true;
        EXPECT_NE(c.g.s().courts.at("BBB").ruler, c.ruler);
        EXPECT_EQ(c.g.s().courts.at("BBB").ruler, c.heir) << "the heir is crowned";
        EXPECT_GT(sim::provinces_held(c.g.s(), "BBB"), 0) << "no game over";
    }
    EXPECT_TRUE(seen);
}

TEST(WarCrown, AnEscapeLeavesTheStateItsRuler) {
    Crown c;
    bool seen = false;
    for (std::uint64_t seed = 1; seed < 60 && !seen; ++seed) {
        if (fall_with_seed(seed, c) != sim::CrownFate::Escaped) continue;
        seen = true;
        EXPECT_EQ(c.g.s().crowns.at("BBB").decision, "fled");
        EXPECT_EQ(c.g.s().crowns.at("BBB").seat, "d");
    }
    EXPECT_TRUE(seen);
}

TEST(WarCrown, TheSameSeedTheSameFate) {
    Crown a, b;
    EXPECT_EQ(fall_with_seed(11, a), fall_with_seed(11, b));
    EXPECT_EQ(a.g.sim->checksum(), b.g.sim->checksum());
}

TEST(WarCrown, ARulerGoneBeforeTheFallIsNotTakenByIt) {
    Crown c = crown_game();
    ASSERT_TRUE(sim::flee_capital(c.g.s(), c.g.m, *c.g.world.graph, "BBB", false).ok);
    c.g.s().occupations.at("c").progress = 999;
    c.g.sim->advance(5);
    EXPECT_EQ(c.g.s().campaign.provinces.at("c").controller, "AAA");
    EXPECT_TRUE(c.g.s().prisoners.empty());
    EXPECT_TRUE(c.g.s().characters.at(c.ruler).alive());
    EXPECT_EQ(c.g.s().courts.at("BBB").ruler, c.ruler);
}

TEST(WarCrown, WithNoHeirACouncilGovernsAndNobodyIsInvented) {
    Crown c;
    bool seen = false;
    for (std::uint64_t seed = 1; seed < 80 && !seen; ++seed) {
        c = crown_game(false, {1444, 6, 2}, seed);
        const std::size_t people = c.g.s().characters.size();
        c.g.s().occupations.at("c").progress = 999;
        c.g.sim->advance(5);
        if (!c.g.s().prisoners.count(c.ruler)) continue;
        seen = true;
        EXPECT_TRUE(c.g.s().crowns.at("BBB").regency);
        EXPECT_EQ(c.g.s().crowns.at("BBB").regent, 0u);
        EXPECT_EQ(c.g.s().characters.size(), people);
    }
    EXPECT_TRUE(seen);
}

namespace {
Crown a_captive() {
    Crown c;
    for (std::uint64_t seed = 1; seed < 80; ++seed)
        if (fall_with_seed(seed, c) == sim::CrownFate::Captured) break;
    for (auto& [tag, country] : c.g.s().countries) country.last_month.tax = 1000000;  // a state with an income: the first accounts have not closed yet
    return c;
}
}  // namespace

TEST(WarCrown, ARansomInATreatySetsTheRulerFree) {
    Crown c = a_captive();
    ASSERT_TRUE(c.g.s().prisoners.count(c.ruler));
    const std::int64_t price = c.g.s().prisoners.at(c.ruler).ransom;
    const std::int64_t a0 = c.g.s().countries["AAA"].treasury, b0 = c.g.s().countries["BBB"].treasury;
    ASSERT_TRUE(sim::validate_terms(c.g.s(), c.g.m, "AAA", "BBB", {{"ransom", {}, {}, price, 0, c.ruler}}).ok);
    ASSERT_TRUE(sim::apply_treaty(c.g.s(), c.g.m, "AAA", "BBB", {{"ransom", {}, {}, price, 0, c.ruler}}, false).ok);
    EXPECT_TRUE(c.g.s().prisoners.empty());
    EXPECT_FALSE(c.g.s().crowns.at("BBB").regency);
    EXPECT_EQ(c.g.s().countries["AAA"].treasury - a0, b0 - c.g.s().countries["BBB"].treasury) << "no money made";
    EXPECT_GT(c.g.s().countries["AAA"].treasury, a0);
}

TEST(WarCrown, ThePrisonerIsAskedForInTheDemands) {
    Crown c = a_captive();
    const auto asked = sim::build_demands(c.g.s(), c.g.m, "AAA", "BBB", 100);
    ASSERT_FALSE(asked.empty());
    EXPECT_EQ(asked.front().kind, "ransom");
}

TEST(WarCrown, ACaptivityCanLastAndEnd) {
    Crown c = a_captive();
    ASSERT_TRUE(c.g.s().prisoners.count(c.ruler));
    c.g.s().player = "BBB";  // no ransom by the AI: it stays a prisoner
    ASSERT_TRUE(sim::make_peace(c.g.s(), "AAA", "BBB", false).ok);
    EXPECT_TRUE(c.g.s().prisoners.count(c.ruler)) << "a peace without a clause frees nobody";
    c.g.s().countries["BBB"].treasury = 0;
    EXPECT_FALSE(sim::can_ransom(c.g.s(), "BBB", c.ruler).ok) << "no money";
    c.g.s().countries["BBB"].treasury = 1000000000;
    EXPECT_TRUE(sim::can_ransom(c.g.s(), "BBB", c.ruler).ok);
    EXPECT_TRUE(sim::ransom_prisoner(c.g.s(), "BBB", c.ruler, false).ok);
    EXPECT_TRUE(c.g.s().prisoners.empty());
}

TEST(WarCrown, ALongCaptivityEndsInANewReign) {
    Crown c = a_captive();
    ASSERT_TRUE(c.g.s().prisoners.count(c.ruler));
    c.g.s().player.clear();
    c.g.s().prisoners.at(c.ruler).since = c.g.s().today - (c.g.m.war.crown_proclaim_months + 1) * 30;
    c.g.s().prisoners.at(c.ruler).ransom = 1000000000000;
    ASSERT_TRUE(sim::make_peace(c.g.s(), "AAA", "BBB", false).ok);
    c.g.sim->advance(35);
    EXPECT_NE(c.g.s().courts.at("BBB").ruler, c.ruler);
    EXPECT_EQ(c.g.s().courts.at("BBB").ruler, c.heir);
    if (c.g.s().prisoners.count(c.ruler)) {
        EXPECT_TRUE(c.g.s().characters.at(c.ruler).alive()) << "proclaimed over, not dead";
        EXPECT_EQ(sim::negotiating_score(c.g.s(), c.g.m, "AAA", "BBB").captive, 0) << "no longer a lever";
    }
}

TEST(WarCrown, RulersDoNotAllChooseAlike) {
    const sim::WarRules& r = real_rules().war;
    sim::CrownWeighing w;
    w.fall = 300;
    w.relief = true;
    w.adult_heir = true;
    w.legitimacy = 700;
    EXPECT_GT(sim::crown_stay_score(r, w), 0) << "help on the way, an heir safe: it stays";
    sim::CrownWeighing doomed = w;
    doomed.fall = 1000;
    doomed.relief = false;
    doomed.adult_heir = false;
    doomed.legitimacy = 300;
    EXPECT_LT(sim::crown_stay_score(r, doomed), 0) << "the city is lost, no heir: it goes";
    sim::CrownWeighing cornered = doomed;
    cornered.refuge = false;
    EXPECT_GT(sim::crown_stay_score(r, cornered), 0) << "nowhere to go";
    sim::CrownWeighing brave = doomed, timid = doomed;
    brave.temper = r.crown_ai_temper;
    timid.temper = -r.crown_ai_temper;
    EXPECT_GT(sim::crown_stay_score(r, brave), sim::crown_stay_score(r, timid));
}

TEST(WarCrown, TheAiDecidesByItself) {
    Crown c = crown_game();
    c.g.s().player.clear();
    c.g.sim->advance(32);
    EXPECT_FALSE(c.g.s().crowns.count("BBB") == 0) << "it has chosen";
    EXPECT_GT(c.g.s().ai_diagnostics["crown:ai_stays"] + c.g.s().ai_diagnostics["crown:ai_flees"], 0);
}

// --- all together -------------------------------------------------------------------------------------

namespace {
// An invaded state: everything installed, with the AI playing both sides.
struct Invasion {
    Game g;
    std::uint64_t ruler = 0;
};
Invasion invasion(std::uint64_t seed, const std::array<world::MonthClimate, 12>& months = kCold) {
    Invasion out;
    Game& g = out.g;
    const Layout l{{{"a", "AAA"}, {"b", "AAA"}, {"c", "BBB"}, {"d", "BBB"}, {"e", "BBB"}, {"f", "BBB"}, {"h", "BBB"}}, {{"AAA", "a"}, {"BBB", "f"}}};
    g.world = chain_world(ids_of(l), months);
    build(g, l, {1444, 6, 2}, seed);
    auto dyn = dynasty_rules();
    sim::install_military_ai(*g.sim, g.e, g.m, g.world.graph);
    g.d.structured_peace = true;
    sim::install_war_peace(*g.sim, g.e, g.m, g.d, g.world.graph);
    sim::install_war_city(*g.sim, g.m, g.world.graph);
    sim::install_war_crown(*g.sim, g.e, g.m, g.world.graph, dyn);
    for (auto& [id, pe] : g.s().provinces) pe.development = 40;
    for (auto& [id, pg] : g.s().province_goods) pg.market = "m";
    sim::Character r;
    r.id = g.s().next_character_id++;
    r.nation = "BBB";
    r.name = "Sovrano";
    r.birth = g.s().today - 40 * 365;
    g.s().characters[r.id] = r;
    out.ruler = r.id;
    g.s().courts["BBB"].ruler = r.id;
    g.s().courts["BBB"].law = "male_preference";
    (void)sim::place_army_for_tests(g.s(), g.m, "AAA", "b", std::vector<std::string>(40, "infantry"));
    (void)sim::place_army_for_tests(g.s(), g.m, "BBB", "f", {"infantry", "infantry"});
    EXPECT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    return out;
}
void check_coherent(sim::GameState& s) {
    for (const auto& [id, p] : s.campaign.provinces) {
        EXPECT_FALSE(p.owner.empty()) << id;
        EXPECT_NE(s.campaign.nation(p.owner), nullptr) << id << " owned by a state that does not exist";
        if (!p.controller.empty()) {
            EXPECT_NE(p.controller, p.owner) << id;
            EXPECT_NE(s.campaign.nation(p.controller), nullptr) << id;
        }
    }
    for (const auto& [id, c] : s.cities) {
        EXPECT_GE(c.integrity, 0);
        EXPECT_LE(c.integrity, 1000);
        EXPECT_GE(c.development_lost, 0);
    }
    for (const auto& [id, a] : s.armies) EXPECT_GE(a.campaign.provisions, 0);
    for (const auto& [id, p] : s.prisoners) EXPECT_TRUE(s.characters.at(id).alive());
}
}  // namespace

TEST(WarWhole, AnInvasionPlaysOutToAPeaceWhateverHappensOnTheWay) {
    std::set<std::string> ways;
    for (std::uint64_t seed = 1; seed <= 6; ++seed) {
        Invasion v = invasion(seed);
        sim::GameState& s = v.g.s();
        for (int y = 0; y < 8; ++y) {
            v.g.sim->advance(365);
            check_coherent(s);
        }
        EXPECT_FALSE(sim::at_war(s, "AAA", "BBB")) << "seed " << seed << ": it ended";
        ways.insert(s.prisoners.empty() ? (s.characters.at(v.ruler).alive() ? "free" : "dead") : "prisoner");
        EXPECT_TRUE(s.war_records.empty());
    }
    EXPECT_FALSE(ways.empty());
}

TEST(WarWhole, TheSameSeedTheSameWar) {
    Invasion a = invasion(21), b = invasion(21);
    a.g.sim->advance(1000);
    b.g.sim->advance(1000);
    EXPECT_EQ(a.g.sim->checksum(), b.g.sim->checksum());
}

TEST(WarWhole, DifferentSeedsDifferentWars) {
    std::set<std::uint64_t> sums;
    for (std::uint64_t seed = 31; seed <= 34; ++seed) {
        Invasion v = invasion(seed);
        v.g.sim->advance(1000);
        sums.insert(v.g.sim->checksum());
    }
    EXPECT_GT(sums.size(), 1u);
}

TEST(WarWhole, EverythingSurvivesASave) {
    sim::GameState s;
    sim::CityState c;
    c.integrity = 300;
    c.development_lost = 6;
    c.level = 3;
    c.devastated_on = 5;
    c.devastated_by = "AAA";
    c.order_level = 2;
    c.order_ready = 9;
    c.order_by = "AAA";
    c.invest = true;
    c.spent_rebuilding = 11;
    c.destroyed_stock = 12;
    c.evacuated_stock = 13;
    s.cities["town"] = c;
    s.crowns["BBB"] = {"fled", 3, 4, "d", 7, 8, true, 9};
    s.prisoners[8] = {8, "BBB", "AAA", 6, 700};
    s.war_due["AAA"] = 55;
    sim::GameState b;
    sim::war_state_load(sim::war_state_dump(s), b);
    const sim::CityState& x = b.cities.at("town");
    EXPECT_EQ(x.integrity, 300);
    EXPECT_EQ(x.development_lost, 6);
    EXPECT_EQ(x.order_level, 2);
    EXPECT_EQ(x.order_ready, 9);
    EXPECT_TRUE(x.invest);
    EXPECT_EQ(x.evacuated_stock, 13);
    EXPECT_EQ(b.crowns.at("BBB").decision, "fled");
    EXPECT_EQ(b.crowns.at("BBB").seat, "d");
    EXPECT_EQ(b.crowns.at("BBB").seat_arrival, 7);
    EXPECT_TRUE(b.crowns.at("BBB").regency);
    EXPECT_EQ(b.prisoners.at(8).holder, "AAA");
    EXPECT_EQ(b.prisoners.at(8).ransom, 700);
    EXPECT_EQ(b.war_due.at("AAA"), 55);
}

// A whole save, in the middle of it all, on the real map: a siege, a hurt city, a prisoner, then the same to the end.
TEST(WarWhole, RealASaveInTheMiddleOfAWarLoadsTheSame) {
    std::string error;
    const auto map = world::read_world_map(kRoot / "data/geo/build/world.aegeo", error);
    if (!map) GTEST_SKIP() << "world not imported";
    auto graph = std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_world(*map));
    aeternum::geo::IssueLog log;
    sim::attach_movement_environment(*graph, kRoot, real_rules().movement_environment, log);
    if (!graph->time_model()) GTEST_SKIP() << "environment not imported";
    sim::MilitaryRules m = real_rules();
    sim::EconomyRules e = economy_rules();
    auto campaign = world::load_campaign(kRoot / "data/campaigns/world_1444/campaign.json", log);
    ASSERT_TRUE(campaign.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    sim::Simulation s(std::move(*campaign), setup);
    sim::install_core_rules(s);
    const auto install = [&](sim::Simulation& x) {
        sim::install_economy(x, e, &*map);
        sim::install_military(x, m, graph);
        sim::install_war_city(x, m, graph);
        sim::install_war_crown(x, e, m, graph, nullptr);
    };
    install(s);
    const std::string capital = s.state().campaign.nation("VEN")->capital;
    s.state().cities[capital].integrity = 400;
    s.state().cities[capital].development_lost = 2;
    s.state().prisoners[77] = {77, "VEN", "OTT", s.state().today, 900};
    s.state().characters[77].id = 77;
    s.state().crowns["VEN"] = {"fled", s.state().today, 0, capital, 0, 0, true, 0};
    const std::uint64_t army = sim::place_army_for_tests(s.state(), m, "VEN", capital, {"infantry", "infantry"});
    std::uint64_t part = 0;
    ASSERT_TRUE(sim::split_army(s.state(), army, &part, false).ok);
    s.state().armies.at(army).campaign.provisions = 700;
    s.state().occupations[capital] = sim::Occupation{"OTT", 40, true, 300, 5, 100, 40, 700, true, 1200};
    s.state().campaign.relations.push_back({"war", "OTT", "VEN", "1444-01-01", "game", "", ""});  // a save refuses an occupation no war justifies
    const auto dir = std::filesystem::temp_directory_path() / "aeternum_e45_save";
    std::filesystem::create_directories(dir);
    ASSERT_TRUE(sim::write_save(s, {}, dir / "war.json", error)) << error;
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "war.json", kRoot, error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    EXPECT_EQ(back->checksum(), s.checksum());
    EXPECT_EQ(back->state().cities.at(capital).integrity, 400);
    EXPECT_EQ(back->state().prisoners.at(77).holder, "OTT");
    EXPECT_EQ(back->state().crowns.at("VEN").decision, "fled");
    const sim::Occupation& o = back->state().occupations.at(capital);
    EXPECT_EQ(o.pace, 700);
    EXPECT_TRUE(o.famine);
    EXPECT_EQ(o.wear, 1200);
    // An older save: no war's data at all, and nothing lost.
    nlohmann::json j;
    {
        std::ifstream in(dir / "war.json");
        in >> j;
    }
    j["meta"]["format"] = 24;
    j["state"].erase("war");
    {
        std::ofstream out(dir / "old.json");
        out << j.dump();
    }
    auto old = sim::load_save(dir / "old.json", kRoot, error, warnings);
    ASSERT_TRUE(old.has_value()) << error;
    EXPECT_TRUE(old->state().cities.empty());
    EXPECT_TRUE(old->state().prisoners.empty());
    EXPECT_EQ(old->state().armies.size(), back->state().armies.size()) << "no army lost";
    std::filesystem::remove_all(dir);
}

// --- scenarios, inspired by history: what the rules give, not what history did ------------------------------

namespace {
struct Outcome {
    int invader_men_start = 0, invader_men_end = 0, integrity = 1000, stock_left = 0;
};
// A long march into a large cold country, whose capital the defender may burn before the enemy takes it.
Outcome retreat_into_the_cold(bool burn, const sim::Date& start) {
    Outcome out;
    Game g;
    const Layout l{{{"w", "INV"}, {"p1", "DEF"}, {"p2", "DEF"}, {"cap", "DEF"}, {"back", "DEF"}}, {{"INV", "w"}, {"DEF", "cap"}}};
    g.world = chain_world(ids_of(l), kFrozen);
    build(g, l, start);
    sim::install_war_city(*g.sim, g.m, g.world.graph);
    for (const char* p : {"p1", "p2", "cap", "back"}) g.s().province_goods[p].goods["grain"].stock = 300000;
    g.s().provinces["cap"].development = 30;
    const std::uint64_t army = sim::place_army_for_tests(g.s(), g.m, "INV", "cap", std::vector<std::string>(20, "infantry"));
    out.invader_men_start = g.s().armies.at(army).men();
    EXPECT_TRUE(sim::declare_war(g.s(), g.m, "INV", "DEF", false).ok);
    if (burn) EXPECT_TRUE(sim::order_scorch(g.s(), g.m, "DEF", "cap", 3, false).ok);
    g.sim->advance(60);
    g.s().campaign.provinces["cap"].controller = "INV";
    g.s().occupations.erase("cap");
    g.sim->advance(150);
    out.invader_men_end = g.s().armies.count(army) ? g.s().armies.at(army).men() : 0;
    out.integrity = sim::city_integrity(g.s(), "cap");
    out.stock_left = static_cast<int>(g.s().province_goods["cap"].goods["grain"].stock);
    return out;
}
}  // namespace

// Inspired by a retreat that leaves a burnt capital to the invader in the cold (Moscow, 1812, among others, whose causes
// are debated). Not forced: only that the invader of a burnt place ends no better off than of a whole one.
TEST(WarScenario, AnInvaderOfABurntCapitalIsNoBetterOffInTheCold) {
    const Outcome whole = retreat_into_the_cold(false, {1444, 9, 2});
    const Outcome burnt = retreat_into_the_cold(true, {1444, 9, 2});
    EXPECT_GT(whole.integrity, burnt.integrity);
    EXPECT_GE(whole.stock_left, burnt.stock_left);
    EXPECT_GE(whole.invader_men_end, burnt.invader_men_end);
}

// After a great war, an army returns little by little; in a peace with a dangerous neighbour, less of it.
TEST(WarScenario, ADemobilisationAfterAGreatWarDependsOnTheNeighbours) {
    const auto after_war = [](int neighbour_regiments) {
        Game g;
        // The former enemy stands down too: the lasting threat is a third state, under arms and never at war.
        const Layout l{{{"d", "NEI"}, {"a", "AAA"}, {"b", "AAA"}, {"c", "BBB"}}, {{"AAA", "a"}, {"BBB", "c"}, {"NEI", "d"}}};
        g.world = chain_world(ids_of(l));
        build(g, l, {1444, 5, 1});
        for (auto& [tag, c] : g.s().countries) c.last_month.tax = 200000;
        for (auto& [id, pe] : g.s().provinces) pe.development = 100;
        sim::install_war_peace(*g.sim, g.e, g.m, g.d, g.world.graph);
        if (neighbour_regiments > 0) (void)sim::place_army_for_tests(g.s(), g.m, "NEI", "d", std::vector<std::string>(static_cast<std::size_t>(neighbour_regiments), "infantry"));
        (void)sim::place_army_for_tests(g.s(), g.m, "AAA", "b", std::vector<std::string>(70, "infantry"));
        EXPECT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
        g.sim->advance(35);
        EXPECT_TRUE(sim::make_peace(g.s(), "AAA", "BBB", false).ok);
        g.s().opinion_events["AAA>NEI"] = -100;
        g.sim->advance(30 * 40);
        return sim::regiments_of(g.s(), "AAA");
    };
    EXPECT_GT(after_war(90), after_war(0));
}

// A capital and its ruler taken, peace with a ransom: the sequence holds together, in whichever order it comes.
TEST(WarScenario, ACapturedRulerIsRansomedAtThePeace) {
    Crown c = a_captive();
    ASSERT_TRUE(c.g.s().prisoners.count(c.ruler));
    const auto terms = sim::build_demands(c.g.s(), c.g.m, "AAA", "BBB", 100);
    ASSERT_TRUE(sim::validate_terms(c.g.s(), c.g.m, "AAA", "BBB", terms).ok);
    ASSERT_TRUE(sim::apply_treaty(c.g.s(), c.g.m, "AAA", "BBB", terms, false).ok);
    EXPECT_FALSE(sim::at_war(c.g.s(), "AAA", "BBB"));
    EXPECT_TRUE(c.g.s().prisoners.empty());
    EXPECT_TRUE(c.g.s().campaign.provinces.at("c").controller.empty() || c.g.s().campaign.provinces.at("c").owner == "AAA");
    check_coherent(c.g.s());
}

// Dividing and joining armies under the rules of E4.5 changes nothing they carry.
TEST(WarWhole, DividingAndJoiningInACityKeepsItsProvisions) {
    Game g = cities_game();
    const std::uint64_t army = sim::place_army_for_tests(g.s(), g.m, "AAA", "town", {"infantry", "infantry"});
    g.s().armies.at(army).campaign.provisions = 901;
    std::uint64_t part = 0;
    ASSERT_TRUE(sim::split_army(g.s(), army, &part, false).ok);
    EXPECT_EQ(g.s().armies.at(army).campaign.provisions + g.s().armies.at(part).campaign.provisions, 901);
    const int shared = sim::city_shelter(g.s(), g.m.war, g.s().armies.at(part));
    EXPECT_EQ(shared, sim::city_shelter(g.s(), g.m.war, g.s().armies.at(army))) << "one city for both";
    ASSERT_TRUE(sim::merge_armies(g.s(), army, part, false).ok);
    EXPECT_EQ(g.s().armies.at(army).campaign.provisions, 901);
}


// --- the interface: what it says and what it does, without the graphics --------------------------------

namespace {
game::StateCard card_of(const std::string& tag) {
    game::StateCard card;
    card.is_state = true;
    card.tag = tag;
    return card;
}
const game::CardAction* find_action(const game::CardTab& tab, const std::string& id) {
    for (const game::CardAction& a : tab.actions)
        if (a.id == id) return &a;
    return nullptr;
}
bool has_section(const game::CardTab& tab, const std::string& title) {
    for (const game::CardSection& c : tab.sections)
        if (c.title == title) return true;
    return false;
}
}  // namespace

TEST(WarCard, TotalDevastationAsksForASecondAnswer) {
    Game g = at_war_stocked();
    g.s().player = "AAA";
    game::StateCard card = card_of("AAA");
    game::add_war_tab(card, g.s(), g.m, "AAA", &g.d, g.world.graph.get(), "town");
    ASSERT_FALSE(card.tabs.empty());
    const game::CardTab first = card.tabs.back();
    EXPECT_TRUE(has_section(first, "Provincia town"));
    ASSERT_NE(find_action(first, "war45:scorch:town:1"), nullptr);
    ASSERT_NE(find_action(first, "war45:confirm_scorch:town"), nullptr);
    EXPECT_EQ(find_action(first, "war45:scorch:town:4"), nullptr) << "not offered directly";
    const sim::ActionResult asked = game::run_card_action(g.s(), g.e, "AAA", "war45:confirm_scorch:town", &g.m, &g.d, g.world.graph.get());
    EXPECT_TRUE(asked.ok);
    EXPECT_EQ(sim::city_integrity(g.s(), "town"), 1000);
    EXPECT_FALSE(g.s().cities.count("town")) << "nothing ordered yet";
    game::StateCard again = card_of("AAA");
    game::add_war_tab(again, g.s(), g.m, "AAA", &g.d, g.world.graph.get(), "town");
    ASSERT_NE(find_action(again.tabs.back(), "war45:scorch:town:4"), nullptr);
    EXPECT_TRUE(game::run_card_action(g.s(), g.e, "AAA", "war45:scorch:town:4", &g.m, &g.d, g.world.graph.get()).ok);
    EXPECT_EQ(g.s().cities.at("town").order_level, 4);
    game::StateCard after = card_of("AAA");
    game::add_war_tab(after, g.s(), g.m, "AAA", &g.d, g.world.graph.get(), "town");
    EXPECT_NE(find_action(after.tabs.back(), "war45:cancel_scorch:town"), nullptr);
}

TEST(WarCard, TheChoicesOfTheCrownAreOfferedWithTheirReasons) {
    Crown c = crown_game();
    game::StateCard card = card_of("BBB");
    game::add_war_tab(card, c.g.s(), c.g.m, "BBB", &c.g.d, c.g.world.graph.get(), {});
    const game::CardTab& tab = card.tabs.back();
    EXPECT_TRUE(has_section(tab, "Capitale e corona"));
    EXPECT_TRUE(has_section(tab, "Obiettivi e negoziato"));
    const game::CardAction* stay = find_action(tab, "war45:stay");
    const game::CardAction* flee = find_action(tab, "war45:flee");
    ASSERT_NE(stay, nullptr);
    ASSERT_NE(flee, nullptr);
    EXPECT_TRUE(stay->enabled);
    EXPECT_TRUE(flee->enabled);
    EXPECT_TRUE(game::run_card_action(c.g.s(), c.g.e, "BBB", "war45:stay", &c.g.m, &c.g.d, c.g.world.graph.get()).ok);
    EXPECT_EQ(c.g.s().crowns.at("BBB").decision, "stay");
}

TEST(WarCard, AnOfferOfPeaceCanBeAnsweredAndRebuildingPaidFor) {
    Game g = at_war_stocked();
    g.s().player = "AAA";
    ASSERT_TRUE(sim::offer_peace(g.s(), g.m, g.d, "BBB", "AAA", {{"status_quo"}}).ok);
    game::StateCard card = card_of("AAA");
    game::add_war_tab(card, g.s(), g.m, "AAA", &g.d, g.world.graph.get(), {});
    EXPECT_TRUE(has_section(card.tabs.back(), "Proposte di pace"));
    const std::string id = std::to_string(g.s().peace_offers.front().id);
    ASSERT_NE(find_action(card.tabs.back(), "war45:accept:" + id), nullptr);
    EXPECT_TRUE(game::run_card_action(g.s(), g.e, "AAA", "war45:accept:" + id, &g.m, &g.d, g.world.graph.get()).ok);
    EXPECT_FALSE(sim::at_war(g.s(), "AAA", "BBB"));
    g.s().cities["town"].integrity = 400;
    game::StateCard later = card_of("AAA");
    game::add_war_tab(later, g.s(), g.m, "AAA", &g.d, g.world.graph.get(), "town");
    EXPECT_NE(find_action(later.tabs.back(), "war45:rebuild:town:1"), nullptr);
    EXPECT_TRUE(game::run_card_action(g.s(), g.e, "AAA", "war45:rebuild:town:1", &g.m, &g.d, g.world.graph.get()).ok);
    EXPECT_TRUE(g.s().cities.at("town").invest);
}

// --- phase 2.8: the wars of the state played, for the HUD's war panel -----------------------------------------------

#include "game/war_overview.hpp"

TEST(WarOverview, FrontsReadTheRecordScoreOccupationsAndSieges) {
    Game g;
    g.world = chain_world(ids_of(kTwoStates));
    build(g, kTwoStates, {1444, 5, 1});
    EXPECT_TRUE(game::war_fronts(g.s(), g.m, "AAA").empty()) << "at peace";
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "BBB", false).ok);
    g.s().campaign.provinces["c"].controller = "AAA";  // AAA holds one of BBB's
    g.s().campaign.provinces["b"].controller = "BBB";  // and BBB one of AAA's
    sim::Occupation siege;
    siege.tag = "AAA";
    siege.fortified = true;
    g.s().occupations["e"] = siege;  // AAA besieges BBB's capital
    const auto fronts = game::war_fronts(g.s(), g.m, "AAA");
    ASSERT_EQ(fronts.size(), 1u);
    const game::WarFront& f = fronts.front();
    EXPECT_EQ(f.enemy, "BBB");
    EXPECT_TRUE(f.recorded);
    EXPECT_TRUE(f.we_began);
    EXPECT_EQ(f.goal, sim::war_goal_name("territory"));
    EXPECT_EQ(f.start, g.s().today);
    EXPECT_EQ(f.we_occupy, 1);
    EXPECT_EQ(f.they_occupy, 1);
    EXPECT_EQ(f.our_sieges, 1);
    EXPECT_EQ(f.their_sieges, 0);
    EXPECT_EQ(f.score, sim::negotiating_score(g.s(), g.m, "AAA", "BBB").total) << "the game's score, not another";
    // The other side sees the same war from its side.
    const auto theirs = game::war_fronts(g.s(), g.m, "BBB");
    ASSERT_EQ(theirs.size(), 1u);
    EXPECT_FALSE(theirs.front().we_began);
    EXPECT_EQ(theirs.front().we_occupy, 1);
    EXPECT_EQ(theirs.front().their_sieges, 1);
    EXPECT_TRUE(game::war_fronts(g.s(), g.m, "").empty()) << "no state played";
}

TEST(WarOverview, AScenarioWarDoesNotSayWhoDeclaredItNorWhen) {
    // Phase 2.9: a war of the scenario's data (a relation, no declaration) has no record at first; the first month the
    // rules open one with the motive "unstated", whose first state is only the relation's order.
    const Layout three{{{"a", "AAA"}, {"b", "AAA"}, {"c", "BBB"}, {"d", "BBB"}, {"e", "CCC"}}, {{"AAA", "a"}, {"BBB", "d"}, {"CCC", "e"}}};
    Game g;
    g.world = chain_world(ids_of(three));
    build(g, three, {1444, 5, 1});
    world::Relation scenario;
    scenario.type = "war";
    scenario.a = "AAA";  // first in the data, not the one that declared it
    scenario.b = "BBB";
    g.s().campaign.relations.push_back(scenario);
    auto fronts = game::war_fronts(g.s(), g.m, "AAA");
    ASSERT_EQ(fronts.size(), 1u);
    EXPECT_FALSE(fronts[0].recorded) << "no record yet: nothing about it is invented";
    EXPECT_FALSE(fronts[0].declared_known);
    EXPECT_EQ(fronts[0].start, 0);
    EXPECT_EQ(fronts[0].score, sim::negotiating_score(g.s(), g.m, "AAA", "BBB").total);
    sim::open_war_record(g.s(), g.m, "AAA", "BBB", "unstated");
    fronts = game::war_fronts(g.s(), g.m, "AAA");
    ASSERT_EQ(fronts.size(), 1u);
    EXPECT_TRUE(fronts[0].recorded);
    EXPECT_FALSE(fronts[0].declared_known);
    EXPECT_FALSE(fronts[0].we_began) << "the relation's order is not a declaration";
    EXPECT_EQ(fronts[0].start, 0) << "the record's day is not the war's start";
    EXPECT_EQ(fronts[0].goal, sim::war_goal_name("unstated"));
    // A second war, declared in the game: two enemies, each with its own front; this one is known.
    ASSERT_TRUE(sim::declare_war(g.s(), g.m, "AAA", "CCC", false).ok);
    fronts = game::war_fronts(g.s(), g.m, "AAA");
    ASSERT_EQ(fronts.size(), 2u);
    const auto declared = std::find_if(fronts.begin(), fronts.end(), [](const game::WarFront& f) { return f.enemy == "CCC"; });
    ASSERT_NE(declared, fronts.end());
    EXPECT_TRUE(declared->declared_known);
    EXPECT_TRUE(declared->we_began);
    EXPECT_EQ(declared->start, g.s().today);
    // Two provinces of the enemy held: both counted.
    g.s().campaign.provinces["c"].controller = "AAA";
    g.s().campaign.provinces["d"].controller = "AAA";
    fronts = game::war_fronts(g.s(), g.m, "AAA");
    const auto with_bbb = std::find_if(fronts.begin(), fronts.end(), [](const game::WarFront& f) { return f.enemy == "BBB"; });
    ASSERT_NE(with_bbb, fronts.end());
    EXPECT_EQ(with_bbb->we_occupy, 2);
}
