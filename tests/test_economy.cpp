// Economy, phase 3.4 (docs/economy.md): income from defined sources, expenses
// that really leave the treasury, taxes and stability, investment, loans and
// bankruptcy, and a whole campaign without anomalies.

#include <gtest/gtest.h>

#include "sim/ai.hpp"
#include "sim/economy.hpp"
#include "sim/save.hpp"
#include "test_support.hpp"

using namespace aeternum;

namespace {

sim::EconomyRules rules() {
    geo::IssueLog log;
    auto r = sim::load_economy_rules(test::source_dir() / "data/rules/economy.json", log);
    EXPECT_TRUE(r.has_value());
    return r ? *r : sim::EconomyRules{};
}

// Two states: AAA with three provinces (capital a1), BBB with one.
sim::Simulation tiny() {
    world::Campaign c;
    c.start_date = "1444-01-01";
    world::Nation a;
    a.tag = "AAA";
    a.name = "Alfa";
    a.capital = "a1";
    world::Nation b;
    b.tag = "BBB";
    b.name = "Beta";
    world::Nation z;
    z.tag = "ZZZ";
    z.name = "Senza terre";
    c.nations = {a, b, z};
    for (const char* id : {"a1", "a2", "a3"}) c.provinces[id].owner = "AAA";
    c.provinces["b1"].owner = "BBB";
    c.provinces["nobody"];
    sim::Setup setup;
    setup.scenario = "test";
    return sim::Simulation(std::move(c), setup);
}

}  // namespace

TEST(Economy, RulesComeFromTheDataFile) {
    const auto r = rules();
    ASSERT_EQ(r.tax_levels.size(), 3u);
    EXPECT_EQ(r.tax_levels[1].income_permille, 1000);
    EXPECT_EQ(r.tax_per_development_yearly, 1000) << "1 ducat per development point per year, as the prototype";
    geo::IssueLog log;
    EXPECT_FALSE(sim::load_economy_rules(test::source_dir() / "data/rules/none.json", log).has_value());
    EXPECT_TRUE(log.has_errors());
}

TEST(Economy, SetupFollowsTheRules) {
    auto s = tiny();
    const auto r = rules();
    sim::install_economy(s, r, nullptr);
    const auto& st = s.state();
    EXPECT_EQ(st.provinces.at("a1").development, r.development_base + r.capital_bonus) << "the capital";
    EXPECT_EQ(st.provinces.at("a2").development, r.development_base);
    EXPECT_EQ(sim::total_development(st, "AAA"), 3 * r.development_base + r.capital_bonus);
    const sim::Ledger l = sim::forecast(st, r, "AAA");
    EXPECT_GT(l.tax, 0);
    EXPECT_GT(l.production, 0);
    EXPECT_EQ(l.court, r.court_per_development_monthly * sim::total_development(st, "AAA"));
    EXPECT_GT(l.administration, 0);
    EXPECT_EQ(l.interest, 0);
    EXPECT_EQ(st.countries.at("AAA").treasury, l.income() * 6) << "six months of income to start";
    EXPECT_EQ(sim::forecast(st, r, "ZZZ").expenses(), 0) << "a state without land has no accounts";
    // Installing again (a loaded save) keeps the economy.
    s.state().countries["AAA"].treasury = 123;
    sim::install_economy(s, r, nullptr);
    EXPECT_EQ(s.state().countries.at("AAA").treasury, 123);
}

TEST(Economy, MonthlyAccountsMoveTheTreasury) {
    auto s = tiny();
    const auto r = rules();
    sim::install_economy(s, r, nullptr);
    const sim::Money before = s.state().countries.at("AAA").treasury;
    const sim::Ledger expected = sim::forecast(s.state(), r, "AAA");
    s.advance(31);  // to 1 February: one month closes
    const auto& c = s.state().countries.at("AAA");
    EXPECT_EQ(c.treasury, before + expected.balance()) << "income and expenses are exactly what the forecast said";
    EXPECT_EQ(c.last_month.tax, expected.tax);
    ASSERT_EQ(c.history.size(), 1u);
    EXPECT_EQ(c.history[0].income, expected.income());
    s.advance(365 * 3);
    EXPECT_EQ(s.state().countries.at("AAA").history.size(), 24u) << "two years of history are kept";
}

TEST(Economy, TaxesTradeIncomeForStability) {
    auto s = tiny();
    const auto r = rules();
    sim::install_economy(s, r, nullptr);
    auto& st = s.state();
    const sim::Money normal = sim::forecast(st, r, "AAA").tax;
    EXPECT_TRUE(sim::set_tax_level(st, r, "AAA", 2).ok);
    EXPECT_FALSE(sim::set_tax_level(st, r, "AAA", 2).ok) << "already there";
    EXPECT_FALSE(sim::set_tax_level(st, r, "AAA", 7).ok);
    EXPECT_GT(sim::forecast(st, r, "AAA").tax, normal);
    s.advance(365 * 5);
    EXPECT_LT(s.state().countries.at("AAA").stability, -1000) << "five years of high taxes cost stability";
    EXPECT_GE(s.state().countries.at("AAA").stability, r.stability_min);
    const sim::Money unstable = sim::forecast(s.state(), r, "AAA").production;
    EXPECT_TRUE(sim::set_tax_level(s.state(), r, "AAA", 0).ok);
    s.advance(365 * 10);
    EXPECT_GT(s.state().countries.at("AAA").stability, 0) << "low taxes restore it";
    EXPECT_GT(sim::forecast(s.state(), r, "AAA").production, unstable) << "stability raises income";
}

TEST(Economy, InvestmentHasCostsAndRequirements) {
    auto s = tiny();
    const auto r = rules();
    sim::install_economy(s, r, nullptr);
    auto& st = s.state();
    EXPECT_FALSE(sim::invest_in_province(st, r, "AAA", "b1").ok) << "not its province";
    st.countries["AAA"].treasury = 0;
    const auto poor = sim::invest_in_province(st, r, "AAA", "a2");
    EXPECT_FALSE(poor.ok);
    EXPECT_NE(poor.reason.find("servono"), std::string::npos) << "the missing requirement is explained";
    st.countries["AAA"].treasury = 1000 * sim::kDucat;
    const sim::Money cost = sim::investment_cost(st, r, "a2");
    const sim::Money income = sim::forecast(st, r, "AAA").income();
    ASSERT_TRUE(sim::invest_in_province(st, r, "AAA", "a2").ok);
    EXPECT_EQ(st.countries["AAA"].treasury, 1000 * sim::kDucat - cost);
    EXPECT_EQ(st.provinces["a2"].development, r.development_base + 1);
    EXPECT_GT(sim::forecast(st, r, "AAA").income(), income);
    EXPECT_GT(sim::investment_cost(st, r, "a2"), cost) << "each point costs more";
    st.campaign.provinces["a3"].controller = "BBB";
    EXPECT_FALSE(sim::invest_in_province(st, r, "AAA", "a3").ok) << "not in an occupied province";
}

TEST(Economy, LoansInterestAndBankruptcy) {
    auto s = tiny();
    const auto r = rules();
    sim::install_economy(s, r, nullptr);
    auto& st = s.state();
    const sim::Money t0 = st.countries["AAA"].treasury;
    ASSERT_TRUE(sim::take_loan(st, r, "AAA").ok);
    const sim::Money loan = st.countries["AAA"].loans.front();
    EXPECT_EQ(st.countries["AAA"].treasury, t0 + loan);
    EXPECT_GE(loan, r.loan_minimum);
    EXPECT_GT(sim::forecast(st, r, "AAA").interest, 0) << "debt costs interest every month";
    ASSERT_TRUE(sim::repay_loan(st, "AAA").ok);
    EXPECT_FALSE(sim::repay_loan(st, "AAA").ok) << "no debt left";
    for (int i = 0; i < r.max_loans; ++i) ASSERT_TRUE(sim::take_loan(st, r, "AAA").ok);
    EXPECT_FALSE(sim::take_loan(st, r, "AAA").ok) << "no more than max_loans";
    // A treasury far below zero: no loan can cover it, so the state goes bankrupt.
    st.countries["AAA"].treasury = -1000000 * sim::kDucat;
    s.advance(31);
    const auto& c = s.state().countries.at("AAA");
    EXPECT_EQ(c.bankruptcies, 1);
    EXPECT_TRUE(c.loans.empty());
    EXPECT_EQ(c.stability, r.bankruptcy_stability);
    bool logged = false;
    for (const auto& l : s.state().log) logged = logged || l.kind == "bankruptcy";
    EXPECT_TRUE(logged);
    // A small deficit is covered by a forced loan instead.
    s.state().countries["BBB"].treasury = -1 * sim::kDucat;
    s.advance(29);
    EXPECT_EQ(s.state().countries.at("BBB").loans.size(), 1u);
    EXPECT_GE(s.state().countries.at("BBB").treasury, 0);
}

TEST(Economy, WholeCampaignRunsWithoutAnomalies) {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    ASSERT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    sim::Simulation s(std::move(*c), setup);
    const auto r = rules();
    sim::install_core_rules(s);
    sim::schedule_documented_events(s);
    sim::install_economy(s, r, nullptr);
    s.advance(365 * 50);
    int alive = 0;
    for (const auto& [tag, ce] : s.state().countries) {
        if (sim::provinces_held(s.state(), tag) == 0) continue;
        ++alive;
        EXPECT_GE(ce.treasury, 0) << tag << ": deficits are covered by loans";
        EXPECT_LT(ce.treasury, 1'000'000'000 * sim::kDucat) << tag;
        EXPECT_GE(ce.stability, r.stability_min);
        EXPECT_LE(ce.stability, r.stability_max);
    }
    EXPECT_GT(alive, 250);
    // Save and load keep the economy exactly.
    const auto dir = test::temp_dir("economy_save");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "e.json", error)) << error;
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "e.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    EXPECT_EQ(back->checksum(), s.checksum());
    EXPECT_EQ(back->state().countries.at("VEN").treasury, s.state().countries.at("VEN").treasury);
}

// The AI governs the other states with the player's actions and checks, never the player's state.
TEST(Economy, EconomicAiInvestsRepaysAndLeavesThePlayerAlone) {
    auto s = tiny();
    const auto r = rules();
    sim::install_economy(s, r, nullptr);
    sim::install_economic_ai(s, r);
    s.state().player = "AAA";
    s.state().countries["BBB"].treasury = 2000 * sim::kDucat;
    ASSERT_TRUE(sim::take_loan(s.state(), r, "BBB").ok);
    const int player_dev = sim::total_development(s.state(), "AAA");
    const int ai_dev = sim::total_development(s.state(), "BBB");
    s.advance(31);
    EXPECT_TRUE(s.state().countries.at("BBB").loans.empty()) << "debt repaid when the money is there";
    EXPECT_GT(sim::total_development(s.state(), "BBB"), ai_dev) << "money above the reserve is invested";
    s.state().countries["AAA"].treasury = 5000 * sim::kDucat;
    s.advance(365);
    EXPECT_EQ(sim::total_development(s.state(), "AAA"), player_dev) << "the player's state is never touched";
    // Determinism with the AI running.
    auto again = tiny();
    sim::install_economy(again, r, nullptr);
    sim::install_economic_ai(again, r);
    again.state().player = "AAA";
    again.state().countries["BBB"].treasury = 2000 * sim::kDucat;
    ASSERT_TRUE(sim::take_loan(again.state(), r, "BBB").ok);
    again.advance(31);
    again.state().countries["AAA"].treasury = 5000 * sim::kDucat;
    again.advance(365);
    EXPECT_EQ(again.checksum(), s.checksum());
}

// --- phase 1.8: fiscal relief, an experimental policy of the economic AI ----------------------------------------------------

namespace {

sim::AiEconomyPolicy relief_policy() {
    sim::AiEconomyPolicy p;
    p.fiscal_relief = true;
    return p;
}

// BBB alone under the AI (AAA is the player), with `months` months of its income in the treasury.
sim::Simulation relief_world(bool relief, std::int64_t months) {
    auto s = tiny();
    const auto r = rules();
    sim::install_economy(s, r, nullptr);
    sim::install_economic_ai(s, r, relief ? relief_policy() : sim::AiEconomyPolicy{});
    s.state().player = "AAA";
    const sim::Money income = sim::forecast(s.state(), r, "BBB").income();
    s.state().countries["BBB"].treasury = income * months;
    return s;
}

}  // namespace

TEST(Phase18FiscalRelief, OffByDefaultAndInTheGame) {
    EXPECT_FALSE(sim::AiEconomyPolicy{}.fiscal_relief);
    auto s = relief_world(false, 500);
    s.advance(400);
    EXPECT_EQ(s.state().countries.at("BBB").tax_level, 1) << "the baseline never lowers the taxes of a stable state";
}

TEST(Phase18FiscalRelief, ARichStateAtPeaceLowersItsTaxesAndGainsStability) {
    auto relief = relief_world(true, 500), control = relief_world(false, 500);
    relief.advance(40);
    control.advance(40);
    EXPECT_EQ(relief.state().countries.at("BBB").tax_level, 0);
    relief.advance(700);
    control.advance(700);
    EXPECT_GT(relief.state().countries.at("BBB").stability, control.state().countries.at("BBB").stability) << "the low level raises stability (economy.json)";
    // The cost is in the ledger, as taxes not raised: no new item, nothing counted twice.
    EXPECT_LT(relief.state().countries.at("BBB").last_month.tax, control.state().countries.at("BBB").last_month.tax);
}

TEST(Phase18FiscalRelief, AStateBelowTheReserveKeepsItsTaxes) {
    auto s = relief_world(true, 40);
    s.advance(100);
    EXPECT_EQ(s.state().countries.at("BBB").tax_level, 1) << "40 months of income: under the 60 of the relief";
}

TEST(Phase18FiscalRelief, WarStopsTheReliefAndBringsTheTaxesBack) {
    auto s = relief_world(true, 500);
    s.state().campaign.relations.push_back({"war", "BBB", "AAA", "1444-01-01", "test", "", ""});
    s.advance(100);
    EXPECT_EQ(s.state().countries.at("BBB").tax_level, 1) << "no relief at war";
    auto t = relief_world(true, 500);
    t.advance(40);
    ASSERT_EQ(t.state().countries.at("BBB").tax_level, 0);
    t.state().campaign.relations.push_back({"war", "BBB", "AAA", "1444-02-15", "test", "", ""});
    t.advance(40);
    EXPECT_EQ(t.state().countries.at("BBB").tax_level, 1) << "a war ends the relief of a stable state";
}

TEST(Phase18FiscalRelief, UnderTheFloorTheTaxesComeBackUnlessTheStateIsUnstable) {
    auto s = relief_world(true, 500);
    s.advance(40);
    ASSERT_EQ(s.state().countries.at("BBB").tax_level, 0);
    s.state().countries["BBB"].treasury = 0;
    s.state().countries["BBB"].stability = 500;
    s.advance(40);
    EXPECT_EQ(s.state().countries.at("BBB").tax_level, 1) << "the reserve fell under 36 months";
    auto u = relief_world(true, 500);
    u.advance(40);
    u.state().countries["BBB"].treasury = 0;
    u.state().countries["BBB"].stability = -1000;
    u.advance(31);
    EXPECT_EQ(u.state().countries.at("BBB").tax_level, 0) << "an unstable state keeps the low taxes";
}

TEST(Phase18FiscalRelief, DebtIsRepaidFirst) {
    auto s = relief_world(true, 500);
    ASSERT_TRUE(sim::take_loan(s.state(), rules(), "BBB").ok);
    s.advance(40);
    EXPECT_TRUE(s.state().countries.at("BBB").loans.empty());
    EXPECT_EQ(s.state().countries.at("BBB").tax_level, 0);
}

TEST(Phase18FiscalRelief, TheSameWorldGivesTheSameResult) {
    auto a = relief_world(true, 500), b = relief_world(true, 500);
    a.advance(800);
    b.advance(800);
    EXPECT_EQ(a.checksum(), b.checksum());
}
