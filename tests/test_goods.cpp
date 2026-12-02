// Goods, production, demand, stocks and regional markets, Trade phase 2
// (docs/goods.md): physical quantities apart from money, prices from supply and
// demand, the price level and the currencies of phase 1 in the payments,
// determinism, saves and the economy that existed before.

#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <functional>
#include <fstream>
#include <set>

#include <nlohmann/json.hpp>

#include "sim/ai.hpp"
#include "sim/currency.hpp"
#include "sim/economy.hpp"
#include "sim/goods.hpp"
#include "sim/save.hpp"
#include "test_support.hpp"
#include "world/world_map_io.hpp"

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

sim::GoodsRules goods_rules() {
    geo::IssueLog log;
    auto r = sim::load_goods_rules(test::source_dir() / "data/rules/goods.json", log);
    EXPECT_TRUE(r.has_value()) << (log.items().empty() ? "" : log.items().front().message);
    return r ? *r : sim::GoodsRules{};
}

const world::WorldMap& world_map() {
    static const world::WorldMap map = [] {
        std::string error;
        auto m = world::read_world_map(test::source_dir() / "data/geo/build/world.aegeo", error);
        EXPECT_TRUE(m.has_value()) << error;
        return m ? std::move(*m) : world::WorldMap{};
    }();
    return map;
}

// The 1444 world with the systems in the game's order; goods optional.
void install(sim::Simulation& s, bool goods, bool ai) {
    sim::install_core_rules(s);
    const auto er = economy_rules();
    sim::install_economy(s, er, &world_map());
    sim::install_currencies(s, currency_rules());
    if (goods) sim::install_goods(s, goods_rules(), &world_map());
    if (ai) sim::install_economic_ai(s, er);
}

sim::Simulation game_1444(bool goods = true, bool ai = true) {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    sim::Simulation s(std::move(*c), setup);
    sim::schedule_documented_events(s);
    install(s, goods, ai);
    return s;
}

// AAA holds a1 (coastal) and a2, BBB holds b1 (inland): one market unless told otherwise.
sim::Simulation tiny(const sim::GoodsRules& gr, const std::vector<std::vector<std::string>>& groups = {{"a1", "a2", "b1"}}) {
    world::Campaign c;
    c.start_date = "1444-01-01";
    world::Nation a;
    a.tag = "AAA";
    a.name = "Alfa";
    world::Nation b;
    b.tag = "BBB";
    b.name = "Beta";
    c.nations = {a, b};
    c.provinces["a1"].owner = "AAA";
    c.provinces["a2"].owner = "AAA";
    c.provinces["b1"].owner = "BBB";
    sim::Setup setup;
    setup.scenario = "test";
    sim::Simulation s(std::move(c), setup);
    sim::install_economy(s, economy_rules(), nullptr);
    for (auto& [id, p] : s.state().provinces) p.development = 10;
    s.state().provinces["a1"].coastal = true;
    sim::install_currencies(s, currency_rules());
    sim::build_markets(s.state(), gr, groups);
    sim::install_goods(s, gr, nullptr);
    return s;
}

// Salt dear enough that its payments are large numbers.
sim::GoodsRules dear_salt() {
    auto r = goods_rules();
    for (auto& g : r.catalog)
        if (g.id == "salt") g.base_price_micro *= 1000;
    return r;
}

sim::Money total_account(const sim::GameState& s) {
    sim::Money t = 0;
    for (const auto& [tag, c] : s.countries) t += sim::treasury_account(s, tag);
    return t;
}

std::string first_province(const sim::GameState& s, const std::function<bool(const sim::ProvinceGoods&, const std::string&)>& f) {
    for (const auto& [id, p] : s.province_goods)
        if (f(p, id)) return id;
    return {};
}

}  // namespace

// 1. Ids of goods are unique and the same at every load; markets keep their ids.
TEST(Goods, IdsAreUniqueAndStable) {
    const auto a = goods_rules(), b = goods_rules();
    std::set<std::string> ids;
    ASSERT_EQ(a.catalog.size(), b.catalog.size());
    for (std::size_t i = 0; i < a.catalog.size(); ++i) {
        EXPECT_TRUE(ids.insert(a.catalog[i].id).second) << a.catalog[i].id;
        EXPECT_EQ(a.catalog[i].id, b.catalog[i].id);
    }
    EXPECT_GE(a.catalog.size(), 10u);
    const auto x = game_1444(true, false), y = game_1444(true, false);
    ASSERT_EQ(x.state().markets.size(), y.state().markets.size());
    for (const auto& [id, m] : x.state().markets) {
        ASSERT_TRUE(y.state().markets.count(id)) << id;
        EXPECT_EQ(y.state().markets.at(id).provinces, m.provinces);
        EXPECT_EQ(id, "mkt_" + m.provinces.front()) << "named after its smallest province id";
    }
    // A duplicated id is refused.
    const auto dir = test::temp_dir("goods_rules");
    nlohmann::json j;
    {
        std::ifstream in(test::source_dir() / "data/rules/goods.json");
        j = nlohmann::json::parse(in);
    }
    j["catalog"].push_back(j["catalog"][0]);
    std::ofstream(dir / "dup.json") << j.dump();
    geo::IssueLog log;
    EXPECT_FALSE(sim::load_goods_rules(dir / "dup.json", log).has_value());
    EXPECT_TRUE(log.has_errors());
}

// 2. Every good has a unit and a positive base price; prices stay inside their bounds.
TEST(Goods, UnitsAndBasePricesAreCoherent) {
    const auto r = goods_rules();
    for (const auto& g : r.catalog) {
        EXPECT_FALSE(g.unit.empty()) << g.id;
        EXPECT_FALSE(g.unit_plural.empty()) << g.id;
        EXPECT_FALSE(g.category.empty()) << g.id;
        EXPECT_GT(g.base_price_micro, 0) << g.id;
        EXPECT_GE(g.decay_permille, 0);
    }
    // 100 tonnes of grain are not 100 ducats: their value goes through the price.
    const auto* grain = r.good("grain");
    ASSERT_NE(grain, nullptr);
    EXPECT_EQ(sim::value_of(100 * sim::kUnit, grain->base_price_micro), 100 * sim::kDucat * grain->base_price_micro / sim::kRateOne);
    EXPECT_NE(sim::value_of(100 * sim::kUnit, grain->base_price_micro), 100 * sim::kDucat);
    auto s = game_1444(true, false);
    s.advance(365);
    for (const auto& [id, m] : s.state().markets)
        for (const auto& g : r.catalog) {
            const std::int64_t p = m.goods.at(g.id).price_micro;
            EXPECT_GE(p, g.base_price_micro * r.price_min_permille / 1000) << id << " " << g.id;
            EXPECT_LE(p, g.base_price_micro * r.price_max_permille / 1000) << id << " " << g.id;
        }
}

// 3. Production is recorded good by good and follows the geography of the province.
TEST(Goods, ProductionIsPerGood) {
    auto s = game_1444(true, false);
    s.advance(40);
    const sim::GameState& st = s.state();
    const auto r = goods_rules();
    const std::string coast = first_province(st, [&](const sim::ProvinceGoods& p, const std::string& id) {
        return p.located && st.provinces.at(id).coastal && std::abs(p.lat_milli) < 50'000;
    });
    const std::string inland = first_province(st, [&](const sim::ProvinceGoods& p, const std::string& id) { return p.located && !st.provinces.at(id).coastal; });
    const std::string india = first_province(st, [&](const sim::ProvinceGoods& p, const std::string&) {
        return p.continent == "asia" && p.lat_milli > 10'000 && p.lat_milli < 20'000 && p.lon_milli > 75'000 && p.lon_milli < 80'000;
    });
    const std::string europe = first_province(st, [&](const sim::ProvinceGoods& p, const std::string&) { return p.continent == "europe" && p.lat_milli > 40'000 && p.lat_milli < 50'000; });
    ASSERT_FALSE(coast.empty());
    ASSERT_FALSE(inland.empty());
    ASSERT_FALSE(india.empty());
    ASSERT_FALSE(europe.empty());
    const auto& c = st.province_goods.at(coast).goods;
    EXPECT_GT(c.at("fish").produced, 0);
    EXPECT_GT(c.at("salt").produced, 0);
    EXPECT_GT(c.at("grain").produced, 0);
    EXPECT_EQ(st.province_goods.at(inland).goods.at("fish").produced, 0) << "no fish inland";
    EXPECT_EQ(st.province_goods.at(inland).goods.at("salt").produced, 0);
    EXPECT_GT(st.province_goods.at(india).goods.at("spices").produced, 0);
    EXPECT_EQ(st.province_goods.at(europe).goods.at("spices").produced, 0);
    EXPECT_NE(c.at("grain").produced, c.at("wood").produced) << "each good its own quantity";
    // Production is the rule, once a month: not added again by the price update.
    for (const auto& g : r.catalog) EXPECT_EQ(c.at(g.id).produced, sim::production_of(st, r, g, coast)) << g.id;
}

// 4. Potential demand, actual consumption and unmet demand are distinct; armies add demand.
TEST(Goods, DemandIsPotentialConsumptionIsWhatThereIs) {
    const auto r = goods_rules();
    auto s = tiny(r, {{"a1"}, {"a2"}, {"b1"}});  // three markets: no trade
    s.state().countries.at("BBB").treasury = 0;
    sim::Army army;
    army.id = 1;
    army.owner = "AAA";
    army.province = "a2";
    sim::Regiment reg;
    reg.men = 5000;
    army.regiments = {reg};
    s.state().armies[1] = army;
    s.advance(40);
    const sim::GameState& st = s.state();
    const sim::GoodFlow& salt = st.province_goods.at("b1").goods.at("salt");
    EXPECT_EQ(salt.demand, sim::demand_of(st, r, *r.good("salt"), "b1"));
    EXPECT_GT(salt.demand, 0);
    EXPECT_EQ(salt.consumed, 0) << "inland, alone, no salt left after its stock";
    EXPECT_EQ(salt.unmet, salt.demand);
    const sim::GoodFlow& grain = st.province_goods.at("a2").goods.at("grain");
    EXPECT_EQ(grain.demand, sim::demand_of(st, r, *r.good("grain"), "a2") + r.good("grain")->army_per_1000_men * 5) << "5000 men";
    EXPECT_GT(grain.requisitioned, 0);
    EXPECT_EQ(grain.consumed + grain.unmet, grain.demand);
    EXPECT_GT(grain.unmet, 0) << "the army eats more than the province grows";
    EXPECT_LT(st.provinces.at("a2").supply_permille, 1000) << "a shortage of grain costs income";
    EXPECT_EQ(st.provinces.at("a1").supply_permille, 1000);
}

// 5. Stocks: start + produced + bought - consumed - sold - spoiled = end, every province and good.
TEST(Goods, StocksAddUp) {
    auto s = game_1444(true, true);
    s.advance(60);
    std::map<std::string, std::map<std::string, sim::Quantity>> before;
    for (const auto& [id, p] : s.state().province_goods)
        for (const auto& [g, f] : p.goods) before[id][g] = f.stock;
    const int month = static_cast<int>(s.state().months_run);
    while (static_cast<int>(s.state().months_run) == month) s.advance(1);
    for (const auto& [id, p] : s.state().province_goods)
        for (const auto& [g, f] : p.goods)
            ASSERT_EQ(before[id][g] + f.produced + f.bought - f.consumed - f.sold - f.spoiled, f.stock) << id << " " << g;
}

// 6. No negative quantity; what is bought is what is sold, nothing more.
TEST(Goods, NoNegativeQuantitiesNoDuplicatedGoods) {
    auto s = game_1444(true, true);
    s.advance(365);
    const sim::GameState& st = s.state();
    std::map<std::string, std::map<std::string, std::pair<sim::Quantity, sim::Quantity>>> flows;  // market, good: bought, sold
    for (const auto& [id, p] : st.province_goods)
        for (const auto& [g, f] : p.goods) {
            for (const sim::Quantity q : {f.stock, f.produced, f.demand, f.consumed, f.requisitioned, f.bought, f.sold, f.unmet, f.spoiled})
                ASSERT_GE(q, 0) << id << " " << g;
            EXPECT_LE(f.consumed, f.demand) << id << " " << g;
            flows[p.market][g].first += f.bought;
            flows[p.market][g].second += f.sold;
        }
    int traded = 0;
    for (const auto& [m, goods] : flows)
        for (const auto& [g, bs] : goods) {
            EXPECT_EQ(bs.first, bs.second) << m << " " << g;
            EXPECT_EQ(st.markets.at(m).goods.at(g).traded, bs.first) << m << " " << g;
            traded += bs.first > 0 ? 1 : 0;
        }
    EXPECT_GT(traded, 0) << "something is traded";
}

// 7. A glut lowers the price, a shortage raises it, within bounds and without jumps.
TEST(Goods, SupplyAndDemandMovePrices) {
    const auto r = goods_rules();
    auto s = tiny(r, {{"a1"}, {"a2"}, {"b1"}});
    const std::int64_t salt_base = r.good("salt")->base_price_micro, fish_base = r.good("fish")->base_price_micro;
    s.advance(31);
    const std::int64_t first = s.state().markets.at("mkt_b1").goods.at("salt").price_micro;
    EXPECT_GT(first, salt_base);
    EXPECT_LE(first - salt_base, salt_base * r.price_smoothing_permille / 1000 * r.price_elasticity_permille / 1000) << "damped";
    s.advance(365 * 2);
    const sim::GameState& st = s.state();
    EXPECT_GT(st.markets.at("mkt_b1").goods.at("salt").price_micro, first) << "a lasting shortage keeps raising it";
    EXPECT_LE(st.markets.at("mkt_b1").goods.at("salt").price_micro, salt_base * r.price_max_permille / 1000);
    EXPECT_LT(st.markets.at("mkt_a1").goods.at("fish").price_micro, fish_base) << "the coast has more fish than it eats";
    EXPECT_GT(st.markets.at("mkt_a1").goods.at("fish").price_micro, 0);
}

// 8. Markets with different conditions have different prices.
TEST(Goods, MarketsWithDifferentConditionsHaveDifferentPrices) {
    auto s = game_1444(true, false);
    s.advance(365);
    std::set<std::int64_t> salt;
    for (const auto& [id, m] : s.state().markets) salt.insert(m.goods.at("salt").price_micro);
    EXPECT_GT(salt.size(), 5u);
    const auto r = goods_rules();
    auto t = tiny(r, {{"a1", "a2"}, {"b1"}});
    t.advance(120);
    EXPECT_NE(t.state().markets.at("mkt_a1").goods.at("salt").price_micro, t.state().markets.at("mkt_b1").goods.at("salt").price_micro);
}

// 9-10. The price level changes nominal prices, normalisation gives back the real value.
TEST(Goods, PriceLevelMovesNominalPricesAndNormalisationRecoversTheRealValue) {
    const auto r = goods_rules();
    auto s = tiny(r, {{"a1"}, {"a2"}, {"b1"}});
    sim::GameState& st = s.state();
    const std::string ca = st.countries.at("AAA").currency, cb = st.countries.at("BBB").currency;
    ASSERT_NE(ca, cb);
    st.currencies.at(cb).price_level = 1500;  // same rate, prices 50% higher in BBB's currency
    const std::int64_t real = 40'000;
    const std::int64_t na = sim::to_nominal_micro(st, ca, real), nb = sim::to_nominal_micro(st, cb, real);
    EXPECT_EQ(na, real);
    EXPECT_EQ(nb, real * 3 / 2) << "a higher price level raises the nominal price";
    EXPECT_EQ(sim::to_real_micro(st, cb, nb), real) << "the same real price";
    EXPECT_EQ(sim::exchange_value_micro(st, cb, nb), real * 3 / 2) << "at the exchange it is dearer: the purchasing power is lower";
    // A weaker currency: more units for the same good, the same real value.
    st.currencies.at(cb).rate_micro = 500'000;
    const std::int64_t weak = sim::to_nominal_micro(st, cb, real);
    EXPECT_EQ(weak, real * 3);
    EXPECT_EQ(sim::to_real_micro(st, cb, weak), real);
    // Converting a nominal price into another currency does not change its real value in the first.
    const auto in_a = sim::convert(st, {weak, cb}, ca);
    ASSERT_TRUE(in_a);
    EXPECT_EQ(in_a->value, sim::exchange_value_micro(st, cb, weak));
    // Two markets, the same real conditions, different currencies: nominal prices differ, real ones do not.
    s.advance(31);
    st.markets.at("mkt_a2").currency = ca;
    st.markets.at("mkt_b1").currency = cb;
    const auto pa = sim::nominal_price(st, st.markets.at("mkt_a2"), "grain"), pb = sim::nominal_price(st, st.markets.at("mkt_b1"), "grain");
    EXPECT_EQ(st.markets.at("mkt_a2").goods.at("grain").price_micro, st.markets.at("mkt_b1").goods.at("grain").price_micro);
    EXPECT_NE(pa.value, pb.value);
    EXPECT_NE(pa.currency, pb.currency) << "never compared as numbers: each carries its currency";
    EXPECT_FALSE(sim::add({pa.value, pa.currency}, {pb.value, pb.currency}).has_value());
    EXPECT_NEAR(static_cast<double>(sim::to_real_micro(st, pa.currency, pa.value)), static_cast<double>(sim::to_real_micro(st, pb.currency, pb.value)), 1.0)
        << "the same real price, to the millionth of rounding";
}

// The price level now moves with the currency's value (phase 1 left it fixed).
TEST(Goods, PriceLevelFollowsTheCurrencyWithALag) {
    auto s = game_1444(false, false);
    sim::GameState& st = s.state();
    const auto r = currency_rules();
    st.countries.at("FRA").loans = {st.countries.at("FRA").last_month.income() * 1000 + 1'000'000};
    st.countries.at("FRA").credit_until = st.today + 3650;
    for (int i = 0; i < 6; ++i) sim::update_currencies(st, r);
    const sim::Currency& fra = *sim::currency_of(st, "FRA");
    EXPECT_LT(fra.rate_micro, fra.intrinsic_micro);
    EXPECT_GT(fra.price_level, 1000) << "prices rise in a currency that loses value";
    EXPECT_LE(fra.price_level, sim::muldiv(1000, fra.intrinsic_micro, fra.rate_micro)) << "with a lag";
    EXPECT_EQ(sim::currency_of(st, "VEN")->price_level, 1000);
}

// 11. A payment between currencies: debited in the payer's, credited in the payee's.
TEST(Goods, PaymentsBetweenCurrenciesUseTheRates) {
    const auto r = goods_rules();
    auto s = tiny(r);
    sim::GameState& st = s.state();
    const std::string cb = st.countries.at("BBB").currency;
    st.currencies.at(cb).rate_micro = 500'000;  // one unit of BBB's is worth half a d.c.
    st.countries.at("AAA").treasury = 1000 * sim::kDucat;
    st.countries.at("BBB").treasury = 1000 * sim::kDucat;
    ASSERT_TRUE(sim::pay(st, "AAA", "BBB", {100 * sim::kDucat, st.countries.at("AAA").currency}).ok);
    EXPECT_EQ(st.countries.at("AAA").treasury, 900 * sim::kDucat);
    EXPECT_EQ(st.countries.at("BBB").treasury, 1200 * sim::kDucat) << "100 d.c. are 200 of BBB's units";
    ASSERT_TRUE(sim::pay(st, "BBB", "AAA", {100 * sim::kDucat, cb}).ok);
    EXPECT_EQ(st.countries.at("BBB").treasury, 1100 * sim::kDucat);
    EXPECT_EQ(st.countries.at("AAA").treasury, 950 * sim::kDucat) << "100 of BBB's units are 50 d.c.";
    EXPECT_FALSE(sim::pay(st, "AAA", "BBB", {10'000 * sim::kDucat, st.countries.at("AAA").currency}).ok) << "no money, no payment";
    EXPECT_EQ(st.countries.at("AAA").treasury, 950 * sim::kDucat);
}

// 12-13. A market month: goods move, the buyer pays in its currency, the seller is paid
// in its own, at the rates; the market creates no money.
TEST(Goods, TradeMovesGoodsAndMoneyWithoutCreatingEither) {
    const auto r = dear_salt();
    auto s = tiny(r);
    sim::GameState& st = s.state();
    const std::string ca = st.countries.at("AAA").currency, cb = st.countries.at("BBB").currency;
    st.currencies.at(cb).rate_micro = st.currencies.at(cb).intrinsic_micro = 500'000;  // kept by the yearly update
    // P0.3.2: the provinces' people buy, with their private economy's money.
    st.countries.at("AAA").private_money = 1000 * sim::kDucat;
    st.countries.at("BBB").private_money = 100'000 * sim::kDucat;
    st.province_goods["a1"].goods["salt"].stock = 10 * sim::kUnit;
    s.advance(31);
    const sim::GoodFlow& b1 = st.province_goods.at("b1").goods.at("salt");
    const sim::Quantity sold = st.province_goods.at("a1").goods.at("salt").sold + st.province_goods.at("a2").goods.at("salt").sold;
    EXPECT_GT(b1.bought, 0);
    // The coast sells to the inland of both states: a2 (AAA, no money moves) and b1 (BBB).
    EXPECT_EQ(b1.bought + st.province_goods.at("a2").goods.at("salt").bought, sold);
    EXPECT_EQ(b1.unmet, 0) << "the coast had salt for the inland";
    ASSERT_EQ(st.markets.at("mkt_a1").currency, ca) << "the market quotes in the currency of the state with most development";
    // What BBB paid in the market's currency, from the price of the month.
    const sim::CountryEconomy& ea = st.countries.at("AAA");
    const sim::CountryEconomy& eb = st.countries.at("BBB");
    EXPECT_GT(ea.trade_balance, 0);
    EXPECT_LT(eb.trade_balance, 0);
    EXPECT_EQ(-eb.trade_balance, 2 * ea.trade_balance) << "BBB pays twice as many of its units as AAA receives of its own";
    // In d.c. the two sides balance (one thousandth of rounding at most).
    EXPECT_LE(std::abs(sim::to_account(st, "AAA", ea.trade_balance) + sim::to_account(st, "BBB", eb.trade_balance)), 1);
    // An economy that cannot pay buys less, and never more than it has; the treasury does not pay for it.
    auto poor = tiny(r);
    poor.state().countries.at("BBB").private_money = sim::kDucat;
    poor.state().countries.at("BBB").treasury = 100'000 * sim::kDucat;
    poor.state().province_goods["a1"].goods["salt"].stock = 10 * sim::kUnit;
    poor.advance(31);
    const sim::GoodFlow& pb = poor.state().province_goods.at("b1").goods.at("salt");
    EXPECT_LT(pb.bought, b1.bought);
    EXPECT_GT(pb.unmet, 0);
    EXPECT_GE(poor.state().countries.at("BBB").private_money, 0) << "never more than it has";
}

// 13. Over a year of the 1444 world, trade only moves money between states.
TEST(Goods, MarketsCreateNoMoney) {
    auto s = game_1444(true, false);
    int states = 0;
    for (int m = 0; m < 12; ++m) {
        const int month = static_cast<int>(s.state().months_run);
        while (static_cast<int>(s.state().months_run) == month) s.advance(1);
        sim::Money net = 0;
        states = 0;
        for (const auto& [tag, c] : s.state().countries) {
            net += sim::to_account(s.state(), tag, c.trade_balance);
            states += c.trade_balance != 0 ? 1 : 0;
        }
        // Each settlement converts once (half a thousandth) and each balance is read back in d.c. (half again).
        EXPECT_LE(std::abs(net), 2 * states) << "month " << m << ": rounding only";
    }
    EXPECT_GT(states, 0) << "states trade";
}

// 14. The same campaign gives the same markets; the order of the provinces does not matter.
TEST(Goods, DeterministicAndIndependentOfOrder) {
    auto a = game_1444(true, true), b = game_1444(true, true);
    a.advance(365);
    b.advance(365);
    EXPECT_EQ(a.checksum(), b.checksum());
    const auto r = dear_salt();
    auto x = tiny(r, {{"a1", "a2", "b1"}});
    auto y = tiny(r, {{"b1", "a2", "a1"}});
    for (sim::Simulation* t : {&x, &y}) {
        t->state().countries.at("BBB").treasury = 100'000 * sim::kDucat;
        t->state().province_goods["a1"].goods["salt"].stock = 10 * sim::kUnit;
        t->state().province_goods["a2"].goods["salt"].stock = 7 * sim::kUnit;
    }
    x.advance(200);
    y.advance(200);
    EXPECT_EQ(x.checksum(), y.checksum());
    EXPECT_EQ(x.state().province_goods.at("a2").goods.at("salt").sold, y.state().province_goods.at("a2").goods.at("salt").sold);
}

// 15. Save and load keep goods and markets; a format 10 save gets them built.
TEST(Goods, SaveLoadAndMigration) {
    auto s = game_1444(true, true);
    s.advance(100);
    const auto dir = test::temp_dir("goods_save");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "g.json", error)) << error;
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "g.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    install(*back, true, true);
    EXPECT_EQ(back->checksum(), s.checksum());
    EXPECT_EQ(back->state().markets.size(), s.state().markets.size());
    for (const auto& [id, p] : s.state().province_goods)
        for (const auto& [g, f] : p.goods) {
            const sim::GoodFlow& h = back->state().province_goods.at(id).goods.at(g);
            ASSERT_EQ(h.stock, f.stock);
            ASSERT_EQ(h.unmet, f.unmet);
        }
    s.advance(200);
    back->advance(200);
    EXPECT_EQ(back->checksum(), s.checksum()) << "no divergence after loading";

    auto old = game_1444(false, true);
    old.advance(50);
    ASSERT_TRUE(sim::write_save(old, {}, dir / "old.json", error)) << error;
    nlohmann::json root;
    {
        std::ifstream in(dir / "old.json");
        root = nlohmann::json::parse(in);
    }
    root["meta"]["format"] = 10;
    root["state"].erase("goods");
    for (auto& [id, p] : root["state"]["economy"]["provinces"].items()) p.erase(2);
    for (auto& [tag, c] : root["state"]["economy"]["countries"].items()) c.erase("trade_balance");
    std::ofstream(dir / "old.json") << root.dump();
    auto migrated = sim::load_save(dir / "old.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(migrated.has_value()) << error;
    EXPECT_EQ(migrated->checksum(), old.checksum()) << "format 10 reads as it was";
    install(*migrated, true, true);
    EXPECT_FALSE(migrated->state().markets.empty());
    auto fresh = game_1444(true, true);
    EXPECT_EQ(migrated->state().markets.size(), fresh.state().markets.size()) << "the same markets as a new game";
    migrated->advance(60);
    for (const auto& [id, p] : migrated->state().province_goods)
        for (const auto& [g, f] : p.goods) ASSERT_GE(f.stock, 0);
}

// 16. The economy as before: without markets nothing changes; with them a shortage
// costs income and the states stay solvent.
TEST(Goods, PreexistingEconomyStillWorks) {
    const auto er = economy_rules();
    auto plain = game_1444(false, true);
    for (const auto& [id, p] : plain.state().provinces) EXPECT_EQ(p.supply_permille, 1000);
    auto s = game_1444(true, true);
    sim::GameState& st = s.state();
    const sim::Ledger before = sim::forecast(st, er, "VEN");
    for (const auto& [id, p] : st.campaign.provinces)
        if (p.owner == "VEN") st.provinces.at(id).supply_permille = 700;
    const sim::Ledger after = sim::forecast(st, er, "VEN");
    EXPECT_LT(after.tax, before.tax);
    EXPECT_LT(after.production, before.production);
    for (const auto& [id, p] : st.campaign.provinces)
        if (p.owner == "VEN") st.provinces.at(id).supply_permille = 1000;
    plain.advance(365 * 5);
    s.advance(365 * 5);
    int alive = 0, short_of_grain = 0;
    sim::Money with = 0, without = 0, uncollected = 0;
    for (const auto& [tag, c] : st.countries) {
        if (sim::provinces_held(st, tag) == 0) continue;
        ++alive;
        EXPECT_GE(c.treasury, 0) << tag;
        // What shortages of goods do to the income: the income due (taxes and production). The taxes
        // the people could not pay (P0.3.3) are a matter of their money, measured apart.
        with += sim::to_account(st, tag, c.last_month.tax + c.last_month.production);
        uncollected += c.last_month.uncollected;
        without += sim::to_account(plain.state(), tag, plain.state().countries.at(tag).last_month.income());
    }
    for (const auto& [id, p] : st.provinces) short_of_grain += p.supply_permille < 1000 ? 1 : 0;
    EXPECT_GT(alive, 250);
    EXPECT_GT(with, without * 9 / 10) << "goods cost at most a tenth of the world's income";
    RecordProperty("provinces_short_of_grain", short_of_grain);
    RecordProperty("income_with_permille", static_cast<int>(with * 1000 / std::max<sim::Money>(1, without)));
    RecordProperty("taxes_uncollected_permille_of_income", static_cast<int>(uncollected * 1000 / std::max<sim::Money>(1, with)));
    EXPECT_GT(total_account(st), 0);
}

// 17. A month of the markets of the whole world is cheap.
TEST(Goods, PerformanceOnTheWholeWorld) {
    auto s = game_1444(true, false);
    const auto r = goods_rules();
    EXPECT_GT(s.state().province_goods.size(), 2500u);
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 24; ++i) sim::markets_month(s.state(), r);
    const double month_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 24.0;
    RecordProperty("markets_month_us", static_cast<int>(month_ms * 1000));
    EXPECT_LT(month_ms, 50.0) << month_ms << " ms for a month of every market";
    auto plain = game_1444(false, true), with = game_1444(true, true);
    const auto a0 = std::chrono::steady_clock::now();
    plain.advance(365);
    const auto a1 = std::chrono::steady_clock::now();
    with.advance(365);
    const auto a2 = std::chrono::steady_clock::now();
    const double without_ms = std::chrono::duration<double, std::milli>(a1 - a0).count(), with_ms = std::chrono::duration<double, std::milli>(a2 - a1).count();
    RecordProperty("year_without_goods_ms", static_cast<int>(without_ms));
    RecordProperty("year_with_goods_ms", static_cast<int>(with_ms));
    EXPECT_LT(with_ms, without_ms + 12 * 50.0) << without_ms << " ms without, " << with_ms << " ms with";
}

// 2.5. A documented gold:silver ratio would give a silver currency its rate; none is in the data.
TEST(Goods, SilverCurrenciesNeedADocumentedRatio) {
    auto r = currency_rules();
    EXPECT_TRUE(r.metal_ratios.empty()) << "no verified ratio for 1444 was found";
    for (auto& e : r.catalog)
        if (e.tag == "OTT") e.valuation = "metal";
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    ASSERT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    {
        sim::Simulation s(world::Campaign(*c), setup);
        sim::install_economy(s, economy_rules(), nullptr);
        sim::install_currencies(s, r);
        const sim::Currency& ott = *sim::currency_of(s.state(), "OTT");
        EXPECT_EQ(ott.rate_micro, sim::kRateOne) << "without a ratio: conventional";
        EXPECT_EQ(ott.valuation, "conventional");
    }
    // A hypothetical ratio, for this test only (not a historical value): 850 mg of silver at 10:1.
    r.metal_ratios.push_back({10'000, 1400, 1500, {"OTT"}, "test", "test", "test"});
    sim::Simulation s(world::Campaign(*c), setup);
    sim::install_economy(s, economy_rules(), nullptr);
    sim::install_currencies(s, r);
    EXPECT_EQ(sim::currency_of(s.state(), "OTT")->rate_micro, sim::muldiv(85, sim::kRateOne, 3526));
    EXPECT_EQ(sim::currency_of(s.state(), "VEN")->rate_micro, sim::kRateOne) << "gold is untouched";
}
