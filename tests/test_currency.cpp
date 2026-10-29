// National currencies, Trade phase 1 (docs/currency.md): one currency per state
// with a stable id, treasuries in it, rates in millionths of a ducato di conto,
// no sum of two currencies, saturated integer arithmetic, saves and migration.

#include <gtest/gtest.h>

#include <chrono>
#include <fstream>
#include <limits>
#include <set>

#include <nlohmann/json.hpp>

#include "sim/ai.hpp"
#include "sim/currency.hpp"
#include "sim/economy.hpp"
#include "sim/save.hpp"
#include "test_support.hpp"

using namespace aeternum;

namespace {

sim::EconomyRules economy_rules() {
    geo::IssueLog log;
    auto r = sim::load_economy_rules(test::source_dir() / "data/rules/economy.json", log);
    EXPECT_TRUE(r.has_value());
    return r ? *r : sim::EconomyRules{};
}

sim::CurrencyRules currency_rules() {
    geo::IssueLog log;
    auto r = sim::load_currency_rules(test::source_dir() / "data/rules/currencies.json", log);
    EXPECT_TRUE(r.has_value());
    return r ? *r : sim::CurrencyRules{};
}

// The systems of a campaign, for a new game and a loaded one, in the game's order.
void install(sim::Simulation& s, bool currencies, bool ai) {
    sim::install_core_rules(s);
    const auto er = economy_rules();
    sim::install_economy(s, er, nullptr);
    if (currencies) sim::install_currencies(s, currency_rules());
    if (ai) sim::install_economic_ai(s, er);
}

sim::Simulation game_1444(bool currencies = true, bool ai = true) {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    sim::Simulation s(std::move(*c), setup);
    sim::schedule_documented_events(s);
    install(s, currencies, ai);
    return s;
}

// Two states with the same name and no historical currency.
sim::Simulation twins(bool currencies) {
    world::Campaign c;
    c.start_date = "1444-01-01";
    world::Nation a;
    a.tag = "AAA";
    a.name = "Alfa";
    world::Nation b;
    b.tag = "BBB";
    b.name = "Alfa";
    c.nations = {a, b};
    for (const char* id : {"a1", "a2", "a3"}) c.provinces[id].owner = "AAA";
    c.provinces["b1"].owner = "BBB";
    sim::Setup setup;
    setup.scenario = "test";
    sim::Simulation s(std::move(c), setup);
    sim::install_economy(s, economy_rules(), nullptr);
    if (currencies) sim::install_currencies(s, currency_rules());
    return s;
}

}  // namespace

TEST(Currency, RulesComeFromTheDataFileWithSources) {
    const auto r = currency_rules();
    EXPECT_EQ(r.reference_gold_mg, 3526);
    ASSERT_NE(r.entry("VEN"), nullptr);
    for (const auto& e : r.catalog) {
        EXPECT_FALSE(e.sources.empty()) << e.tag;
        if (e.valuation == "metal") EXPECT_EQ(e.metal, "gold") << e.tag << ": only documented gold sets a rate from the metal";
    }
    geo::IssueLog log;
    EXPECT_FALSE(sim::load_currency_rules(test::source_dir() / "data/rules/none.json", log).has_value());
    EXPECT_TRUE(log.has_errors());
}

// 1. Every state has a valid currency, the same after building again.
TEST(Currency, EveryNationHasAValidPersistentCurrency) {
    const auto s = game_1444();
    const sim::GameState& st = s.state();
    ASSERT_EQ(st.currencies.size(), st.campaign.nations.size());
    for (const world::Nation& n : st.campaign.nations) {
        const sim::Currency* c = sim::currency_of(st, n.tag);
        ASSERT_NE(c, nullptr) << n.tag;
        EXPECT_EQ(c->issuer, n.tag);
        EXPECT_EQ(c->id, "cur_" + n.tag);
        EXPECT_FALSE(c->name.empty());
        EXPECT_FALSE(c->symbol.empty());
        EXPECT_GT(c->rate_micro, 0);
        EXPECT_TRUE(c->status == "documented" || c->status == "named" || c->status == "fallback") << c->status;
        if (c->status == "fallback") {
            EXPECT_NE(c->name.find(n.name), std::string::npos) << "a fallback says whose money of account it is";
            EXPECT_TRUE(c->sources.empty()) << "a fallback is never given a source";
        } else {
            EXPECT_FALSE(c->sources.empty()) << n.tag;
        }
    }
    EXPECT_EQ(sim::currency_of(st, "VEN")->status, "documented");
    EXPECT_EQ(sim::currency_of(st, "VEN")->rate_micro, sim::kRateOne) << "the ducat is the money of account";
    EXPECT_EQ(sim::currency_of(st, "FRA")->status, "named");
    // Built again from the same campaign: the same identities.
    const auto again = game_1444();
    for (const auto& [id, c] : st.currencies) {
        ASSERT_TRUE(again.state().currencies.count(id)) << id;
        EXPECT_EQ(again.state().currencies.at(id).issuer, c.issuer);
        EXPECT_EQ(again.state().currencies.at(id).rate_micro, c.rate_micro);
    }
}

// 2. Ids are unique, also for states with the same name.
TEST(Currency, IdsAreUniqueEvenForStatesWithTheSameName) {
    const auto s = game_1444();
    std::set<std::string> ids;
    for (const auto& [tag, c] : s.state().countries) EXPECT_TRUE(ids.insert(c.currency).second) << tag << " " << c.currency;
    const auto t = twins(true);
    const std::string a = t.state().countries.at("AAA").currency, b = t.state().countries.at("BBB").currency;
    EXPECT_NE(a, b);
    EXPECT_EQ(t.state().currencies.at(a).name, t.state().currencies.at(b).name) << "same name, different identity";
}

// 3. Different states, different exchange values: from the metal, then from credibility.
TEST(Currency, DifferentStatesHaveDifferentExchangeValues) {
    auto s = game_1444();
    sim::GameState& st = s.state();
    const sim::Currency& fir = *sim::currency_of(st, "FIR");
    EXPECT_EQ(fir.rate_micro, sim::muldiv(3499, sim::kRateOne, 3526)) << "the florin's fine gold against the ducat's";
    EXPECT_NE(fir.rate_micro, sim::currency_of(st, "VEN")->rate_micro);
    EXPECT_NE(sim::currency_of(st, "UNG")->rate_micro, fir.rate_micro);
    // An issuer in debt, without credit and in arrears loses value; a stable one does not.
    const auto r = currency_rules();
    sim::CountryEconomy& fra = st.countries.at("FRA");
    const std::int64_t before = sim::currency_of(st, "FRA")->rate_micro;
    fra.loans = {fra.last_month.income() * 100};
    fra.credit_until = st.today + 3650;
    fra.treasury = -1;
    st.countries.at("ING").stability = 3000;
    for (int i = 0; i < 4; ++i) sim::update_currencies(st, r);
    EXPECT_LT(sim::currency_of(st, "FRA")->rate_micro, before);
    EXPECT_GT(sim::currency_of(st, "ING")->rate_micro, before);
    EXPECT_GE(sim::currency_of(st, "FRA")->credibility, 0);
}

// 4. Conversions go the right way: 1 unit of A = rate(A) / rate(B) units of B.
TEST(Currency, ConversionsGoTheRightWay) {
    const auto s = game_1444();
    const sim::GameState& st = s.state();
    const std::string fir = st.countries.at("FIR").currency, ven = st.countries.at("VEN").currency;
    const std::int64_t rate = st.currencies.at(fir).rate_micro;
    ASSERT_LT(rate, sim::kRateOne) << "a florin is worth a little less than a ducat";
    const auto in_ducats = sim::convert(st, {100 * sim::kDucat, fir}, ven);
    ASSERT_TRUE(in_ducats);
    EXPECT_EQ(in_ducats->currency, ven);
    EXPECT_EQ(in_ducats->value, sim::muldiv(100 * sim::kDucat, rate, sim::kRateOne));
    EXPECT_LT(in_ducats->value, 100 * sim::kDucat);
    const auto back = sim::convert(st, *in_ducats, fir);
    ASSERT_TRUE(back);
    EXPECT_NEAR(static_cast<double>(back->value), 100.0 * sim::kDucat, 2.0);
    EXPECT_EQ(*sim::exchange_micro(st, fir, ven), rate);
    EXPECT_GT(*sim::exchange_micro(st, ven, fir), sim::kRateOne);
    // A cost in ducati di conto costs more florins.
    EXPECT_GT(sim::to_national(st, "FIR", 1000 * sim::kDucat), 1000 * sim::kDucat);
    EXPECT_EQ(sim::to_account(st, "FIR", sim::to_national(st, "FIR", 1000 * sim::kDucat)), 1000 * sim::kDucat);
    EXPECT_EQ(sim::format_amount(st, {1500, fir}), sim::format_money(1500) + " fior.");
    EXPECT_EQ(sim::format_amount(st, {1500, ""}), sim::format_money(1500) + " d.c.");
}

// 5. Two currencies never add up by mistake.
TEST(Currency, SumsInDifferentCurrenciesCannotBeMixed) {
    const auto s = game_1444();
    const sim::GameState& st = s.state();
    const std::string fir = st.countries.at("FIR").currency, ven = st.countries.at("VEN").currency;
    EXPECT_FALSE(sim::add({1000, fir}, {1000, ven}).has_value());
    EXPECT_FALSE(sim::add({1000, fir}, {1000, ""}).has_value()) << "nor a currency with the money of account";
    const auto same = sim::add({1000, fir}, {500, fir});
    ASSERT_TRUE(same);
    EXPECT_EQ(same->value, 1500);
    const auto converted = sim::convert(st, {1000, ven}, fir);
    ASSERT_TRUE(converted);
    EXPECT_TRUE(sim::add({1000, fir}, *converted).has_value()) << "after a conversion they can";
    EXPECT_FALSE(sim::convert(st, {1000, "cur_NONE"}, fir).has_value());
    EXPECT_FALSE(sim::exchange_micro(st, fir, "cur_NONE").has_value());
}

// 6. Extreme values saturate, never overflow, never give a zero or negative rate.
TEST(Currency, EdgeCasesDoNotOverflow) {
    constexpr sim::Money max = std::numeric_limits<sim::Money>::max(), min = std::numeric_limits<sim::Money>::min();
    EXPECT_EQ(sim::muldiv(max, 2 * sim::kRateOne, sim::kRateOne), max);
    EXPECT_EQ(sim::muldiv(min, 2 * sim::kRateOne, sim::kRateOne), min);
    EXPECT_EQ(sim::muldiv(max, sim::kRateOne, sim::kRateOne), max);
    EXPECT_EQ(sim::muldiv(min, sim::kRateOne, sim::kRateOne), min);
    EXPECT_EQ(sim::muldiv(5, 3, 0), max);
    EXPECT_EQ(sim::muldiv(-5, 3, 0), min);
    EXPECT_EQ(sim::muldiv(1500, 1, 1000), 2) << "halves away from zero";
    EXPECT_EQ(sim::muldiv(-1500, 1, 1000), -2);
    EXPECT_EQ(sim::muldiv(1499, 1, 1000), 1);
    EXPECT_EQ(sim::muldiv(0, sim::kRateOne, 7), 0);
    EXPECT_EQ(sim::muldiv(max / 3, 3, 3), max / 3) << "exact for big amounts";
    EXPECT_FALSE(sim::add({max, "x"}, {1, "x"}).has_value());
    auto s = game_1444();
    sim::GameState& st = s.state();
    EXPECT_EQ(sim::to_national(st, "FIR", max), max);
    EXPECT_EQ(sim::to_national(st, "FIR", min), min) << "more florins than the range holds: saturated";
    EXPECT_EQ(sim::to_account(st, "FIR", min), sim::muldiv(min, sim::currency_of(st, "FIR")->rate_micro, sim::kRateOne));
    EXPECT_LT(sim::to_account(st, "FIR", min), 0);
    // Credibility at zero and absurd debts: the rate stays positive and finite.
    auto r = currency_rules();
    sim::CountryEconomy& fra = st.countries.at("FRA");
    fra.loans = {max / 4, max / 4};
    fra.last_month = {};
    fra.credit_until = st.today + 36500;
    fra.treasury = min / 2;
    fra.stability = -1'000'000;
    for (int i = 0; i < 50; ++i) sim::update_currencies(st, r);
    const sim::Currency& c = *sim::currency_of(st, "FRA");
    EXPECT_GE(c.credibility, 0);
    EXPECT_LE(c.credibility, 1000);
    EXPECT_GT(c.rate_micro, 0);
    EXPECT_LE(static_cast<int>(c.rates.size()), r.history) << "the history is bounded";
}

// 7. Rates are the same in two runs of the same campaign.
TEST(Currency, RatesAreDeterministic) {
    auto a = game_1444();
    auto b = game_1444();
    // The same shock in both: a heavy debt for France, a stable England.
    for (sim::Simulation* x : {&a, &b}) {
        sim::CountryEconomy& fra = x->state().countries.at("FRA");
        fra.loans = {sim::forecast(x->state(), economy_rules(), "FRA").income() * 24};
        x->state().countries.at("ING").stability = 2000;
    }
    a.advance(365 * 3);
    b.advance(365 * 3);
    EXPECT_EQ(a.checksum(), b.checksum());
    ASSERT_EQ(a.state().currencies.size(), b.state().currencies.size());
    int moved = 0;
    for (const auto& [id, c] : a.state().currencies) {
        const sim::Currency& d = b.state().currencies.at(id);
        EXPECT_EQ(c.rate_micro, d.rate_micro) << id;
        EXPECT_EQ(c.credibility, d.credibility) << id;
        EXPECT_EQ(c.rates, d.rates) << id;
        EXPECT_GE(c.rates.size(), 3u) << id;
        EXPECT_LE(c.rates.size(), 5u) << id << ": the start and the yearly updates, no daily rates";
        moved += c.rate_micro != c.intrinsic_micro ? 1 : 0;
    }
    EXPECT_GT(moved, 0) << "the economy moves some rates";
    EXPECT_LT(a.state().currencies.at("cur_FRA").rate_micro, sim::kRateOne) << "debt costs credibility";
}

// 8. Save and load keep the currencies; a format 9 save gets them, converted once.
TEST(Currency, SaveAndLoadKeepTheMonetaryData) {
    auto s = game_1444();
    s.advance(400);
    const auto dir = test::temp_dir("currency_save");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "c.json", error)) << error;
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "c.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    install(*back, true, true);  // as the game does: nothing is built or converted again
    EXPECT_EQ(back->checksum(), s.checksum());
    for (const auto& [id, c] : s.state().currencies) {
        const sim::Currency& d = back->state().currencies.at(id);
        EXPECT_EQ(d.issuer, c.issuer);
        EXPECT_EQ(d.name, c.name);
        EXPECT_EQ(d.status, c.status);
        EXPECT_EQ(d.sources, c.sources);
        EXPECT_EQ(d.fine_mg, c.fine_mg);
        EXPECT_EQ(d.rate_micro, c.rate_micro);
        EXPECT_EQ(d.credibility, c.credibility);
        EXPECT_EQ(d.rates, c.rates);
    }
    EXPECT_EQ(back->state().countries.at("FIR").treasury, s.state().countries.at("FIR").treasury);
    // The same after another year on both sides.
    s.advance(365);
    back->advance(365);
    EXPECT_EQ(back->checksum(), s.checksum()) << "no divergence after loading";

    // Migration: a campaign without currencies saved, its file turned into format 9.
    auto old = game_1444(false);
    old.advance(100);
    ASSERT_TRUE(sim::write_save(old, {}, dir / "old.json", error)) << error;
    nlohmann::json root;
    {
        std::ifstream in(dir / "old.json");
        root = nlohmann::json::parse(in);
    }
    root["meta"]["format"] = 9;
    root["state"]["economy"].erase("currencies");
    for (auto& [tag, c] : root["state"]["economy"]["countries"].items()) c.erase("currency");
    {
        std::ofstream out(dir / "old.json");
        out << root.dump();
    }
    auto migrated = sim::load_save(dir / "old.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(migrated.has_value()) << error;
    EXPECT_EQ(migrated->checksum(), old.checksum()) << "format 9 reads as it was";
    const sim::Money fir_account = migrated->state().countries.at("FIR").treasury;
    install(*migrated, true, true);
    const sim::GameState& m = migrated->state();
    EXPECT_EQ(m.currencies.size(), m.campaign.nations.size());
    EXPECT_EQ(m.countries.at("FIR").treasury, sim::muldiv(fir_account, sim::kRateOne, sim::currency_of(m, "FIR")->rate_micro));
    EXPECT_NEAR(static_cast<double>(sim::treasury_account(m, "FIR")), static_cast<double>(fir_account), 1.0) << "the same wealth";
}

// 9. The economy works as before: at par nothing changes, otherwise every cost is
// paid in the state's currency at its rate.
TEST(Currency, PreexistingEconomyStillWorks) {
    const auto r = economy_rules();
    auto plain = twins(false);
    auto with = twins(true);
    EXPECT_EQ(with.state().countries.at("AAA").treasury, plain.state().countries.at("AAA").treasury) << "a fallback is at par";
    plain.advance(300);  // before the first yearly update of the rates
    with.advance(300);
    for (const char* tag : {"AAA", "BBB"}) {
        EXPECT_EQ(with.state().countries.at(tag).treasury, plain.state().countries.at(tag).treasury) << tag;
        EXPECT_EQ(with.state().countries.at(tag).loans, plain.state().countries.at(tag).loans) << tag;
    }

    auto s = game_1444(true, false);  // no AI: only these actions touch the treasury
    sim::GameState& st = s.state();
    st.countries.at("FIR").treasury = 100'000 * sim::kDucat;
    std::string province;
    for (const auto& [id, p] : st.campaign.provinces)
        if (p.owner == "FIR" && (p.controller.empty() || p.controller == "FIR")) {
            province = id;
            break;
        }
    ASSERT_FALSE(province.empty());
    const sim::Money cost = sim::to_national(st, "FIR", sim::investment_cost(st, r, province));
    EXPECT_GT(cost, sim::investment_cost(st, r, province)) << "more florins than ducati di conto";
    ASSERT_TRUE(sim::invest_in_province(st, r, "FIR", province).ok);
    EXPECT_EQ(st.countries.at("FIR").treasury, 100'000 * sim::kDucat - cost);
    const sim::Money size = sim::loan_size(st, r, "FIR");
    const sim::Money t0 = st.countries.at("FIR").treasury;
    ASSERT_TRUE(sim::take_loan(st, r, "FIR").ok);
    EXPECT_EQ(st.countries.at("FIR").loans.back(), size);
    EXPECT_EQ(st.countries.at("FIR").treasury, t0 + size);
    ASSERT_TRUE(sim::repay_loan(st, "FIR").ok);
    EXPECT_EQ(st.countries.at("FIR").treasury, t0);
    // A month closes: the treasury moves by the balance in florins.
    const sim::Money before = st.countries.at("FIR").treasury;
    const std::size_t months = st.countries.at("FIR").history.size();
    while (st.countries.at("FIR").history.size() == months) s.advance(1);
    const sim::CountryEconomy& fir = st.countries.at("FIR");
    EXPECT_EQ(fir.treasury - before, sim::to_national(st, "FIR", fir.last_month.balance())) << "the ledger in ducati di conto, the treasury in florins";
    EXPECT_EQ(fir.history.back().treasury, fir.treasury);
    // A long campaign keeps its invariants.
    s.advance(365 * 10);
    for (const auto& [tag, c] : st.countries) {
        if (sim::provinces_held(st, tag) == 0) continue;
        EXPECT_GE(c.treasury, 0) << tag;
        EXPECT_GT(sim::currency_of(st, tag)->rate_micro, 0) << tag;
    }
}

// 10. The currencies add little to a campaign.
TEST(Currency, NoUnjustifiedPerformanceRegression) {
    auto s = game_1444();
    const auto r = currency_rules();
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 200; ++i) sim::update_currencies(s.state(), r);
    const double update_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 200.0;
    EXPECT_LT(update_ms, 5.0) << "a yearly update of every currency";
    // A year of campaign with and without currencies.
    auto plain = game_1444(false);
    auto with = game_1444(true);
    const auto a0 = std::chrono::steady_clock::now();
    plain.advance(365);
    const auto a1 = std::chrono::steady_clock::now();
    with.advance(365);
    const auto a2 = std::chrono::steady_clock::now();
    const double without_ms = std::chrono::duration<double, std::milli>(a1 - a0).count();
    const double with_ms = std::chrono::duration<double, std::milli>(a2 - a1).count();
    RecordProperty("year_without_ms", static_cast<int>(without_ms));
    RecordProperty("year_with_ms", static_cast<int>(with_ms));
    EXPECT_LT(with_ms, without_ms * 1.5 + 50.0) << without_ms << " ms without, " << with_ms << " ms with";
}
