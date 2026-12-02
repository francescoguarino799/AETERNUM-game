// Balance of the economy, Macrophase 3, phase 3.1 (docs/economy.md): monthly
// accounts by category, investments priced on what they bring back, taxes
// that trade the present for the future, loans proportional to income,
// bankruptcy written off once with credit suspended, notices, the economic AI,
// persistence, and a 60-month study of a representative sample of 1444 states.

#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>

#include <nlohmann/json.hpp>

#include "sim/ai.hpp"
#include "sim/economy.hpp"
#include "sim/economy_study.hpp"
#include "sim/journal.hpp"
#include "sim/save.hpp"
#include "test_support.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;

namespace {

sim::EconomyRules rules() {
    geo::IssueLog log;
    auto r = sim::load_economy_rules(test::source_dir() / "data/rules/economy.json", log);
    EXPECT_TRUE(r.has_value());
    return r ? *r : sim::EconomyRules{};
}

// AAA: three provinces (capital a1), BBB: one province. `player` governs one of them.
sim::Simulation tiny(const std::string& player = "") {
    world::Campaign c;
    c.start_date = "1444-01-01";
    world::Nation a;
    a.tag = "AAA";
    a.name = "Alfa";
    a.capital = "a1";
    world::Nation b;
    b.tag = "BBB";
    b.name = "Beta";
    c.nations = {a, b};
    for (const char* id : {"a1", "a2", "a3"}) c.provinces[id].owner = "AAA";
    c.provinces["b1"].owner = "BBB";
    sim::Setup setup;
    setup.scenario = "test";
    setup.player = player;
    return sim::Simulation(std::move(c), setup);
}

// Whole months from the current day (the accounts close on the first of each month).
void months(sim::Simulation& s, int n) {
    const sim::Date d = s.state().date();
    const int m = d.month - 1 + n;
    s.advance(sim::to_serial(sim::Date{d.year + m / 12, m % 12 + 1, 1}) - s.state().today);
}

std::optional<world::Campaign> world_1444() {
    geo::IssueLog log;
    return world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
}

}  // namespace

TEST(EconomyBalance, MonthlyAccountsByCategoryFollowTheRules) {
    const auto r = rules();
    auto s = tiny();
    sim::install_economy(s, r, nullptr);
    const auto& st = s.state();
    // AAA: development 5 (capital) + 3 + 3 = 11, normal taxes, zero stability, no coast.
    ASSERT_EQ(sim::total_development(st, "AAA"), 11);
    const sim::Ledger l = sim::forecast(st, r, "AAA");
    EXPECT_EQ(l.tax, (5 * 1000 / 12) + (3 * 1000 / 12) * 2) << "1 ducat per point per year, per province";
    EXPECT_EQ(l.production, (5 * 500 / 12) + (3 * 500 / 12) * 2);
    EXPECT_EQ(l.court, 20 * 11);
    EXPECT_EQ(l.administration, (50 * 3 * 1030 + 500) / 1000) << "0.05 per province, growing 1% per province held (rounded)";
    EXPECT_EQ(l.interest, 0);
    // Stability scales every income by 10% per point.
    s.state().countries["AAA"].stability = 2000;
    const sim::Ledger stable = sim::forecast(s.state(), r, "AAA");
    EXPECT_GT(stable.tax, l.tax * 119 / 100) << "+2 points: +20% (rounded per province)";
    EXPECT_LT(stable.tax, l.tax * 121 / 100);
}

// P0.3: the collection of the taxes and the upkeep of the development above the base, each
// counted once in the balance; a one-province state still closes its month in surplus.
TEST(EconomyBalance, CollectionAndUpkeepAreCountedOnce) {
    const auto r = rules();
    ASSERT_GT(r.tax_collection_permille, 0);
    ASSERT_GT(r.upkeep_per_development_above_base_monthly, 0);
    auto s = tiny();
    sim::install_economy(s, r, nullptr);
    auto& st = s.state();
    const sim::Ledger l = sim::forecast(st, r, "AAA");
    EXPECT_EQ(l.collection, l.tax * r.tax_collection_permille / 1000) << "a share of the taxes raised";
    // AAA: 5 + 3 + 3, the base is 3: two points above it (the capital's).
    EXPECT_EQ(l.upkeep, 2 * r.upkeep_per_development_above_base_monthly);
    EXPECT_EQ(l.expenses(), l.court + l.administration + l.interest + l.military + l.reinforcement + l.collection + l.upkeep);
    const sim::Ledger b = sim::forecast(st, r, "BBB");
    EXPECT_EQ(b.upkeep, 0) << "at the base nothing to keep up";
    EXPECT_GT(b.balance(), 0) << "a one-province state still saves";
    // The month closes with exactly that balance (no item paid twice).
    const sim::Money before = st.countries.at("AAA").treasury;
    months(s, 1);
    const sim::Ledger& closed = st.countries.at("AAA").last_month;
    EXPECT_EQ(closed.collection, l.collection);
    EXPECT_EQ(closed.upkeep, l.upkeep);
    EXPECT_EQ(st.countries.at("AAA").treasury - before, closed.balance());
    // Saved and loaded (a saved game needs a real scenario): the two items stay; a format 15
    // save reads them as 0.
    auto c = world_1444();
    ASSERT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    sim::Simulation w(std::move(*c), setup);
    sim::install_core_rules(w);
    sim::install_economy(w, r, nullptr);
    months(w, 1);
    const sim::Ledger ven = w.state().countries.at("VEN").last_month;
    ASSERT_GT(ven.collection, 0);
    ASSERT_GT(ven.upkeep, 0);
    const auto dir = test::temp_dir("collection_upkeep");
    std::string error;
    ASSERT_TRUE(sim::write_save(w, {}, dir / "a.json", error)) << error;
    std::vector<std::string> warnings;
    {
        std::ifstream in(dir / "a.json");
        nlohmann::json root = nlohmann::json::parse(in);
        EXPECT_EQ(root["meta"]["format"].get<int>(), sim::kSaveFormat);
        root["meta"]["format"] = 15;
        for (auto& [tag, country] : root["state"]["economy"]["countries"].items()) {
            auto& lm = country["last_month"];
            while (lm.size() > 7) lm.erase(lm.size() - 1);  // format 15 had seven items
        }
        std::ofstream(dir / "old.json") << root.dump();
    }
    auto back = sim::load_save(dir / "a.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    EXPECT_EQ(back->state().countries.at("VEN").last_month.collection, ven.collection);
    EXPECT_EQ(back->state().countries.at("VEN").last_month.upkeep, ven.upkeep);
    EXPECT_EQ(back->checksum(), w.checksum());
    auto old = sim::load_save(dir / "old.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(old.has_value()) << error;
    EXPECT_EQ(old->state().countries.at("VEN").last_month.collection, 0);
    EXPECT_EQ(old->state().countries.at("VEN").last_month.upkeep, 0);
    EXPECT_EQ(old->state().countries.at("VEN").last_month.tax, ven.tax);
}

TEST(EconomyBalance, InvestmentCostIsWhatThePointBringsBack) {
    const auto r = rules();
    auto s = tiny("AAA");
    sim::install_economy(s, r, nullptr);
    auto& st = s.state();
    // a2 at the base development: cost = monthly gain x 144 months.
    const sim::Money gain = sim::development_gain(st, r, "a2");
    // P0.3: the point also pays the collection of its taxes and, being above the base, its upkeep.
    EXPECT_EQ(gain, 1000 / 12 + 500 / 12 - 20 - (1000 / 12) * r.tax_collection_permille / 1000 - r.upkeep_per_development_above_base_monthly)
        << "tax + production of one point, minus its court, collection and upkeep";
    const sim::Money cost = sim::investment_cost(st, r, "a2");
    EXPECT_EQ(cost, gain * 144);
    // Every point above the base adds half of the base payback: diminishing returns.
    // (The gain of the next point is computed at that development, with the accounts' rounding.)
    st.provinces["a2"].development = 4;
    EXPECT_EQ(sim::investment_cost(st, r, "a2"), sim::development_gain(st, r, "a2") * 144 * 1500 / 1000);
    st.provinces["a2"].development = 10;
    const sim::Money high = sim::investment_cost(st, r, "a2");
    EXPECT_EQ(high, sim::development_gain(st, r, "a2") * 144 * 4500 / 1000);
    EXPECT_GT(high / sim::development_gain(st, r, "a2"), 12 * 50) << "a point at development 10 pays back only after more than 50 years";
    // The price does not move with the owner's tax policy; the return does.
    ASSERT_TRUE(sim::set_tax_level(st, r, "AAA", 2).ok);
    EXPECT_EQ(sim::investment_cost(st, r, "a2"), high);
    EXPECT_GT(sim::development_gain(st, r, "a2"), gain);
    // A coastal point produces more and costs proportionally more.
    st.provinces["a3"].coastal = true;
    st.provinces["a2"].development = 3;
    EXPECT_GT(sim::investment_cost(st, r, "a3"), sim::investment_cost(st, r, "a2"));
}

TEST(EconomyBalance, InvestmentPaysBackAndRepeatedBuyingIsNotFree) {
    const auto r = rules();
    auto s = tiny("AAA");
    sim::install_economy(s, r, nullptr);
    auto& st = s.state();
    st.countries["AAA"].treasury = 100 * sim::kDucat;
    const sim::Money income = sim::forecast(st, r, "AAA").balance();
    sim::Money spent = 0;
    int bought = 0;
    while (sim::can_invest(st, r, "AAA", "a2").ok) {
        const sim::Money before = st.countries["AAA"].treasury;
        ASSERT_TRUE(sim::invest_in_province(st, r, "AAA", "a2").ok);
        spent += before - st.countries["AAA"].treasury;
        ++bought;
    }
    EXPECT_GT(bought, 0);
    EXPECT_EQ(st.countries["AAA"].treasury, 100 * sim::kDucat - spent) << "every point was paid for";
    EXPECT_LT(bought, 6) << "100 ducats buy only a few points: each one costs more than the last";
    const sim::Money gained = sim::forecast(st, r, "AAA").balance() - income;
    EXPECT_GT(gained, 0);
    EXPECT_GT(spent / gained, 12 * 12) << "the bundle pays back more slowly than its first point";
}

TEST(EconomyBalance, HighTaxesAreAGainThatTurnsIntoALoss) {
    const auto r = rules();
    auto treasury_after = [&](int level, int n) {
        auto s = tiny("AAA");
        sim::install_economy(s, r, nullptr);
        if (level != 1) EXPECT_TRUE(sim::set_tax_level(s.state(), r, "AAA", level).ok);
        months(s, n);
        return s.state().countries.at("AAA").treasury;
    };
    EXPECT_GT(treasury_after(2, 12), treasury_after(1, 12)) << "high taxes pay at first";
    EXPECT_LT(treasury_after(2, 240), treasury_after(1, 240)) << "and lose once stability has fallen";
    EXPECT_LT(treasury_after(0, 12), treasury_after(1, 12)) << "low taxes cost at first";
    EXPECT_GT(treasury_after(0, 240), treasury_after(1, 240)) << "and pay once stability has risen";
}

TEST(EconomyBalance, LoansAreProportionalAndInterestIsChargedOnce) {
    const auto r = rules();
    auto s = tiny("BBB");
    sim::install_economy(s, r, nullptr);
    auto& st = s.state();
    const sim::Money income = sim::forecast(st, r, "BBB").income();
    EXPECT_EQ(sim::loan_size(st, r, "BBB"), income * 12) << "a one-province state borrows a year of its income, not a fixed sum";
    ASSERT_TRUE(sim::take_loan(st, r, "BBB").ok);
    const sim::Money debt = st.countries["BBB"].debt();
    const sim::Ledger l = sim::forecast(st, r, "BBB");
    EXPECT_EQ(l.interest, sim::monthly_interest(r, debt));
    const sim::Money before = st.countries["BBB"].treasury;
    months(s, 1);
    EXPECT_EQ(s.state().countries.at("BBB").treasury, before + l.balance()) << "the interest leaves the treasury once a month";
    // Repaying needs the whole principal, and the refusal says what is missing.
    s.state().countries["BBB"].treasury = 0;
    const auto refused = sim::can_repay_loan(s.state(), "BBB");
    EXPECT_FALSE(refused.ok);
    EXPECT_NE(refused.reason.find(sim::format_money(debt)), std::string::npos);
    EXPECT_NE(refused.reason.find("il tesoro ne ha 0,0"), std::string::npos);
    s.state().countries["BBB"].treasury = debt;
    ASSERT_TRUE(sim::repay_loan(s.state(), "BBB").ok);
    EXPECT_EQ(s.state().countries.at("BBB").treasury, 0);
    EXPECT_EQ(sim::forecast(s.state(), r, "BBB").interest, 0);
}

TEST(EconomyBalance, BankruptcyWritesOffOnceAndSuspendsCredit) {
    const auto r = rules();
    auto s = tiny("AAA");
    sim::install_economy(s, r, nullptr);
    auto& st = s.state();
    // A state that cannot pay its administration: no income, no credit left.
    for (const char* id : {"a1", "a2", "a3"}) st.provinces[id].development = 0;
    st.countries["AAA"].treasury = 0;
    for (int i = 0; i < r.max_loans; ++i) ASSERT_TRUE(sim::take_loan(st, r, "AAA").ok);
    st.countries["AAA"].treasury = 0;
    months(s, 1);
    const auto& c = s.state().countries.at("AAA");
    ASSERT_EQ(c.bankruptcies, 1);
    EXPECT_TRUE(c.loans.empty()) << "the debts are written off";
    EXPECT_EQ(c.treasury, 0) << "and that month's arrears, once";
    EXPECT_FALSE(c.credit_open(s.state().today));
    const auto refused = sim::can_take_loan(s.state(), r, "AAA");
    EXPECT_FALSE(refused.ok);
    EXPECT_NE(refused.reason.find("bancarotta"), std::string::npos);
    // The deficit goes on: it stays in the treasury as arrears, no second bankruptcy, no free money.
    const sim::Money deficit = sim::forecast(s.state(), r, "AAA").balance();
    ASSERT_LT(deficit, 0);
    months(s, 12);
    EXPECT_EQ(s.state().countries.at("AAA").bankruptcies, 1);
    EXPECT_EQ(s.state().countries.at("AAA").treasury, deficit * 12) << "every month of arrears is kept";
    EXPECT_TRUE(s.state().countries.at("AAA").loans.empty());
    EXPECT_EQ(s.state().countries.at("AAA").stability, r.bankruptcy_stability);
    // On the day the ban ends a banker lends again (a forced loan against the arrears).
    // Bankruptcy closed February 1444; 1 + 12 months have passed.
    months(s, r.credit_ban_months - 12);
    EXPECT_TRUE(s.state().countries.at("AAA").credit_open(s.state().today));
    EXPECT_FALSE(s.state().countries.at("AAA").loans.empty());
}

TEST(EconomyBalance, EconomicNoticesTellThePlayerWhatHappened) {
    const auto r = rules();
    auto s = tiny("AAA");
    sim::install_economy(s, r, nullptr);
    auto& st = s.state();
    for (const char* id : {"a1", "a2", "a3"}) st.provinces[id].development = 0;
    for (int i = 0; i < r.max_loans; ++i) ASSERT_TRUE(sim::take_loan(st, r, "AAA").ok);
    st.countries["AAA"].treasury = 0;
    const std::size_t mark = st.log.size();
    months(s, 1);
    const auto told = sim::notices(s.state(), mark);
    const auto bankruptcy = std::find_if(told.begin(), told.end(), [](const sim::Notice& n) { return n.kind == "bankruptcy"; });
    ASSERT_NE(bankruptcy, told.end());
    EXPECT_TRUE(bankruptcy->warning);
    EXPECT_NE(bankruptcy->text.find("nessun prestito fino al"), std::string::npos) << "the consequence is told, with its date";
    EXPECT_TRUE(std::any_of(told.begin(), told.end(), [](const sim::Notice& n) { return n.kind == "deficit" && n.warning; }));
}

TEST(EconomyBalance, AiInvestsOnlyWithoutDebtAndWithinItsHorizon) {
    const auto r = rules();
    auto run = [&](auto prepare) {
        auto s = tiny("AAA");
        sim::install_economy(s, r, nullptr);
        sim::install_economic_ai(s, r);
        prepare(s.state());
        const int before = sim::total_development(s.state(), "BBB");
        months(s, 12);
        return sim::total_development(s.state(), "BBB") - before;
    };
    EXPECT_GT(run([](sim::GameState& st) { st.countries["BBB"].treasury = 500 * sim::kDucat; }), 0) << "a rich state with no debt invests";
    EXPECT_EQ(run([&](sim::GameState& st) {
                  st.countries["BBB"].treasury = 500 * sim::kDucat;
                  st.countries["BBB"].loans = {100000 * sim::kDucat};  // more than it can repay
              }),
              0)
        << "no investment while in debt";
    EXPECT_EQ(run([](sim::GameState& st) {
                  st.countries["BBB"].treasury = 5000 * sim::kDucat;
                  st.provinces["b1"].development = 8;  // pays back in more than 20 years
              }),
              0)
        << "no point that pays back beyond the AI's horizon";
}

TEST(EconomyBalance, SavedGameKeepsDebtAndSuspendedCredit) {
    const auto r = rules();
    auto c = world_1444();
    ASSERT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    sim::Simulation s(std::move(*c), setup);
    sim::install_core_rules(s);
    sim::install_economy(s, r, nullptr);
    ASSERT_TRUE(sim::take_loan(s.state(), r, "VEN").ok);
    ASSERT_TRUE(sim::take_loan(s.state(), r, "VEN").ok);
    s.state().countries["MIL"].credit_until = s.state().today + 400;
    s.state().countries["MIL"].bankruptcies = 1;
    months(s, 3);
    const auto dir = test::temp_dir("economy_balance_save");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "debt.json", error)) << error;
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "debt.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    EXPECT_EQ(back->state().countries.at("VEN").loans, s.state().countries.at("VEN").loans);
    EXPECT_EQ(back->state().countries.at("MIL").credit_until, s.state().countries.at("MIL").credit_until);
    EXPECT_EQ(back->checksum(), s.checksum());
    sim::install_core_rules(*back);
    sim::install_economy(*back, r, nullptr);
    months(s, 24);
    months(*back, 24);
    EXPECT_EQ(back->checksum(), s.checksum()) << "interest and the end of the ban run the same after loading";
}

TEST(EconomyBalance, SixtyMonthsOfARepresentativeSampleOf1444States) {
    const auto r = rules();
    auto c = world_1444();
    ASSERT_TRUE(c.has_value());
    std::string map_error;
    const auto map = world::read_world_map(test::source_dir() / "data/geo/build/world.aegeo", map_error);  // coasts, when imported
    const sim::EconomyStudy study = sim::run_economy_study(*c, "world_1444", r, map ? &*map : nullptr);
    EXPECT_EQ(study.months, 60);
    EXPECT_EQ(study.end_date, "1449-01-01");
    EXPECT_GT(study.states, 250);
    EXPECT_EQ(study.anomalies, 0) << "the accounting identity holds every month for every state";
    // The sample covers rich, middle and small states, plus the reference.
    ASSERT_GE(study.sample.size(), 10u);
    auto has_role = [&](const std::string& role) {
        return std::any_of(study.sample.begin(), study.sample.end(), [&](const sim::StateStudy& s) {
            return std::find(s.roles.begin(), s.roles.end(), role) != s.roles.end();
        });
    };
    EXPECT_TRUE(has_role("entrate più alte"));
    EXPECT_TRUE(has_role("dimensione intermedia"));
    EXPECT_TRUE(has_role("piccolo Stato"));
    for (const sim::StateStudy& s : study.sample) {
        ASSERT_EQ(s.treasury_at.size(), 3u) << s.tag;
        EXPECT_GE(s.treasury_at.at(60), 0) << s.tag;
        EXPECT_GE(s.development_end, s.development_start) << s.tag;
        EXPECT_GT(s.first_month.balance(), 0) << s.tag << ": no state starts in deficit";
    }
    // Balancing criteria (docs/economy.md).
    EXPECT_GE(study.median_payback_months, 120.0);
    EXPECT_LE(study.median_payback_months, 240.0);
    EXPECT_LE(study.median_months_to_afford, 24.0);
    EXPECT_LE(study.development_end * 100, study.development_start * 115) << "development grows, but not without limit";
    EXPECT_GT(study.investments, 0);
    EXPECT_EQ(study.states_bankrupt, 0) << "no bankruptcy from the rules alone in five years of peace";
    // Same campaign, same result.
    EXPECT_EQ(sim::run_economy_study(*c, "world_1444", r, map ? &*map : nullptr).checksum, study.checksum);
}
