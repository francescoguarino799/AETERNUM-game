// P1.3.2, sieges and fortifications (docs/military.md "Fortificazioni", docs/audit/MILITARY_SIEGE_BALANCE.md):
// the walls of a capital follow the size of its realm, each level with its days at parity and its
// extra garrison; a closed city wears down, faster after its provisions, and surrenders when little
// is left; the pace keeps its millionths, so a siege lasts the days its rules say.

#include <gtest/gtest.h>

#include <fstream>
#include <functional>
#include <map>
#include <numbers>

#include <nlohmann/json.hpp>

#include "geo/geometry.hpp"
#include "sim/ai.hpp"
#include "sim/economy.hpp"
#include "sim/invariants.hpp"
#include "sim/military.hpp"
#include "sim/military_report.hpp"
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

// A line: AAA a b x, BBB c d e (capitals a and e).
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
    c.nations = {a, b};
    for (const char* id : {"a", "b", "x"}) c.provinces[id].owner = "AAA";
    for (const char* id : {"c", "d", "e"}) c.provinces[id].owner = "BBB";
    sim::Setup setup;
    setup.scenario = "test";
    setup.player = "AAA";
    return sim::Simulation(std::move(c), setup);
}
// Rules as the file gives them, armies one link a day, and full supply everywhere (no markets here):
// the pace of a siege is then that of its walls alone.
sim::MilitaryRules line_rules() {
    auto r = military_rules(economy_rules());
    for (sim::UnitType& u : r.units) u.km_per_day = kDegreeKm;
    r.km_per_day = kDegreeKm;
    r.supply.without_markets_permille = 1000;
    return r;
}
std::vector<std::string> infantry(int n) { return std::vector<std::string>(static_cast<std::size_t>(n), "infantry"); }

// BBB's realm made to reach `realm` development: its capital e at 6 as every capital of 1444, the
// rest over c and d.
void set_realm(sim::GameState& st, int realm) {
    st.provinces.at("e").development = 6;
    st.provinces.at("c").development = (realm - 6) / 2;
    st.provinces.at("d").development = realm - 6 - (realm - 6) / 2;
}

struct Siege {
    sim::MilitaryRules mr;
    sim::Simulation s = line_sim();
    explicit Siege(sim::MilitaryRules rules, int realm) : mr(std::move(rules)) {
        sim::install_economy(s, economy_rules(), nullptr);
        sim::install_military(s, mr, line_graph());
        for (auto& [tag, c] : s.state().countries) c.treasury = 1000 * sim::kDucat;
        set_realm(s.state(), realm);
        EXPECT_TRUE(sim::declare_war(s.state(), mr, "AAA", "BBB").ok);
    }
    // Besieges e with exactly `men` (the last regiment trimmed) and counts the days until it is taken.
    int run(int men, int limit = 3000) {
        const std::uint64_t id = sim::place_army_for_tests(s.state(), mr, "AAA", "e", infantry((men + 999) / 1000));
        auto& last = s.state().armies.at(id).regiments.back();
        last.men -= (men + 999) / 1000 * 1000 - men;
        int days = 0;
        while (s.state().campaign.provinces.at("e").controller.empty() && days < limit) {
            s.advance(1);
            ++days;
        }
        return days;
    }
};

}  // namespace

// The level follows the realm's development across the thresholds; each level its days at parity
// and its extra garrison; an open province has no walls.
TEST(SiegeBalance, TheWallsFollowTheRealm) {
    const auto mr = line_rules();
    const auto& f = mr.sieges.fortification;
    ASSERT_TRUE(f.enabled);
    ASSERT_EQ(f.realm_development.size(), 3u);
    for (const auto& [realm, level] : std::vector<std::pair<int, int>>{{9, 1}, {14, 1}, {15, 2}, {39, 2}, {40, 3}, {99, 3}, {100, 4}, {300, 4}}) {
        Siege x(mr, realm);
        const auto& st = x.s.state();
        ASSERT_EQ(sim::realm_development(st, "BBB"), realm);
        EXPECT_EQ(sim::fortification_level(st, mr, "e"), level) << realm;
        EXPECT_EQ(sim::fortification_level(st, mr, "d"), 0) << "an open province has no walls";
        EXPECT_EQ(sim::siege_days_at_parity(mr, level), f.days_at_parity[static_cast<std::size_t>(level - 1)]);
        EXPECT_EQ(sim::full_garrison_of(st, mr, "e"),
                  st.provinces.at("e").development * mr.sieges.garrison_men_per_development + f.extra_garrison[static_cast<std::size_t>(level - 1)]);
    }
    // Ascending: a larger realm never has weaker walls.
    for (std::size_t i = 1; i < f.days_at_parity.size(); ++i) {
        EXPECT_GT(f.days_at_parity[i], f.days_at_parity[i - 1]);
        EXPECT_GE(f.extra_garrison[i], f.extra_garrison[i - 1]);
    }
}

// With no wear (attrition off) a siege at parity lasts the days of its level, to the day: the pace
// keeps its millionths (330 days are not 334). Twice the garrison, half of them.
TEST(SiegeBalance, ASiegeAtParityLastsTheDaysOfItsWalls) {
    auto mr = line_rules();
    mr.sieges.fortification.attrition_monthly = 0;
    mr.sieges.fortification.famine_monthly = 0;
    for (const auto& [realm, level] : std::vector<std::pair<int, int>>{{12, 1}, {30, 2}, {60, 3}, {150, 4}}) {
        Siege at_parity(mr, realm), twice(mr, realm);
        const int garrison = sim::full_garrison_of(at_parity.s.state(), mr, "e");
        const int days = mr.sieges.fortification.days_at_parity[static_cast<std::size_t>(level - 1)];
        EXPECT_NEAR(at_parity.run(garrison), days, 1) << "level " << level;
        EXPECT_NEAR(twice.run(2 * garrison), days / 2, 1) << "level " << level;
    }
}

// A closed city wears down: every thirty days of blockade it loses its share, more after its
// provisions; the siege then goes faster against what is left. With besiegers half the garrison
// (no progress at all by the pace) the city still falls, by famine and surrender, after more than a
// year: nothing in the rules stops a long siege.
TEST(SiegeBalance, ABlockadeWearsTheGarrisonDownAndALongSiegeEnds) {
    const auto mr = line_rules();
    Siege x(mr, 150);  // level 4
    auto& st = x.s.state();
    const int full = sim::full_garrison_of(st, mr, "e");
    ASSERT_EQ(full, 6 * mr.sieges.garrison_men_per_development + 5000);
    sim::place_army_for_tests(st, mr, "AAA", "e", infantry(4));  // 4000: more than half the garrison (6800), fewer than it
    x.s.advance(29);
    auto v = sim::siege_view(st, mr, "e");
    ASSERT_TRUE(v.has_value());
    EXPECT_TRUE(v->blockade);
    EXPECT_EQ(v->phase, sim::SiegePhase::Stalled) << "fewer besiegers than the garrison: no progress yet";
    EXPECT_EQ(v->garrison_losses, 0);
    x.s.advance(1);
    v = sim::siege_view(st, mr, "e");
    EXPECT_EQ(v->garrison_losses, full * mr.sieges.fortification.attrition_monthly / 1000) << "the first month's wear";
    EXPECT_EQ(v->garrison, full - v->garrison_losses);
    EXPECT_EQ(sim::garrison_of(st, mr, "e"), v->garrison) << "the AI and the reports read the garrison left";
    // Month by month, until it is taken.
    int days = 30, last_losses = v->garrison_losses;
    std::vector<int> monthly;
    while (st.campaign.provinces.at("e").controller.empty() && days < 1500) {
        x.s.advance(1);
        ++days;
        if (const auto now = sim::siege_view(st, mr, "e"); now && now->garrison_losses != last_losses) {
            monthly.push_back(now->garrison_losses - last_losses);
            last_losses = now->garrison_losses;
        }
    }
    EXPECT_EQ(st.campaign.provinces.at("e").controller, "AAA");
    EXPECT_GT(days, 365) << "a long siege is possible";
    ASSERT_GT(monthly.size(), static_cast<std::size_t>(mr.sieges.fortification.provisions_months));
    EXPECT_GT(monthly[static_cast<std::size_t>(mr.sieges.fortification.provisions_months)], monthly[0]) << "famine after the provisions";
    EXPECT_TRUE(sim::check_invariants(st).empty());
}

// The surrender: a garrison worn to surrender_share of its full strength gives the city up even if
// the pace has not reached the end; the journal says so.
TEST(SiegeBalance, AWornGarrisonSurrenders) {
    const auto mr = line_rules();
    Siege x(mr, 150);
    auto& st = x.s.state();
    sim::place_army_for_tests(st, mr, "AAA", "e", infantry(4));
    x.s.advance(1);
    const int full = sim::full_garrison_of(st, mr, "e");
    st.occupations.at("e").garrison_losses = full - full * static_cast<int>(mr.sieges.fortification.surrender_share) / 1000;
    x.s.advance(1);
    EXPECT_EQ(st.campaign.provinces.at("e").controller, "AAA");
    EXPECT_TRUE(std::any_of(st.log.begin(), st.log.end(), [](const sim::LogEntry& e) {
        return e.kind == "siege_won" && e.text.find("arresa per fame") != std::string::npos;
    }));
}

// A lifted siege loses its wear: the next one starts against the full garrison. Supply matters:
// starving besiegers are slower, as before.
TEST(SiegeBalance, ALiftedSiegeStartsAgainAndSupplyMatters) {
    const auto mr = line_rules();
    Siege x(mr, 60);
    auto& st = x.s.state();
    const int full = sim::full_garrison_of(st, mr, "e");
    const std::uint64_t army = sim::place_army_for_tests(st, mr, "AAA", "e", infantry((full + 999) / 1000));
    x.s.advance(65);
    ASSERT_GT(sim::siege_view(st, mr, "e")->garrison_losses, 0);
    ASSERT_TRUE(sim::disband(st, army).ok);
    x.s.advance(1);
    EXPECT_FALSE(sim::siege_view(st, mr, "e").has_value());
    EXPECT_EQ(sim::garrison_of(st, mr, "e"), full) << "no siege, no wear";
    sim::place_army_for_tests(st, mr, "AAA", "e", infantry((full + 999) / 1000));
    x.s.advance(1);
    EXPECT_EQ(sim::siege_view(st, mr, "e")->garrison_losses, 0);
    const int days = sim::siege_days_at_parity(mr, 3);
    EXPECT_GT(sim::siege_daily_millionths(mr, full, full, 1000, days), sim::siege_daily_millionths(mr, full, full, 0, days));
    EXPECT_EQ(sim::siege_daily_millionths(mr, full - 1, full, 1000, days), 0) << "fewer than the garrison: no progress";
    EXPECT_EQ(sim::siege_daily_millionths(mr, 10 * full, full, 1000, days), sim::siege_daily_millionths(mr, 2 * full, full, 1000, days)) << "capped";
}

// The fortification off is the rule of P1.1: the same 120 days and the same garrison everywhere.
TEST(SiegeBalance, OffIsTheRuleOfBefore) {
    auto mr = line_rules();
    mr.sieges.fortification.enabled = false;
    Siege x(mr, 150);
    const auto& st = x.s.state();
    EXPECT_EQ(sim::fortification_level(st, mr, "e"), 0);
    EXPECT_EQ(sim::full_garrison_of(st, mr, "e"), st.provinces.at("e").development * mr.sieges.garrison_men_per_development);
    EXPECT_EQ(sim::siege_days_at_parity(mr, 0), mr.sieges.days_at_parity);
    const int garrison = sim::full_garrison_of(st, mr, "e");
    sim::place_army_for_tests(x.s.state(), mr, "AAA", "e", infantry((2 * garrison + 999) / 1000));
    x.s.advance(10);
    const auto& o = st.occupations.at("e");
    EXPECT_EQ(o.garrison_losses, 0);
    EXPECT_EQ(o.progress_rest, 0);
    EXPECT_EQ(o.blockade_days, 0);
}

// The rules are checked: one value per level, thresholds ascending, shares in range.
TEST(SiegeBalance, TheRulesAreChecked) {
    const auto er = economy_rules();
    std::ifstream in(test::source_dir() / "data/rules/military.json");
    const nlohmann::json good = nlohmann::json::parse(in);
    const auto dir = test::temp_dir("siege_balance_rules");
    auto rejected = [&](const char* key, const nlohmann::json& value) {
        nlohmann::json j = good;
        j["sieges"]["fortification"][key] = value;
        std::ofstream(dir / "military.json") << j.dump();
        geo::IssueLog log;
        return !sim::load_military_rules(dir / "military.json", log, &er).has_value();
    };
    EXPECT_TRUE(rejected("realm_development", {40, 15, 100}));
    EXPECT_TRUE(rejected("days_at_parity", {100, 160, 240}));
    EXPECT_TRUE(rejected("extra_garrison", {0, 1000, -1, 5000}));
    EXPECT_TRUE(rejected("days_at_parity", {100, 0, 240, 330}));
    EXPECT_TRUE(rejected("surrender_share", 1.0));
    EXPECT_TRUE(rejected("attrition_monthly", 1.5));
    EXPECT_FALSE(rejected("attrition_monthly", 0.0));
}

// The AI keeps a blockade: an army of the AI standing in an enemy capital with fewer men than the
// garrison but at least blockade_share of it stays there (the city wears down, the siege can end);
// with fewer still it goes. Before P1.3.2 it left as soon as it had fewer men than the garrison.
TEST(SiegeBalance, TheAiKeepsABlockade) {
    const auto er = economy_rules();
    auto mr = line_rules();
    for (const int men : {2000, 1000}) {
        auto s = line_sim();
        sim::install_economy(s, er, nullptr);
        const auto g = line_graph();
        sim::install_military(s, mr, g);
        sim::install_military_ai(s, er, mr, g);
        auto& st = s.state();
        for (auto& [tag, c] : st.countries) c.treasury = 0;
        st.player = "BBB";  // AAA decides
        set_realm(st, 9);
        st.provinces.at("e").development = 10;  // a garrison of 3000, level 1
        ASSERT_TRUE(sim::declare_war(st, mr, "AAA", "BBB").ok);
        ASSERT_EQ(sim::garrison_of(st, mr, "e"), 3000);
        const std::uint64_t army = sim::place_army_for_tests(st, mr, "AAA", "e", infantry(men / 1000));
        const auto months = st.months_run;
        while (st.months_run < months + 2) s.advance(1);
        ASSERT_TRUE(st.armies.count(army));
        const sim::Army& a = st.armies.at(army);
        if (men == 2000) {
            EXPECT_EQ(a.province, "e") << "2000 of 3000: the city stays closed";
            EXPECT_FALSE(a.moving());
            EXPECT_TRUE(st.occupations.count("e"));
            EXPECT_GT(st.ai_diagnostics["war_army_months:blockading"], 0);
        } else {
            EXPECT_EQ(st.ai_diagnostics["war_army_months:blockading"], 0) << "1000 of 3000: no blockade to keep";
        }
    }
}

// --- P1.3.3: the AI's plan of a siege (docs/military.md, "IA: strategia degli assedi") -------------

namespace {

// AAA (the AI) at war with BBB (the player, left alone); BBB's capital e has a garrison of 3000 (level 1).
struct AiWar {
    sim::EconomyRules er = economy_rules();
    sim::MilitaryRules mr = line_rules();
    sim::Simulation s = line_sim();
    std::shared_ptr<sim::MovementGraph> g = line_graph();
    explicit AiWar(sim::MilitaryRules rules) : mr(std::move(rules)) {
        // The capital is the target here (an open province of BBB is one link nearer): what is tested is
        // the plan of the siege, not the choice of the target (SiegeBalance.TheNearestOpenTargetComesFirst).
        if (mr.ai_sieges.capital_preference_days == 0) mr.ai_sieges.capital_preference_days = 30;
        sim::install_economy(s, er, nullptr);
        sim::install_military(s, mr, g);
        sim::install_military_ai(s, er, mr, g);
        auto& st = s.state();
        for (auto& [tag, c] : st.countries) c.treasury = 0;  // no recruits, no commanders: only its decisions
        st.player = "BBB";
        set_realm(st, 9);
        st.provinces.at("e").development = 10;
        EXPECT_TRUE(sim::declare_war(st, mr, "AAA", "BBB").ok);
        EXPECT_EQ(sim::garrison_of(st, mr, "e"), 3000);
    }
    void next_month() {
        const auto months = s.state().months_run;
        while (s.state().months_run == months) s.advance(1);
    }
    std::int64_t diag(const char* kind) {
        const auto it = s.state().ai_diagnostics.find(kind);
        return it == s.state().ai_diagnostics.end() ? 0 : it->second;
    }
};

}  // namespace

// Too weak to press (3000 men: the margin of P1.2.5 asks 3600) but enough to close the city with the
// blockade's margin (1500 x 1.2 = 1800): the AI marches to blockade it. 1000 men: not even that.
TEST(SiegeBalance, TheAiPlansABlockadeWhereItCannotPress) {
    {
        AiWar w(line_rules());
        const std::uint64_t army = sim::place_army_for_tests(w.s.state(), w.mr, "AAA", "c", infantry(3));
        w.next_month();
        EXPECT_EQ(w.diag("siege_plan_blockade"), 1);
        EXPECT_EQ(w.s.state().armies.at(army).order.destination, "e");
    }
    {
        AiWar w(line_rules());
        const std::uint64_t army = sim::place_army_for_tests(w.s.state(), w.mr, "AAA", "c", infantry(1));
        w.next_month();
        EXPECT_EQ(w.diag("siege_plan_blockade"), 0);
        EXPECT_EQ(w.diag("capital_discouraged"), 1);
        EXPECT_NE(w.s.state().armies.at(army).order.destination, "e") << "not the capital: an open target, if any";
    }
}

// Strong enough to press and in time: it attacks at once (P1.2.5's advice, the forecast agrees).
TEST(SiegeBalance, TheAiAttacksWhenItCanTakeItInTime) {
    AiWar w(line_rules());
    const std::uint64_t army = sim::place_army_for_tests(w.s.state(), w.mr, "AAA", "c", infantry(4));
    w.next_month();
    EXPECT_EQ(w.diag("capital_advised"), 1);
    EXPECT_EQ(w.s.state().armies.at(army).order.destination, "e");
}

// The war will not last long enough (a horizon of 20 days, a siege of about 80): no siege, another target.
TEST(SiegeBalance, TheAiDoesNotStartASiegeThatWouldOutlastTheWar) {
    auto mr = line_rules();
    mr.war.consolidated = false;  // the horizon by the clock (--without-e451); E4.5.1 reads the state of the war
    mr.ai_sieges.war_horizon_months = 0;
    mr.ai_sieges.min_horizon_days = 20;
    AiWar w(mr);
    const std::uint64_t army = sim::place_army_for_tests(w.s.state(), w.mr, "AAA", "c", infantry(4));
    w.next_month();
    EXPECT_EQ(w.diag("capital_advised"), 0);
    EXPECT_EQ(w.diag("why:time:AAA>e"), 1) << "discouraged for the time it would take";
    EXPECT_NE(w.s.state().armies.at(army).order.destination, "e");
}

// Besieging, and an enemy army that can reach the walls makes the odds hopeless: the siege is given
// up; besieging with a war about to end, too: the forecast says it would not fall in time.
TEST(SiegeBalance, TheAiGivesUpASiegeForAReliefOrForTime) {
    {
        AiWar w(line_rules());
        sim::place_army_for_tests(w.s.state(), w.mr, "AAA", "e", infantry(2));  // a blockade (2000 of 3000)
        sim::place_army_for_tests(w.s.state(), w.mr, "BBB", "c", infantry(20));  // a relief two days away
        w.next_month();
        EXPECT_GE(w.diag("siege_given_up:relief"), 1);
    }
    {
        auto mr = line_rules();
        mr.war.consolidated = false;  // the horizon by the clock (--without-e451); E4.5.1 reads the state of the war
        mr.ai_sieges.war_horizon_months = 0;
        mr.ai_sieges.min_horizon_days = 10;
        AiWar w(mr);
        sim::place_army_for_tests(w.s.state(), w.mr, "AAA", "e", infantry(2));
        w.next_month();
        EXPECT_GE(w.diag("siege_given_up:too_long"), 1) << "a blockade of months with ten days of war left";
        EXPECT_EQ(w.diag("war_army_months:blockading"), 0);
    }
}

// The forecast is the rule itself: a siege at parity with full supply and no wear forecasts the days of
// its level; with the wear, sooner; a blockade forecasts its fall by famine; nothing changes the state.
TEST(SiegeBalance, TheForecastFollowsTheRules) {
    auto mr = line_rules();
    Siege x(mr, 150);  // level 4: 330 days at parity
    const auto& st = x.s.state();
    const int full = sim::full_garrison_of(st, mr, "e");
    const auto before = x.s.checksum();
    auto quiet = mr;
    quiet.sieges.fortification.attrition_monthly = 0;
    quiet.sieges.fortification.famine_monthly = 0;
    EXPECT_NEAR(sim::forecast_siege(st, quiet, "e", "AAA", full, 1000, 2000).days, 330, 1);
    const auto worn = sim::forecast_siege(st, mr, "e", "AAA", full, 1000, 2000);
    EXPECT_GT(worn.days, 0);
    EXPECT_LT(worn.days, 330) << "the wear of the garrison speeds it up";
    const auto blockade = sim::forecast_siege(st, mr, "e", "AAA", full * 6 / 10, 1000, 3000);
    EXPECT_GT(blockade.days, 365);
    EXPECT_TRUE(blockade.surrender || blockade.days > 0);
    EXPECT_EQ(sim::forecast_siege(st, mr, "e", "AAA", full / 4, 1000, 3000).days, -1) << "a quarter of the garrison never closes the city";
    EXPECT_EQ(x.s.checksum(), before) << "a forecast changes nothing";
}

// --- P1.3.3: why a siege was interrupted (the military report, docs/simulation.md) ---------------

namespace {

// Runs a siege of e by AAA and ends it with `end` on day 40; returns the causes the report gives and
// checks that observing it changed nothing (the same checksum as an unobserved twin).
std::map<std::string, int> interruption(const std::function<void(sim::GameState&, const sim::MilitaryRules&, std::uint64_t)>& end) {
    const auto mr = line_rules();
    const auto er = economy_rules();
    Siege seen(mr, 30), unseen(mr, 30);
    const std::uint64_t army = sim::place_army_for_tests(seen.s.state(), mr, "AAA", "e", infantry(5));
    sim::place_army_for_tests(unseen.s.state(), mr, "AAA", "e", infantry(5));
    const auto graph = line_graph();
    sim::MilitaryReport report(seen.s, mr, &er, graph.get());
    for (int day = 0; day < 60; ++day) {
        if (day == 40) {
            end(seen.s.state(), mr, army);
            end(unseen.s.state(), mr, army);
        }
        seen.s.advance(1);
        unseen.s.advance(1);
        report.observe(seen.s);
        EXPECT_EQ(seen.s.checksum(), unseen.s.checksum()) << "day " << day;
    }
    report.finish(seen.s);
    const nlohmann::json j = nlohmann::json::parse(report.json());
    std::map<std::string, int> causes;
    for (const auto& x : j.at("sieges").at("interrupted")) {
        ++causes[x.at("cause").get<std::string>()];
        EXPECT_EQ(x.at("province"), "e");
        EXPECT_EQ(x.at("besieger"), "AAA");
        EXPECT_EQ(x.at("holder"), "BBB");
        EXPECT_GE(x.at("days").get<int>(), 39);
        EXPECT_EQ(x.at("besiegers_start").get<int>(), 5000);
        EXPECT_GT(x.at("garrison_start").get<int>(), 0);
    }
    return causes;
}

}  // namespace

TEST(SiegeBalance, InterruptionsHaveTheirCause) {
    // Disbanded.
    EXPECT_EQ(interruption([](sim::GameState& st, const sim::MilitaryRules&, std::uint64_t a) { ASSERT_TRUE(sim::disband(st, a).ok); }),
              (std::map<std::string, int>{{"disbanded", 1}}));
    // Ordered away (the player governs AAA here).
    EXPECT_EQ(interruption([](sim::GameState& st, const sim::MilitaryRules& mr, std::uint64_t a) {
                  ASSERT_TRUE(sim::order_move(st, mr, *line_graph(), a, "d").ok);
              }),
              (std::map<std::string, int>{{"ordered_away_by_player", 1}}));
    // A relief army beats the besiegers: they retreat (or are destroyed).
    const auto beaten = interruption([](sim::GameState& st, const sim::MilitaryRules& mr, std::uint64_t) {
        sim::place_army_for_tests(st, mr, "BBB", "e", infantry(30));
    });
    ASSERT_EQ(beaten.size(), 1u);
    const std::string cause = beaten.begin()->first;
    EXPECT_TRUE(cause == "retreated_after_battle" || cause == "destroyed_in_battle") << cause;
}

// A blockade lasts: with an enemy army that can come within relief_days and that its besiegers could
// not face, it is not planned (the blockades of great capitals broken by a relief, P1.3.3 simulations).
// The relief here marches slowly: about 46 days to the walls, beyond the 30 of the defenders of P1.2.5
// (which alone would let the blockade be planned), within the 60 of relief_days.
TEST(SiegeBalance, NoBlockadeAgainstAReliefItCouldNotFace) {
    for (const int relief_days : {60, 20}) {
        auto mr = line_rules();
        mr.ai_sieges.relief_days = relief_days;
        AiWar w(mr);
        sim::place_army_for_tests(w.s.state(), w.mr, "AAA", "c", infantry(3));
        const std::uint64_t relief = sim::place_army_for_tests(w.s.state(), w.mr, "BBB", "x", infantry(12));
        sim::Army& slow = w.s.state().armies.at(relief);  // forty days a degree: x-d-e (0.64 + 0.5 degrees) in about 46
        slow.km_per_day = kDegreeKm / 40;
        for (sim::Regiment& r : slow.regiments) r.km_per_day = kDegreeKm / 40;
        w.next_month();
        EXPECT_EQ(w.diag("siege_plan_blockade"), relief_days == 60 ? 0 : 1) << "relief_days " << relief_days;
    }
}

// P1.3.4: when a surrender by famine can happen (MILITARY_SIEGE_BALANCE.md, §Q3). The garrison wears
// down only while the city is closed (besiegers at least half the garrison left); the siege advances as
// soon as the besiegers are at least the garrison left; at a quarter of the full garrison the city gives
// up. Well-supplied besiegers keep their strength: the garrison falls to them and they take the city by
// their progress. Besiegers short of supply shrink: if they shrink less than the garrison they never
// reach it and the city gives up, always after the same time (provisions_months of 2 %, then famine
// at 8 % a month down to a quarter: about 660 days); if they shrink faster, they lose the blockade.
// The rule works; surrenders are rare in play because they need almost two years of blockade.
TEST(SiegeBalance, WhenFamineEndsASiege) {
    const auto mr = line_rules();
    Siege x(mr, 150);  // level 4: a full garrison of 6800
    const auto& st = x.s.state();
    const int full = sim::full_garrison_of(st, mr, "e");
    const auto forecast = [&](int share, int supply) { return sim::forecast_siege(st, mr, "e", "AAA", full * share / 100, supply, 4000); };
    // Full supply: always by the progress, sooner with more men.
    for (int share = 50; share <= 100; share += 10) {
        const auto f = forecast(share, 1000);
        EXPECT_GT(f.days, 0) << share;
        EXPECT_FALSE(f.surrender) << share;
    }
    EXPECT_LT(forecast(100, 1000).days, forecast(50, 1000).days);
    // Short of supply: the surrender, after about 660 days (the time the garrison takes to a quarter).
    for (const auto& [share, supply] : std::vector<std::pair<int, int>>{{60, 250}, {60, 500}, {70, 0}, {90, 250}}) {
        const auto f = forecast(share, supply);
        EXPECT_TRUE(f.surrender) << share << "% supply " << supply;
        EXPECT_NEAR(f.days, 660, 2) << share << "% supply " << supply;
    }
    // Too few and starving: the blockade is lost, nothing ends it.
    EXPECT_EQ(forecast(50, 0).days, -1);
}

// P1.3.4: without a preference for capitals (the default since P1.3.4) the nearest open target comes
// first; with one of 30 days (P1.3.3) the capital two days farther is weighed instead.
TEST(SiegeBalance, TheNearestOpenTargetComesFirst) {
    for (const int preference : {0, 30}) {
        auto mr = line_rules();
        mr.ai_sieges.capital_preference_days = preference;
        const auto er = economy_rules();
        auto s = line_sim();
        const auto g = line_graph();
        sim::install_economy(s, er, nullptr);
        sim::install_military(s, mr, g);
        sim::install_military_ai(s, er, mr, g);
        auto& st = s.state();
        for (auto& [tag, c] : st.countries) c.treasury = 0;
        st.player = "BBB";
        st.provinces.at("e").development = 10;
        ASSERT_TRUE(sim::declare_war(st, mr, "AAA", "BBB").ok);
        const std::uint64_t army = sim::place_army_for_tests(st, mr, "AAA", "b", infantry(4));
        const auto months = st.months_run;
        while (st.months_run == months) s.advance(1);
        const std::string goal = st.armies.at(army).order.destination;
        if (preference == 0) EXPECT_NE(goal, "e") << "an open province of BBB is nearer";
        else EXPECT_EQ(goal, "e") << "the capital is weighed within the preference";
    }
}
