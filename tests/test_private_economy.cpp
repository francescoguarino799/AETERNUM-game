// The states' private economies (P0.3.2, docs/audit/ECONOMY_REBALANCING_REPORT.md): the
// producers and consumers of a state's provinces as one account. Who pays and who is paid
// for goods, the market dues, what the state spends on its people, the starting capital paid
// by the treasury, purchases its people cannot pay, shortages, saves, and that no money is
// made or lost between the treasuries, the private economies and the merchants.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <map>

#include <nlohmann/json.hpp>

#include "sim/ai.hpp"
#include "sim/crises.hpp"
#include "sim/currency.hpp"
#include "sim/economy.hpp"
#include "sim/goods.hpp"
#include "sim/merchants.hpp"
#include "sim/money_report.hpp"
#include "sim/policy.hpp"
#include "sim/save.hpp"
#include "sim/trade.hpp"
#include "test_support.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;

namespace {

template <class T, class F>
T rules_of(const char* file, F load) {
    geo::IssueLog log;
    auto r = load(test::source_dir() / "data/rules" / file, log);
    EXPECT_TRUE(r.has_value()) << file;
    return r ? *r : T{};
}
sim::EconomyRules economy_rules() { return rules_of<sim::EconomyRules>("economy.json", sim::load_economy_rules); }
sim::CurrencyRules currency_rules() { return rules_of<sim::CurrencyRules>("currencies.json", sim::load_currency_rules); }
sim::GoodsRules goods_rules() { return rules_of<sim::GoodsRules>("goods.json", sim::load_goods_rules); }
sim::TradeRules trade_rules() { return rules_of<sim::TradeRules>("trade.json", sim::load_trade_rules); }
sim::MerchantRules merchant_rules() { return rules_of<sim::MerchantRules>("merchants.json", sim::load_merchant_rules); }
sim::PolicyRules policy_rules() { return rules_of<sim::PolicyRules>("trade_policy.json", sim::load_policy_rules); }
sim::CrisisRules crisis_rules() { return rules_of<sim::CrisisRules>("crises.json", sim::load_crisis_rules); }

const world::WorldMap& world_map() {
    static const world::WorldMap map = [] {
        std::string error;
        auto m = world::read_world_map(test::source_dir() / "data/geo/build/world.aegeo", error);
        EXPECT_TRUE(m.has_value()) << error;
        return m ? std::move(*m) : world::WorldMap{};
    }();
    return map;
}

// Everything the economy has, as the game installs it, after the economy and the currencies.
void install_goods_and_after(sim::Simulation& s) {
    const auto gr = goods_rules();
    const auto tr = trade_rules();
    const auto mr = merchant_rules();
    const auto pr = policy_rules();
    sim::install_goods(s, gr, &world_map(), &tr, &mr, &pr);
    sim::install_merchants(s, mr, gr, tr);
    sim::install_policy(s, pr, gr);
    sim::install_crises(s, crisis_rules(), gr);
    sim::install_economic_ai(s, economy_rules());
}

sim::Simulation world_before_goods() {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    sim::Simulation s(std::move(*c), setup);
    sim::install_core_rules(s);
    sim::install_economy(s, economy_rules(), &world_map());
    sim::install_currencies(s, currency_rules());
    return s;
}

sim::Simulation world_1444() {
    auto s = world_before_goods();
    install_goods_and_after(s);
    return s;
}

void month(sim::Simulation& s) {
    const auto m = s.state().months_run;
    while (s.state().months_run == m) s.advance(1);
}

sim::Money cause(const std::map<std::string, sim::Money>& m, const std::string& k) {
    const auto it = m.find(k);
    return it == m.end() ? 0 : it->second;
}

}  // namespace

// The starting capital comes from the treasury, no money is made, it follows what the people
// would buy (not the same sum for every state) and never takes more than half a treasury.
TEST(PrivateEconomy, StartIsPaidByTheTreasuryWithoutMakingMoney) {
    auto s = world_before_goods();
    const auto gr = goods_rules();
    ASSERT_TRUE(gr.private_economy.enabled);
    std::map<std::string, sim::Money> before;
    for (const auto& [tag, c] : s.state().countries) before[tag] = c.treasury;
    install_goods_and_after(s);
    const sim::GameState& st = s.state();
    ASSERT_TRUE(st.private_economy);
    std::set<sim::Money> amounts;
    int funded = 0;
    for (const auto& [tag, c] : st.countries) {
        EXPECT_EQ(c.treasury + c.private_money, before[tag]) << tag << ": moved, not made";
        EXPECT_EQ(c.private_money, c.private_start) << tag;
        EXPECT_GE(c.private_money, 0) << tag;
        EXPECT_LE(c.private_start, std::max<sim::Money>(0, before[tag]) * gr.private_economy.start_max_treasury_permille / 1000) << tag << ": at most half the treasury";
        if (c.private_start == 0) continue;
        ++funded;
        amounts.insert(c.private_start);
        // Below the cap the transfer is the months of expected purchases.
        const sim::Money want = sim::to_national(st, tag, sim::expected_purchases(st, gr, tag) * gr.private_economy.start_months_permille / 1000);
        EXPECT_EQ(c.private_start, std::min(want, before[tag] * gr.private_economy.start_max_treasury_permille / 1000)) << tag;
    }
    EXPECT_GT(funded, 200);
    EXPECT_GT(amounts.size(), 50u) << "sized on each state's demand, not one sum for all";
}

// Over one month of the world: the treasuries no longer buy or sell goods; the private economies
// do, and pay their state the market dues on what they sold; what the state pays its people is
// what they receive, to the thousandth.
TEST(PrivateEconomy, GoodsAreBoughtAndSoldByThePeopleAndTheStateGetsItsDues) {
    auto s = world_1444();
    s.state().trace_money = true;
    const auto gr = goods_rules();
    for (int m = 0; m < 3; ++m) month(s);
    const sim::GameState& st = s.state();
    int selling = 0;
    for (const auto& [tag, c] : st.countries) {
        const auto& t = c.trace.national;
        const auto& p = c.trace.private_national;
        EXPECT_EQ(cause(t, "goods_in_market") + cause(t, "goods_with_merchants") + cause(t, "goods_between_markets"), 0) << tag << ": not the treasury's goods";
        EXPECT_EQ(cause(t, "market_dues"), -cause(p, "market_dues")) << tag << ": the dues leave the people for the state";
        EXPECT_EQ(cause(t, "state_spending"), -cause(p, "state_spending")) << tag << ": what the state spends on its people they receive";
        EXPECT_GE(cause(t, "market_dues"), 0) << tag;
        EXPECT_GE(c.private_money, 0) << tag << ": never below zero";
        selling += cause(t, "market_dues") > 0 ? 1 : 0;
    }
    EXPECT_GT(selling, 50) << "the provinces sold and their states took their dues";
    // The dues are a tenth of what the people sold, inside a market and to the merchants: never more.
    const sim::CountryEconomy& kot = st.countries.at("KOT");
    const sim::Money sold = cause(kot.trace.private_national, "goods_with_merchants") + cause(kot.trace.private_national, "goods_in_market");
    if (sold > 0) EXPECT_LE(cause(kot.trace.national, "market_dues"), sold * gr.private_economy.market_dues_permille / 1000 + 12);
}

// The monthly spending on the people is the accounts' court, administration, collection,
// upkeep, soldiers' pay and replacements; the interest is not (it goes to the bankers).
TEST(PrivateEconomy, StateSpendingOnItsPeopleIsTheirIncome) {
    auto s = world_1444();
    sim::GameState& st = s.state();
    const auto er = economy_rules();
    month(s);
    st.trace_money = true;
    const sim::Money treasury = st.countries.at("VEN").treasury, people = st.countries.at("VEN").private_money;
    month(s);
    const sim::CountryEconomy& c = st.countries.at("VEN");
    const sim::Ledger& l = c.last_month;
    const sim::Money paid = sim::to_national(st, "VEN", l.court + l.administration + l.collection + l.upkeep + l.military + l.reinforcement);
    EXPECT_EQ(cause(c.trace.private_national, "state_spending"), paid);
    EXPECT_EQ(cause(c.trace.national, "interest"), -sim::to_national(st, "VEN", l.interest)) << "the interest leaves the model";
    // P0.3.3: the production income comes from outside; the taxes from the people, as far as they can.
    EXPECT_EQ(cause(c.trace.national, "production"), sim::to_national(st, "VEN", l.production));
    const sim::Money due = sim::to_national(st, "VEN", l.tax);
    EXPECT_EQ(cause(c.trace.national, "taxes"), -cause(c.trace.private_national, "taxes"));
    EXPECT_LE(cause(c.trace.national, "taxes"), due);
    EXPECT_EQ(cause(c.trace.national, "taxes") + c.trace.uncollected_national, due) << "due = collected + uncollected";
    EXPECT_EQ(c.tax_pending, 0) << "nothing left pending between days";
    // Every change of both accounts has its cause.
    sim::Money t = 0, p = 0;
    for (const auto& [k, v] : c.trace.national) t += v;
    for (const auto& [k, v] : c.trace.private_national) p += v;
    EXPECT_EQ(c.treasury - treasury, t);
    EXPECT_EQ(c.private_money - people, p);
    // An investment pays the builders: the state's money goes to its people, nothing is lost.
    const sim::Money before = c.treasury + c.private_money;
    std::string province;
    for (const auto& [id, ps] : st.campaign.provinces)
        if (ps.owner == "VEN" && sim::can_invest(st, er, "VEN", id).ok) province = id;
    if (!province.empty()) {
        ASSERT_TRUE(sim::invest_in_province(st, er, "VEN", province).ok);
        EXPECT_EQ(st.countries.at("VEN").treasury + st.countries.at("VEN").private_money, before);
    }
}

// Merchants keep their margin; the exporters' people are paid the price and the carriage, the
// importers' people pay the landed price, the states get the duties: nothing made, nothing lost.
TEST(PrivateEconomy, MerchantsKeepTheirMarginAndNothingIsLost) {
    auto s = world_1444();
    for (int m = 0; m < 2; ++m) month(s);
    sim::MoneyReport report(s.state(), {1, {}});
    for (int d = 0; d < 400; ++d) {
        s.advance(1);
        report.observe(s.state());
    }
    report.finish(s.state());
    ASSERT_TRUE(report.reconciled());
    sim::Money goods = 0, actors = 0, customs = 0, contracts = 0, carriage = 0, months = 0;
    for (const sim::MoneyWorldRow& w : report.world()) {
        EXPECT_EQ(w.private_negative, 0);
        goods += cause(w.private_causes_dc, "goods_with_merchants");
        customs += cause(w.causes_dc, "customs");
        contracts += cause(w.causes_dc, "supply_contracts");  // the treasuries that ordered goods pay the actors
        actors += cause(w.merchant_causes_dc, "trade");
        carriage += w.merchant_transport_dc;
        // The actors' trade is their sales less their purchases, carriage and duties.
        EXPECT_LE(std::abs(cause(w.merchant_causes_dc, "trade") - (w.merchant_sold_dc - w.merchant_bought_dc - w.merchant_transport_dc - w.merchant_duties_dc)), 400);
        ++months;
    }
    EXPECT_GT(carriage, 0);
    // What the people paid net to the merchants, with what the treasuries paid for their contracts,
    // is what the merchants gained plus the duties: a thousandth of rounding per conversion, a few
    // hundred conversions a month.
    EXPECT_LE(std::abs(goods + contracts + actors + customs), 300 * months)
        << "people " << goods << ", contracts " << contracts << ", merchants " << actors << ", customs " << customs;
}

// A private economy without money buys nothing: its province goes short of grain, no money and no
// grain appear, the treasury is not drawn on, and the refusal is recorded. With money it buys, the
// seller's people are paid and their state takes the dues. (No monthly accounts here, so nothing
// else puts money into the private accounts.)
TEST(PrivateEconomy, NoMoneyNoPurchasesAndTheShortageIsTheProvinces) {
    const auto gr = goods_rules();
    world::Campaign c;
    c.start_date = "1444-01-01";
    for (const char* tag : {"AAA", "BBB"}) {
        world::Nation n;
        n.tag = tag;
        n.name = tag;
        c.nations.push_back(n);
    }
    c.provinces["a1"].owner = "AAA";
    c.provinces["b1"].owner = "BBB";
    sim::Setup setup;
    setup.scenario = "test";
    sim::Simulation s(std::move(c), setup);
    sim::GameState& st = s.state();
    for (const char* tag : {"AAA", "BBB"}) st.countries[tag].treasury = 1000 * sim::kDucat;
    for (const char* id : {"a1", "b1"}) st.provinces[id].development = 10;
    sim::build_markets(st, gr, {{"a1", "b1"}});
    // a1 grows grain at the equator; b1, beyond 62 degrees, grows none.
    st.province_goods["a1"].located = st.province_goods["b1"].located = true;
    st.province_goods["b1"].lat_milli = 70'000;
    st.province_goods["a1"].goods["grain"].stock = 200 * sim::kUnit;
    sim::install_goods(s, gr, nullptr);
    ASSERT_TRUE(st.private_economy);
    for (const char* tag : {"AAA", "BBB"}) {  // their people have nothing (AAA's cannot buy b1's wood either)
        st.countries.at(tag).treasury += st.countries.at(tag).private_money;
        st.countries.at(tag).private_money = 0;
    }
    st.trace_money = true;
    const sim::Money money = [&] {
        sim::Money m = 0;
        for (const auto& [tag, e] : st.countries) m += e.treasury + e.private_money;
        return m;
    }();
    s.advance(31);
    const sim::GoodFlow& b1 = st.province_goods.at("b1").goods.at("grain");
    EXPECT_EQ(b1.bought, 0) << "nothing bought with nothing";
    EXPECT_GT(b1.unmet, 0);
    EXPECT_LT(st.provinces.at("b1").supply_permille, 1000) << "the shortage lowers the province's income";
    EXPECT_GT(st.countries.at("BBB").trace.refused_dc, 0) << "what its people could not pay is recorded";
    EXPECT_EQ(st.countries.at("BBB").private_money, 0);
    EXPECT_EQ(st.countries.at("BBB").treasury, 1000 * sim::kDucat) << "the treasury does not pay for its people";
    EXPECT_EQ(st.countries.at("AAA").treasury, 1000 * sim::kDucat) << "nothing sold, no dues";
    sim::Money after = 0;
    for (const auto& [tag, e] : st.countries) after += e.treasury + e.private_money;
    EXPECT_EQ(after, money) << "no money made or lost";
    // With money they buy: the seller's people are paid, its state takes a tenth as dues.
    st.countries.at("BBB").private_money = 100 * sim::kDucat;
    const sim::Money aaa_people = st.countries.at("AAA").private_money, aaa_treasury = st.countries.at("AAA").treasury;
    s.advance(31);
    EXPECT_GT(st.province_goods.at("b1").goods.at("grain").bought, 0);
    const sim::Money got = st.countries.at("AAA").private_money - aaa_people, dues = st.countries.at("AAA").treasury - aaa_treasury;
    EXPECT_GT(got, 0);
    EXPECT_GT(dues, 0);
    EXPECT_EQ(dues, (got + dues) * gr.private_economy.market_dues_permille / 1000) << "the dues are a tenth of the sale";
    EXPECT_EQ(st.countries.at("BBB").private_money + got + dues, 100 * sim::kDucat) << "the buyer paid exactly what the seller and its state received";
    EXPECT_GE(st.countries.at("BBB").private_money, 0);
}

// Saved and loaded: the accounts and the flag stay, the checksum and what follows are the same.
// A save from before the private economies gets them once, from its treasuries.
TEST(PrivateEconomy, SavesKeepThePrivateEconomiesAndOldSavesStartThemOnce) {
    auto s = world_1444();
    for (int m = 0; m < 3; ++m) month(s);
    const auto dir = test::temp_dir("private_economy_save");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "p.json", error)) << error;
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "p.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    EXPECT_TRUE(back->state().private_economy);
    for (const auto& [tag, c] : s.state().countries) {
        EXPECT_EQ(back->state().countries.at(tag).private_money, c.private_money) << tag;
        EXPECT_EQ(back->state().countries.at(tag).private_start, c.private_start) << tag;
    }
    EXPECT_EQ(back->checksum(), s.checksum());
    sim::install_core_rules(*back);
    sim::install_economy(*back, economy_rules(), &world_map());
    sim::install_currencies(*back, currency_rules());
    install_goods_and_after(*back);
    for (const auto& [tag, c] : s.state().countries) EXPECT_EQ(back->state().countries.at(tag).private_money, c.private_money) << tag << ": not started twice";
    for (int m = 0; m < 4; ++m) {
        month(s);
        month(*back);
    }
    EXPECT_EQ(back->checksum(), s.checksum()) << "the same campaign after loading";
    // A format 15 save: no private economies in it.
    {
        std::ifstream in(dir / "p.json");
        nlohmann::json root = nlohmann::json::parse(in);
        root["meta"]["format"] = 15;
        root["state"]["economy"].erase("private_economy");
        for (auto& [tag, c] : root["state"]["economy"]["countries"].items()) {
            c.erase("private_money");
            c.erase("private_start");
        }
        std::ofstream(dir / "old.json") << root.dump();
    }
    auto old = sim::load_save(dir / "old.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(old.has_value()) << error;
    EXPECT_FALSE(old->state().private_economy);
    std::map<std::string, sim::Money> treasury;
    for (const auto& [tag, c] : old->state().countries) treasury[tag] = c.treasury;
    sim::install_core_rules(*old);
    sim::install_economy(*old, economy_rules(), &world_map());
    sim::install_currencies(*old, currency_rules());
    install_goods_and_after(*old);
    EXPECT_TRUE(old->state().private_economy);
    int started = 0;
    for (const auto& [tag, c] : old->state().countries) {
        EXPECT_EQ(c.treasury + c.private_money, treasury[tag]) << tag << ": started from its treasury";
        started += c.private_start > 0 ? 1 : 0;
    }
    EXPECT_GT(started, 200);
}

// The same seed, the same campaign; over two years every account is reconciled and the money of
// the world changes only by what the rules make or take (taxes and production, interest, loans,
// gifts, civil wars): the transfers between the three sectors cancel out.
TEST(PrivateEconomy, DeterministicAndTheTransfersCancelOut) {
    auto a = world_1444(), b = world_1444();
    sim::MoneyReport report(a.state(), {12, {}});
    for (int d = 0; d < 730; ++d) {
        a.advance(1);
        b.advance(1);
        report.observe(a.state());
    }
    report.finish(a.state());
    EXPECT_EQ(a.checksum(), b.checksum());
    ASSERT_TRUE(report.reconciled());
    for (const sim::MoneyWorldRow& w : report.world()) {
        // Paid from one sector to another the same amount on both sides (each converted once).
        for (const char* k : {"taxes", "state_spending", "market_dues", "private_start", "investment", "recruitment", "commander_hire"})
            EXPECT_EQ(cause(w.causes_dc, k) + cause(w.private_causes_dc, k), 0) << k << " " << w.to_day;
        EXPECT_EQ(cause(w.causes_dc, "company_capital") + cause(w.merchant_causes_dc, "founded_by_state"), 0);
        EXPECT_EQ(w.private_negative, 0);
        // The money of the world: its change is the sum of every sector's causes and the valuation.
        sim::Money all = 0;
        for (const auto* m : {&w.causes_dc, &w.private_causes_dc, &w.merchant_causes_dc})
            for (const auto& [k, v] : *m) all += v;
        all += w.merchant_valuation_dc;
        const sim::Money change = (w.states_end_dc + w.private_end_dc + w.merchants_end_dc) - (w.states_start_dc + w.private_start_dc + w.merchants_start_dc);
        EXPECT_EQ(change, all) << w.to_day;
        // P0.3.3: every cause is classified; what changes the money is only what the rules make or
        // take, the rates and the rounding of conversions between currencies (a few d.c. at most).
        EXPECT_EQ(w.unknown_dc, 0) << w.to_day;
        EXPECT_EQ(w.unexplained_dc, 0) << w.to_day;
        EXPECT_LE(std::abs(w.transfer_rounding_dc), 5000) << w.to_day;
        EXPECT_GT(w.created_dc, 0) << "the production income";
        // Due = collected + uncollected: exact in each currency (checked per state below); in d.c. each
        // item is converted on its own, a thousandth per state and month at most.
        EXPECT_LE(std::abs(w.taxes_collected_dc + w.taxes_uncollected_dc - w.taxes_due_dc), 2 * 300 * 12) << w.to_day;
    }
}

// P0.3.3: the taxes are paid by the people after the markets, never more than they have; what
// they cannot pay is recorded as uncollected; nothing is made but the production income. Two
// states in one market, no armies, no merchants: every change of their money is accounted.
TEST(PrivateEconomy, TaxesArePaidByThePeopleAsFarAsTheyCan) {
    const auto gr = goods_rules();
    const auto er = economy_rules();
    world::Campaign c;
    c.start_date = "1444-01-01";
    for (const char* tag : {"AAA", "BBB"}) {
        world::Nation n;
        n.tag = tag;
        n.name = tag;
        c.nations.push_back(n);
    }
    c.provinces["a1"].owner = "AAA";
    c.provinces["b1"].owner = "BBB";
    sim::Setup setup;
    setup.scenario = "test";
    sim::Simulation s(std::move(c), setup);
    sim::install_economy(s, er, nullptr);
    sim::GameState& st = s.state();
    for (const char* id : {"a1", "b1"}) st.provinces[id].development = 10;
    sim::build_markets(st, gr, {{"a1", "b1"}});
    sim::install_goods(s, gr, nullptr);
    ASSERT_TRUE(st.private_economy);
    st.trace_money = true;
    // BBB's people have nothing: they get only what their state pays them this month.
    st.countries.at("BBB").treasury += st.countries.at("BBB").private_money;
    st.countries.at("BBB").private_money = 0;
    const auto money = [&] {
        sim::Money m = 0;
        for (const auto& [tag, e] : st.countries) m += e.treasury + e.private_money;
        return m;
    };
    const sim::Money before = money();
    s.advance(31);
    sim::Money production = 0;
    for (const auto& [tag, e] : st.countries) {
        const sim::Money due = sim::to_national(st, tag, e.last_month.tax);
        const sim::Money paid = cause(e.trace.national, "taxes");
        EXPECT_EQ(paid, -cause(e.trace.private_national, "taxes")) << tag;
        EXPECT_EQ(paid + e.trace.uncollected_national, due) << tag << ": due = collected + uncollected";
        EXPECT_GE(e.private_money, 0) << tag;
        EXPECT_EQ(e.tax_pending, 0) << tag;
        EXPECT_EQ(e.last_month.uncollected > 0, e.trace.uncollected_national > 0) << tag;
        production += cause(e.trace.national, "production");
        EXPECT_EQ(cause(e.trace.national, "interest"), 0) << tag;
    }
    const sim::CountryEconomy& b = st.countries.at("BBB");
    EXPECT_GT(b.trace.uncollected_national, 0) << "what the state paid them back could not cover all the taxes";
    EXPECT_EQ(b.private_money, 0) << "they paid all they had left";
    EXPECT_GT(b.last_month.uncollected, 0);
    EXPECT_LT(b.last_month.income(), b.last_month.tax + b.last_month.production) << "the accounts show the loss";
    EXPECT_EQ(money() - before, production) << "only the production income is new money";
}
