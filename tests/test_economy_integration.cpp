// The economy of phases 1-6 together (docs/economy_integration.md): the scale of goods
// against the treasuries, the monthly order of the systems, the two balances (money and
// goods) over the whole 1444 world, the crises and their causes. Measures are recorded
// as test properties (--gtest_output=xml) to compare before and after a change.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <map>
#include <set>

#include <nlohmann/json.hpp>

#include "sim/ai.hpp"
#include "sim/crises.hpp"
#include "sim/currency.hpp"
#include "sim/diplomacy.hpp"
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
T rules_from(const char* file, F load) {
    geo::IssueLog log;
    auto r = load(test::source_dir() / "data/rules" / file, log);
    EXPECT_TRUE(r.has_value()) << file << ": " << (log.items().empty() ? "" : log.items().front().message);
    return r ? *r : T{};
}
sim::EconomyRules economy_rules() { return rules_from<sim::EconomyRules>("economy.json", sim::load_economy_rules); }
sim::CurrencyRules currency_rules() { return rules_from<sim::CurrencyRules>("currencies.json", sim::load_currency_rules); }
sim::GoodsRules goods_rules() { return rules_from<sim::GoodsRules>("goods.json", sim::load_goods_rules); }
sim::TradeRules trade_rules() { return rules_from<sim::TradeRules>("trade.json", sim::load_trade_rules); }
sim::MerchantRules merchant_rules() { return rules_from<sim::MerchantRules>("merchants.json", sim::load_merchant_rules); }
sim::PolicyRules policy_rules() { return rules_from<sim::PolicyRules>("trade_policy.json", sim::load_policy_rules); }
sim::CrisisRules crisis_rules() { return rules_from<sim::CrisisRules>("crises.json", sim::load_crisis_rules); }

const world::WorldMap& world_map() {
    static const world::WorldMap map = [] {
        std::string error;
        auto m = world::read_world_map(test::source_dir() / "data/geo/build/world.aegeo", error);
        EXPECT_TRUE(m.has_value()) << error;
        return m ? std::move(*m) : world::WorldMap{};
    }();
    return map;
}

// Every economic system, in the game's order (src/app/application.cpp).
void install(sim::Simulation& s) {
    sim::install_core_rules(s);
    const auto er = economy_rules();
    sim::install_economy(s, er, &world_map());
    sim::install_currencies(s, currency_rules());
    const auto gr = goods_rules();
    const auto tr = trade_rules();
    const auto mr = merchant_rules();
    const auto pr = policy_rules();
    sim::install_goods(s, gr, &world_map(), &tr, &mr, &pr);
    sim::install_merchants(s, mr, gr, tr);
    sim::install_policy(s, pr, gr);
    sim::install_crises(s, crisis_rules(), gr);
    sim::install_economic_ai(s, er);
}

sim::Simulation game_1444() {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    sim::Simulation s(std::move(*c), setup);
    sim::schedule_documented_events(s);
    install(s);
    return s;
}

void month(sim::Simulation& s) {
    const auto m = s.state().months_run;
    while (s.state().months_run == m) s.advance(1);
}

}  // namespace

// The scale: what a development point consumes in goods a month, at base prices, against
// what the state draws from it a month (taxes and production at normal taxes, no stability).
TEST(Integration, ScaleOfGoodsAgainstTheTreasury) {
    const auto gr = goods_rules();
    const auto er = economy_rules();
    sim::Money consumption = 0, production = 0;  // millionths of d.c. a month, one point above the town threshold
    for (const auto& g : gr.catalog) {
        consumption += g.demand_per_development * g.base_price_micro / sim::kUnit;
        production += g.per_development * g.base_price_micro / sim::kUnit;
    }
    const sim::Money income = (er.tax_per_development_yearly + er.production_per_development_yearly) * 1000 / 12;  // micro-d.c. a month
    RecordProperty("consumption_value_per_point_micro", static_cast<int>(consumption));
    RecordProperty("production_value_per_point_micro", static_cast<int>(production));
    RecordProperty("state_income_per_point_micro", static_cast<int>(income));
    // The design anchor (docs/economy_integration.md): the state draws from a point about a
    // tenth of the value of what it produces. Within a factor of two.
    EXPECT_GT(production * 2, income * 10) << "goods worth too little against the treasury";
    EXPECT_LT(production, income * 10 * 2) << "goods worth too much against the treasury";
}

// Two years of the 1444 world with every system: measures, and the two balances each month.
TEST(Integration, WorldMeasuresAndBalances) {
    auto s = game_1444();
    std::string order;
    for (const std::string& n : s.system_names()) order += n + " ";
    RecordProperty("systems", order);
    const auto gr = goods_rules();
    sim::Money imports = 0, income = 0, customs = 0, unfunded = 0;
    int months_with_trade = 0;
    for (int m = 0; m < 24; ++m) {
        std::map<std::string, std::map<std::string, sim::Quantity>> before;
        for (const auto& [id, p] : s.state().province_goods)
            for (const auto& [g, f] : p.goods) before[id][g] = f.stock;
        month(s);
        const sim::GameState& st = s.state();
        // Goods: every stock adds up; what is imported was exported.
        sim::Quantity in = 0, out = 0;
        for (const auto& [id, p] : st.province_goods)
            for (const auto& [g, f] : p.goods) {
                ASSERT_GE(f.stock, 0);
                ASSERT_EQ(before[id][g] + f.produced + f.bought + f.imported - f.consumed - f.sold - f.exported - f.spoiled, f.stock) << id << " " << g;
                in += f.imported;
                out += f.exported;
                if (const auto* good = gr.good(g)) imports += sim::value_of(f.imported, good->base_price_micro);
            }
        ASSERT_EQ(in, out) << "month " << m;
        // Money: what states paid and received for goods, carriage and duties is what merchants gained.
        sim::Money states = 0, actors = 0;
        int parties = 0;
        for (const auto& [tag, c] : st.countries) {
            states += sim::to_account(st, tag, c.trade_balance) + sim::to_account(st, tag, c.customs);
            parties += c.trade_balance != 0 || c.customs != 0 ? 1 : 0;
            income += sim::to_account(st, tag, c.last_month.income());
            customs += sim::to_account(st, tag, c.customs);
        }
        for (const auto& [id, x] : st.merchants) {
            actors += x.month.sold - x.month.bought - x.month.transport - x.month.duties;
            unfunded += x.month.unfunded;
            ASSERT_GE(x.capital, 0) << x.name;
        }
        EXPECT_LE(std::abs(states + actors), 2 * (parties + static_cast<int>(st.merchants.size()))) << "month " << m;
        months_with_trade += in > 0 ? 1 : 0;
    }
    const sim::GameState& st = s.state();
    // What the systems did.
    int companies = 0, loans = 0, defaults = 0, contracts = 0, duties = 0, levels = 0, crises = 0;
    int below6 = 0, above12 = 0, above24 = 0, above36 = 0, ai = 0;
    for (const auto& [id, m] : st.merchants) companies += m.kind == "company" ? 1 : 0;
    for (const auto& [id, l] : st.finance_loans) {
        ++loans;
        defaults += l.status == "defaulted" ? 1 : 0;
    }
    contracts = static_cast<int>(st.contracts.size());
    for (const auto& [tag, p] : st.trade_policies) duties += p.import_permille > 0 || p.export_permille > 0 ? 1 : 0;
    int pl_min = 1000, pl_max = 1000, cred_min = 1000;
    for (const auto& [id, c] : st.currencies) {
        levels += c.price_level != 1000 ? 1 : 0;
        pl_min = std::min(pl_min, c.price_level);
        pl_max = std::max(pl_max, c.price_level);
        cred_min = std::min(cred_min, c.credibility);
    }
    std::map<std::string, int> by_kind;
    for (const auto& [id, c] : st.crises) {
        ++crises;
        ++by_kind[c.kind];
    }
    for (const auto& [tag, c] : st.countries) {
        if (tag == st.player || sim::provinces_held(st, tag) == 0 || c.last_month.income() <= 0) continue;
        ++ai;
        const sim::Money months = sim::treasury_account(st, tag) / c.last_month.income();
        below6 += months < 6 ? 1 : 0;
        above12 += months >= 12 ? 1 : 0;
        above24 += months >= 24 ? 1 : 0;
        above36 += months >= 36 ? 1 : 0;
    }
    RecordProperty("imports_base_value_dc_per_month", static_cast<int>(imports / 24 / sim::kDucat));
    RecordProperty("state_income_dc_per_month", static_cast<int>(income / 24 / sim::kDucat));
    RecordProperty("customs_dc_milli_24_months", static_cast<int>(customs));
    RecordProperty("unfunded_dc_24_months", static_cast<int>(unfunded / sim::kDucat));
    RecordProperty("months_with_trade", months_with_trade);
    RecordProperty("companies", companies);
    RecordProperty("loans", loans);
    RecordProperty("loan_defaults", defaults);
    RecordProperty("contracts", contracts);
    RecordProperty("states_with_duties", duties);
    RecordProperty("currencies_price_level_moved", levels);
    RecordProperty("price_level_min", pl_min);
    RecordProperty("price_level_max", pl_max);
    RecordProperty("credibility_min", cred_min);
    RecordProperty("crises", crises);
    for (const auto& [kind, n] : by_kind) RecordProperty("crises_" + kind, n);
    RecordProperty("ai_states", ai);
    RecordProperty("ai_treasury_below_6_months", below6);
    RecordProperty("ai_treasury_12_months_or_more", above12);
    RecordProperty("ai_treasury_24_months_or_more", above24);
    RecordProperty("ai_treasury_36_months_or_more", above36);
}

namespace {

struct LinkSpec {
    std::string a, b;
    int km = 100;
};

// States and their provinces ({"AAA", {"aaa", "aab"}}), one market per province, land links;
// every economic system on; the AI's yearly duty review made inert unless asked.
struct Net {
    sim::PolicyRules pr = policy_rules();
    int development = 100;
    bool quiet = true;
    bool crises = true;
};
sim::Simulation network(const std::vector<std::pair<std::string, std::vector<std::string>>>& states, const std::set<std::string>& coastal,
                        const std::vector<LinkSpec>& links, Net n = {}) {
    if (n.quiet) {
        n.pr.ai_low_treasury_months = 0;
        n.pr.ai_high_treasury_months = 1'000'000'000;
        n.pr.ai_minimum_imports = std::numeric_limits<sim::Money>::max();
    }
    const auto gr = goods_rules();
    const auto tr = trade_rules();
    const auto mr = merchant_rules();
    world::Campaign c;
    c.start_date = "1444-01-01";
    std::vector<std::vector<std::string>> groups;
    for (const auto& [tag, provinces] : states) {
        world::Nation nation;
        nation.tag = tag;
        nation.name = "Stato " + tag;
        c.nations.push_back(nation);
        for (const std::string& p : provinces) {
            c.provinces[p].owner = tag;
            groups.push_back({p});
        }
    }
    sim::Setup setup;
    setup.scenario = "test";
    sim::Simulation s(std::move(c), setup);
    sim::install_economy(s, economy_rules(), nullptr);
    for (auto& [id, p] : s.state().provinces) {
        p.development = n.development;
        p.coastal = coastal.count(id) > 0;
    }
    sim::install_currencies(s, currency_rules());
    sim::build_markets(s.state(), gr, groups);
    for (const LinkSpec& l : links) {
        const std::string a = "mkt_" + std::min(l.a, l.b), b = "mkt_" + std::max(l.a, l.b);
        sim::TradeLink link;
        link.id = "lnk_" + a + "_" + b + "_land";
        link.a = a;
        link.b = b;
        link.mode = "land";
        link.km = l.km;
        link.cost_micro = tr.land.cost_per_link_micro + tr.land.cost_per_100km_micro * l.km / 100;
        link.capacity = tr.land.capacity;
        s.state().trade_links[link.id] = link;
    }
    sim::install_goods(s, gr, nullptr, &tr, &mr, &n.pr);
    sim::install_merchants(s, mr, gr, tr);
    sim::install_policy(s, n.pr, gr);
    if (n.crises) sim::install_crises(s, crisis_rules(), gr);
    for (auto& [tag, ce] : s.state().countries) ce.treasury = 100'000 * sim::kDucat;
    for (const std::string& p : coastal) s.state().province_goods[p].goods["salt"].stock = 400 * sim::kUnit;
    return s;
}

void hungry_army(sim::GameState& s, const std::string& owner, const std::string& province, int men) {
    sim::Army a;
    a.id = s.next_army_id++;
    a.owner = owner;
    a.province = province;
    sim::Regiment r;
    r.men = men;
    a.regiments = {r};
    s.armies[a.id] = a;
}

void add_war(sim::GameState& s, const std::string& a, const std::string& b) { s.campaign.relations.push_back({"war", a, b, "", "game", "", ""}); }

int count(const sim::GameState& s, const std::string& kind, const std::string& subject, const std::string& status = "active") {
    int n = 0;
    for (const auto& [id, c] : s.crises) n += c.kind == kind && c.subject == subject && c.status == status ? 1 : 0;
    return n;
}

}  // namespace

// The order of a month (docs/economy_integration.md): accounts, markets (production, consumption,
// exchanges, contracts, duties, prices), finance (instalments, credit), policy (the AI's duties),
// crises (recognised from what all the others left).
TEST(Integration, MonthlyOrderOfTheSystems) {
    auto s = game_1444();
    const auto names = s.system_names();
    const auto at = [&](const std::string& n) { return std::find(names.begin(), names.end(), n) - names.begin(); };
    EXPECT_LT(at("economy"), at("markets"));
    EXPECT_LT(at("markets"), at("finance"));
    EXPECT_LT(at("finance"), at("trade_policy"));
    EXPECT_LT(at("trade_policy"), at("crises"));
}

// Inflation, by the chain the systems have: a debt the issuer cannot carry -> credibility -> rate ->
// price level (with a lag) -> nominal prices. The real price stays; no wealth is made: the
// treasury keeps its nominal sum and loses value; a debt in that currency weighs less.
TEST(Integration, InflationFollowsCredibilityAndMakesNoWealth) {
    auto s = network({{"AAA", {"aaa"}}, {"BBB", {"bbb"}}}, {"aaa"}, {{"aaa", "bbb"}});
    sim::GameState& st = s.state();
    const auto cr = currency_rules();
    const auto rules = crisis_rules();
    const auto gr = goods_rules();
    for (int m = 0; m < 2; ++m) month(s);
    sim::CountryEconomy& a = st.countries.at("AAA");
    a.loans = {a.last_month.income() * 1000};
    a.credit_until = st.today + 3650;
    const sim::Currency& cur = *sim::currency_of(st, "AAA");
    const std::int64_t real = st.markets.at("mkt_aaa").goods.at("grain").price_micro;
    const sim::Money treasury = a.treasury, treasury_dc = sim::treasury_account(st, "AAA"), debt_dc = sim::to_account(st, "AAA", a.debt());
    int previous = cur.price_level;
    for (int year = 0; year < 8; ++year) {
        sim::update_currencies(st, cr);
        EXPECT_GE(cur.price_level, previous) << "year " << year << ": prices rise while trust falls";
        EXPECT_LE(cur.price_level, cr.price_level_max);
        EXPECT_GT(cur.rate_micro, 0);
        previous = cur.price_level;
        sim::crises_month(st, rules, gr);
    }
    EXPECT_GT(cur.price_level, 1000);
    EXPECT_EQ(st.markets.at("mkt_aaa").goods.at("grain").price_micro, real) << "the real price is the market's";
    const std::int64_t nominal = sim::to_nominal_micro(st, cur.id, real);
    EXPECT_GT(nominal, real) << "more units of the weakened currency";
    EXPECT_NEAR(static_cast<double>(sim::to_real_micro(st, cur.id, nominal)), static_cast<double>(real), 2.0);
    EXPECT_EQ(a.treasury, treasury) << "no nominal money made";
    EXPECT_LT(sim::treasury_account(st, "AAA"), treasury_dc) << "its value falls";
    EXPECT_LT(sim::to_account(st, "AAA", a.debt()), debt_dc) << "and so does the weight of its debt";
    EXPECT_EQ(count(st, "monetary", cur.id), 1) << "a monetary crisis, with its cause";
    EXPECT_NE(st.crises.rbegin()->second.cause.find("credito chiuso"), std::string::npos) << st.crises.rbegin()->second.cause;
    EXPECT_EQ(count(st, "monetary", sim::currency_of(st, "BBB")->id), 0) << "not for a sound currency";
    // Restored: credit open, debt paid, a few years: the crisis ends.
    a.loans.clear();
    a.credit_until = 0;
    for (int year = 0; year < 12; ++year) {
        sim::update_currencies(st, cr);
        for (int m = 0; m < 3; ++m) sim::crises_month(st, rules, gr);
    }
    EXPECT_EQ(count(st, "monetary", cur.id), 0);
    EXPECT_EQ(count(st, "monetary", cur.id, "recovered"), 1);
}

// Conversions stay exact enough over chains of currencies and far rates.
TEST(Integration, ConversionRegression) {
    auto s = network({{"AAA", {"aaa"}}, {"BBB", {"bbb"}}, {"CCC", {"ccc"}}}, {}, {});
    sim::GameState& st = s.state();
    st.currencies.at(sim::currency_of(st, "BBB")->id).rate_micro = 7;           // almost worthless
    st.currencies.at(sim::currency_of(st, "CCC")->id).rate_micro = 999'999'999;  // almost a thousand d.c.
    const std::string a = sim::currency_of(st, "AAA")->id, b = sim::currency_of(st, "BBB")->id, c = sim::currency_of(st, "CCC")->id;
    for (const sim::Money v : {sim::Money{1}, sim::Money{999}, 123'456'789 * sim::kDucat}) {
        const auto ab = sim::convert(st, {v, a}, b);
        ASSERT_TRUE(ab);
        const auto ba = sim::convert(st, *ab, a);
        ASSERT_TRUE(ba);
        EXPECT_GE(ab->value, v) << "into a weaker currency: more units";
        EXPECT_NEAR(static_cast<double>(ba->value), static_cast<double>(v), 1.0) << "and back";
        const auto ac = sim::convert(st, {v, a}, c);
        ASSERT_TRUE(ac);
        EXPECT_LE(ac->value, v);
    }
    EXPECT_FALSE(sim::add({1, a}, {1, b}).has_value());
}

// A supply crisis: begins after three months of shortage, says what lacks, adds no penalty of its
// own (the same accounts with and without it), ends after three calm months.
TEST(Integration, SupplyCrisisComesAndGoesWithoutDoublePenalty) {
    Net with;
    Net without;
    without.crises = false;
    auto a = network({{"AAA", {"aaa"}}, {"BBB", {"bbb"}}}, {}, {}, with);
    auto b = network({{"AAA", {"aaa"}}, {"BBB", {"bbb"}}}, {}, {}, without);
    for (sim::Simulation* x : {&a, &b}) hungry_army(x->state(), "BBB", "bbb", 300'000);
    for (int m = 0; m < 2; ++m) {
        month(a);
        month(b);
        EXPECT_EQ(count(a.state(), "supply", "state:BBB"), 0) << "not before three months";
    }
    for (int m = 0; m < 3; ++m) {
        month(a);
        month(b);
    }
    ASSERT_EQ(count(a.state(), "supply", "state:BBB"), 1);
    EXPECT_EQ(count(a.state(), "supply", "state:AAA"), 0) << "not where nothing lacks";
    const sim::Crisis& c = a.state().crises.rbegin()->second;
    EXPECT_NE(c.cause.find("cereali"), std::string::npos) << c.cause;
    EXPECT_GT(c.measure, crisis_rules().supply_share_permille);
    EXPECT_EQ(a.state().countries.at("BBB").treasury, b.state().countries.at("BBB").treasury) << "the crisis takes nothing more";
    EXPECT_EQ(a.state().provinces.at("bbb").supply_permille, b.state().provinces.at("bbb").supply_permille);
    a.state().armies.clear();
    for (int m = 0; m < 6; ++m) month(a);
    EXPECT_EQ(count(a.state(), "supply", "state:BBB"), 0);
    EXPECT_EQ(count(a.state(), "supply", "state:BBB", "recovered"), 1);
}

// A commercial crisis needs a cause the systems know: a war cuts the trade -> crisis; the same
// fall without a cause (the salt of the coast simply gone) is the market, not a crisis.
TEST(Integration, CommercialCrisisNeedsACause) {
    auto war = network({{"AAA", {"aaa"}}, {"BBB", {"bbb"}}}, {"aaa"}, {{"aaa", "bbb"}});
    auto dry = network({{"AAA", {"aaa"}}, {"BBB", {"bbb"}}}, {"aaa"}, {{"aaa", "bbb"}});
    for (int m = 0; m < 8; ++m) {
        month(war);
        month(dry);
    }
    ASSERT_GT(war.state().crisis_watch.at("BBB").trade.back(), 0) << "they trade";
    add_war(war.state(), "AAA", "BBB");
    dry.state().provinces.at("aaa").coastal = false;
    dry.state().province_goods.at("aaa").goods.at("salt").stock = 0;
    for (int m = 0; m < 3; ++m) {
        month(war);
        month(dry);
    }
    EXPECT_EQ(count(war.state(), "commercial", "state:BBB"), 1);
    EXPECT_NE(war.state().crises.rbegin()->second.cause.find("guerra"), std::string::npos);
    EXPECT_EQ(count(dry.state(), "commercial", "state:BBB"), 0) << "no cause, no crisis";
}

// A financial crisis: late, then insolvent for a borrower that no longer trades; a borrower that
// still sells is given time once (restructured), nothing forgiven.
TEST(Integration, FinancialCrisisLateInsolventOrRestructured) {
    const auto mr = merchant_rules();
    auto s = network({{"AAA", {"aaa"}}, {"BBB", {"bbb"}}}, {"aaa"}, {{"aaa", "bbb"}});
    sim::GameState& st = s.state();
    std::uint64_t idle = 0, trader = 0;
    for (const auto& [id, m] : st.merchants) (m.home == "mkt_bbb" ? idle : trader) = id;
    for (int m = 0; m < 4; ++m) month(s);  // the salt flows first: the trader is trading when it borrows
    ASSERT_GT(st.merchants.at(trader).month.sold, 0);
    st.merchants.at(idle).capital = 10 * sim::kDucat;
    st.merchants.at(trader).capital = 10 * sim::kDucat;
    std::uint64_t l1 = 0, l2 = 0;
    ASSERT_TRUE(sim::lend(st, mr, "state:AAA", sim::party_merchant(idle), 10 * sim::kDucat, &l1).ok);
    ASSERT_TRUE(sim::lend(st, mr, "state:BBB", sim::party_merchant(trader), 10 * sim::kDucat, &l2).ok);
    st.merchants.at(idle).capital = 0;      // spent: it cannot pay
    st.merchants.at(trader).capital = 150;  // short of cash for two months: it trades, it cannot pay in full
    bool late = false;
    for (int m = 0; m < 6; ++m) {
        month(s);
        if (const sim::Crisis* c = sim::active_crisis(st, "financial", sim::party_merchant(idle)); c && c->stage == "late") late = true;
        if (m < 1) st.merchants.at(trader).capital = std::min<sim::Money>(st.merchants.at(trader).capital, 150);  // then it keeps what it earns
        st.merchants.at(idle).capital = 0;
    }
    EXPECT_TRUE(late) << "first late";
    EXPECT_EQ(st.finance_loans.at(l1).status, "defaulted");
    const sim::Crisis* c = sim::active_crisis(st, "financial", sim::party_merchant(idle));
    ASSERT_NE(c, nullptr);
    EXPECT_EQ(c->stage, "insolvent") << "then insolvent";
    const sim::FinanceLoan& r = st.finance_loans.at(l2);
    EXPECT_TRUE(r.restructured) << "the trader was given time";
    EXPECT_EQ(r.months, mr.loan_months * 2) << "twice the term, half the instalment";
    // Whether it then survives depends on its cash: every instalment takes all it has, so a trader
    // left with nothing may still default later (docs/economy_integration.md, limits).
    EXPECT_EQ(r.paid_principal + r.outstanding, 10 * sim::kDucat) << "spread again, nothing forgiven";
}

// Companies: an AI state founds one in January when its treasury holds the months of income the
// rule asks, with a share of it (a transfer); not below.
TEST(Integration, CompaniesAreFoundedWhenTheRuleHolds) {
    const auto mr = merchant_rules();
    auto s = network({{"AAA", {"aaa"}}, {"BBB", {"bbb"}}}, {}, {});
    sim::GameState& st = s.state();
    for (int m = 0; m < 2; ++m) month(s);
    while (sim::from_serial(st.today).month != 12) month(s);
    const sim::Money ia = st.countries.at("AAA").last_month.income(), ib = st.countries.at("BBB").last_month.income();
    st.countries.at("AAA").treasury = ia * (mr.ai_company_treasury_months + 4);
    st.countries.at("BBB").treasury = ib * (mr.ai_company_treasury_months - 12);
    const sim::Money before = st.countries.at("AAA").treasury;
    while (sim::from_serial(st.today).month != 1) month(s);
    int a = 0, b = 0;
    sim::Money capital = 0;
    for (const auto& [id, m] : st.merchants)
        if (m.kind == "company") {
            (m.state == "AAA" ? a : b) += 1;
            if (m.state == "AAA") capital = m.capital;
        }
    EXPECT_EQ(a, 1);
    EXPECT_EQ(b, 0) << "below the threshold";
    EXPECT_GT(capital, 0);
    EXPECT_LE(capital, (before + ia * 2) * mr.ai_company_share_permille / 1000) << "a share of the treasury, nothing more";
}

// Credit when it is needed: an actor short of cash for a margin it sees borrows from an idle one
// of its state; none borrows without that need.
TEST(Integration, CreditWhenThereIsARealNeed) {
    auto s = network({{"AAA", {"aaa", "aab"}}, {"BBB", {"bbb"}}}, {"aaa"}, {{"aaa", "bbb"}});
    sim::GameState& st = s.state();
    std::uint64_t short_of_cash = 0, idle = 0;
    for (auto& [id, m] : st.merchants) {
        if (m.kind != "house") continue;
        if (m.home == "mkt_aaa") short_of_cash = id;
        if (m.home == "mkt_aab") idle = id;
    }
    ASSERT_NE(short_of_cash, 0u);
    ASSERT_NE(idle, 0u);
    for (auto& [id, m] : st.merchants) m.capital = id == idle ? 1000 * sim::kDucat : 0;
    st.merchants.at(short_of_cash).capital = 50;  // fifty thousandths: far less than the salt it could sell
    int loans = 0;
    for (int m = 0; m < 6 && loans == 0; ++m) {
        month(s);
        loans = static_cast<int>(st.finance_loans.size());
    }
    ASSERT_GT(loans, 0) << "it borrowed";
    const sim::FinanceLoan& l = st.finance_loans.begin()->second;
    EXPECT_EQ(l.borrower, sim::party_merchant(short_of_cash));
    EXPECT_EQ(l.lender, sim::party_merchant(idle));
    // Without a margin to finance, nobody borrows.
    auto calm = network({{"AAA", {"aaa", "aab"}}, {"BBB", {"bbb"}}}, {}, {});
    for (int m = 0; m < 6; ++m) month(calm);
    EXPECT_TRUE(calm.state().finance_loans.empty());
}

// The AI's protection: a state that imported far more than it exported levies a duty in January;
// the exporter does not; nothing changes in the other months.
TEST(Integration, AiProtectsAgainstALastingDeficit) {
    Net n;
    n.quiet = false;
    n.pr.ai_low_treasury_months = 0;  // no revenue motive here
    auto s = network({{"AAA", {"aaa"}}, {"BBB", {"bbb"}}}, {"aaa"}, {{"aaa", "bbb"}}, n);
    sim::GameState& st = s.state();
    do {
        month(s);
        if (sim::from_serial(st.today).month != 1) EXPECT_TRUE(st.trade_policies.empty()) << "only in January";
    } while (sim::from_serial(st.today).month != 1);
    ASSERT_TRUE(st.trade_policies.count("BBB")) << "BBB bought salt all year and sold nothing";
    EXPECT_EQ(st.trade_policies.at("BBB").import_permille, n.pr.ai_protective_tariff_permille);
    EXPECT_EQ(st.trade_policies.at("BBB").goods.at("grain").first, 0) << "bread enters free";
    EXPECT_FALSE(st.trade_policies.count("AAA") && st.trade_policies.at("AAA").import_permille > 0) << "the exporter does not protect";
}

// Two worlds alike stay alike; a save keeps the crises and does not repeat them.
TEST(Integration, DeterminismAndSavesWithCrises) {
    auto a = game_1444(), b = game_1444();
    for (int m = 0; m < 14; ++m) {
        month(a);
        month(b);
    }
    EXPECT_EQ(a.checksum(), b.checksum());
    const auto dir = test::temp_dir("integration_save");
    std::string error;
    ASSERT_TRUE(sim::write_save(a, {}, dir / "i.json", error)) << error;
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "i.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    install(*back);
    EXPECT_EQ(back->checksum(), a.checksum());
    EXPECT_EQ(back->state().crises.size(), a.state().crises.size());
    for (int m = 0; m < 6; ++m) {
        month(a);
        month(*back);
    }
    EXPECT_EQ(back->checksum(), a.checksum()) << "no crisis, duty or instalment repeated";
    EXPECT_EQ(back->state().crises.size(), a.state().crises.size());
}

// P0.3.2: what the private sector of each state would need against what its treasury holds
// on the first day (recorded, to choose and check the starting transfer).
TEST(Integration, PrivateEconomyStartMeasures) {
    auto s = game_1444();
    const auto gr = goods_rules();
    std::vector<double> months_of_treasury;  // treasury / expected monthly purchases
    std::vector<sim::Money> purchases;
    int none = 0;
    for (const auto& [tag, c] : s.state().countries) {
        if (sim::provinces_held(s.state(), tag) == 0) continue;
        const sim::Money p = sim::expected_purchases(s.state(), gr, tag);
        const sim::Money t = sim::treasury_account(s.state(), tag);
        purchases.push_back(p);
        if (p == 0) {
            ++none;
            continue;
        }
        months_of_treasury.push_back(static_cast<double>(t) / static_cast<double>(p));
    }
    std::sort(months_of_treasury.begin(), months_of_treasury.end());
    std::sort(purchases.begin(), purchases.end());
    ASSERT_FALSE(months_of_treasury.empty());
    const auto at = [](const auto& v, double q) { return v[static_cast<std::size_t>(q * static_cast<double>(v.size() - 1))]; };
    RecordProperty("states_with_land", static_cast<int>(purchases.size()));
    RecordProperty("states_buying_nothing", none);
    RecordProperty("expected_purchases_median_milli", static_cast<int>(at(purchases, 0.5)));
    RecordProperty("expected_purchases_p90_milli", static_cast<int>(at(purchases, 0.9)));
    RecordProperty("treasury_in_months_of_purchases_p10_x100", static_cast<int>(at(months_of_treasury, 0.1) * 100));
    RecordProperty("treasury_in_months_of_purchases_median_x100", static_cast<int>(at(months_of_treasury, 0.5) * 100));
    RecordProperty("treasury_in_months_of_purchases_p90_x100", static_cast<int>(at(months_of_treasury, 0.9) * 100));
    RecordProperty("treasury_in_months_of_purchases_min_x100", static_cast<int>(months_of_treasury.front() * 100));
}

// The money report (aeternum_sim run --report) only observes: the same checksum with and
// without it, and every treasury's change is the sum of its traced causes, to the thousandth.
TEST(Integration, MoneyReportReconcilesAndChangesNothing) {
    auto plain = game_1444(), traced = game_1444();
    sim::MoneyReport report(traced.state(), {3, {"VEN", "KOT"}});
    for (int d = 0; d < 200; ++d) {
        plain.advance(1);
        traced.advance(1);
        report.observe(traced.state());
    }
    report.finish(traced.state());
    EXPECT_EQ(plain.checksum(), traced.checksum());
    EXPECT_TRUE(report.reconciled());
    ASSERT_FALSE(report.rows().empty());
    EXPECT_FALSE(report.monthly().empty());
    bool traded = false;
    for (const sim::MoneyWorldRow& w : report.world()) {
        EXPECT_EQ(w.states_unreconciled, 0);
        EXPECT_EQ(w.private_unreconciled, 0);
        EXPECT_EQ(w.merchants_unreconciled, 0);
        EXPECT_EQ(w.private_negative, 0);
        // P0.3.2: goods are bought and sold by the provinces' private economies, not the treasuries.
        EXPECT_EQ(w.causes_dc.count("goods_in_market") + w.causes_dc.count("goods_with_merchants"), 0u);
        // Inside a market the economies only pay each other: half a thousandth per conversion at most.
        if (const auto it = w.private_causes_dc.find("goods_in_market"); it != w.private_causes_dc.end()) EXPECT_LE(std::abs(it->second), 300);
        traded = traded || w.private_causes_dc.count("goods_with_merchants") > 0;
    }
    EXPECT_TRUE(traded) << "merchants carried goods between markets";
}

// A format 14 save: its prices twenty times smaller; the migration brings them to the new scale.
TEST(Integration, MigrationRescalesPrices) {
    auto s = game_1444();
    month(s);
    const auto dir = test::temp_dir("integration_migration");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "m.json", error)) << error;
    nlohmann::json root;
    {
        std::ifstream in(dir / "m.json");
        root = nlohmann::json::parse(in);
    }
    root["meta"]["format"] = 14;
    for (auto& [id, mk] : root["state"]["goods"]["markets"].items())
        for (auto& [g, x] : mk["goods"].items()) x[0] = x[0].get<std::int64_t>() / 20;
    for (auto& [id, l] : root["state"]["goods"]["links"].items()) l["cost"] = l["cost"].get<std::int64_t>() / 20;
    for (auto& [id, k] : root["state"]["goods"]["contracts"].items()) k["price"] = k["price"].get<std::int64_t>() / 20;
    root["state"]["goods"].erase("crises");
    root["state"]["goods"].erase("next_crisis_id");
    std::ofstream(dir / "m.json") << root.dump();
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "m.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    for (const auto& [id, m] : s.state().markets)
        for (const auto& [g, mg] : m.goods) ASSERT_EQ(back->state().markets.at(id).goods.at(g).price_micro, mg.price_micro / 20 * 20) << id << " " << g;
    for (const auto& [id, l] : s.state().trade_links) ASSERT_EQ(back->state().trade_links.at(id).cost_micro, l.cost_micro / 20 * 20) << id;
    EXPECT_TRUE(back->state().crises.empty()) << "crises are recognised again from the state";
}

