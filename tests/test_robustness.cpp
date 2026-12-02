// Numerical robustness and the integrity of saved games (P0.3.5,
// docs/audit/ECONOMY_REBALANCING_REPORT.md): values at the limits of the integer types,
// quantities at zero, repeated conversions, recurring interest, rule files with values that are
// not numbers, corrupted or incomplete saves refused with a reason, a long campaign saved and
// resumed exactly, and the invariants of the state month after month.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <sstream>

#include <nlohmann/json.hpp>

#include "sim/ai.hpp"
#include "sim/crises.hpp"
#include "sim/currency.hpp"
#include "sim/economy.hpp"
#include "sim/goods.hpp"
#include "sim/invariants.hpp"
#include "sim/merchants.hpp"
#include "sim/policy.hpp"
#include "sim/save.hpp"
#include "sim/trade.hpp"
#include "save_test_support.hpp"
#include "test_support.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;
using nlohmann::json;

namespace {

constexpr sim::Money kMax = std::numeric_limits<sim::Money>::max(), kMin = std::numeric_limits<sim::Money>::min();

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

// The economy as the game installs it (no armies: they need no saving help here).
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

sim::Simulation world_1444() {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    sim::Simulation s(std::move(*c), setup);
    sim::schedule_documented_events(s);
    install(s);
    return s;
}

void months(sim::Simulation& s, int n) {
    for (int i = 0; i < n; ++i) {
        const auto m = s.state().months_run;
        while (s.state().months_run == m) s.advance(1);
    }
}

json read(const std::filesystem::path& file) {
    std::ifstream in(file);
    return json::parse(in);
}
void write(const std::filesystem::path& file, const json& j) { std::ofstream(file) << j.dump(); }

// A valid save of the world after a few months, written once for the tests that break it.
const std::filesystem::path& valid_save() {
    static const std::filesystem::path file = [] {
        auto s = world_1444();
        months(s, 3);
        const auto dir = test::temp_dir("robustness_saves");
        std::string error;
        EXPECT_TRUE(sim::write_save(s, {}, dir / "valid.json", error)) << error;
        return dir / "valid.json";
    }();
    return file;
}

std::optional<sim::Simulation> load(const std::filesystem::path& file, std::string& error) {
    std::vector<std::string> warnings;
    return sim::load_save(file, test::source_dir(), error, warnings);
}

}  // namespace

// muldiv and the conversions at the limits of int64: they saturate, never wrap; a zero divisor
// saturates in the sign of the dividend; rounding is to the nearest, symmetric around zero.
TEST(Robustness, ArithmeticAtTheLimitsSaturates) {
    EXPECT_EQ(sim::muldiv(kMax, 2, 1), kMax);
    EXPECT_EQ(sim::muldiv(kMin, 2, 1), kMin);
    EXPECT_EQ(sim::muldiv(kMax, kMax, 1), kMax);
    EXPECT_EQ(sim::muldiv(-5, kMax, 1), kMin);
    EXPECT_EQ(sim::muldiv(7, 1, 0), kMax);
    EXPECT_EQ(sim::muldiv(-7, 1, 0), kMin);
    EXPECT_EQ(sim::muldiv(kMax, 1, 1), kMax);
    EXPECT_EQ(sim::muldiv(kMin, 1, 1), kMin);
    EXPECT_EQ(sim::muldiv(5, 1, 2), 3);
    EXPECT_EQ(sim::muldiv(-5, 1, 2), -3);
    EXPECT_EQ(sim::muldiv(4, 1, 2), 2);
    // Goods: a price times a quantity at the limits saturates instead of being cut.
    EXPECT_EQ(sim::cost_of(kMax, kMax), kMax);
    EXPECT_EQ(sim::value_of(kMax, kMax), kMax);
    EXPECT_EQ(sim::cost_of(0, 1'000'000), 0);
    EXPECT_EQ(sim::cost_of(1, 0), 0);
    EXPECT_EQ(sim::value_of(0, kMax), 0);
    EXPECT_EQ(sim::cost_of(1, 1), 1) << "a thousandth of a unit at a millionth: rounded up to a thousandth";
    EXPECT_EQ(sim::value_of(1, 1), 0);
    // Interest on a debt at the limit: saturated, positive, no undefined overflow (it was a plain
    // int64 product before P0.3.5).
    const auto er = economy_rules();
    const sim::Money interest = sim::monthly_interest(er, kMax);
    EXPECT_GT(interest, 0);
    EXPECT_LE(interest, kMax);
    EXPECT_EQ(sim::monthly_interest(er, 0), 0);
    EXPECT_EQ(sim::monthly_interest(er, 12'000), 12'000 * er.interest_yearly_permille / 1000 / 12);
}

// Converting back and forth between two currencies far apart never drifts more than the
// rounding of each conversion, and never grows: no amplification over thousands of payments.
TEST(Robustness, RepeatedConversionsDoNotDrift) {
    auto s = world_1444();
    sim::GameState& st = s.state();
    ASSERT_GE(st.currencies.size(), 2u);
    // The dearest and the cheapest currency.
    std::string dear, cheap;
    for (const auto& [id, c] : st.currencies) {
        if (dear.empty() || c.rate_micro > st.currencies.at(dear).rate_micro) dear = id;
        if (cheap.empty() || c.rate_micro < st.currencies.at(cheap).rate_micro) cheap = id;
    }
    ASSERT_NE(dear, cheap);
    for (const sim::Money start : {sim::Money{1}, sim::Money{999}, sim::Money{123'456'789}, sim::Money{1} << 50}) {
        sim::Money v = start;
        for (int i = 0; i < 5000; ++i) {
            const auto there = sim::convert(st, {v, dear}, cheap);
            ASSERT_TRUE(there.has_value());
            const auto back = sim::convert(st, *there, dear);
            ASSERT_TRUE(back.has_value());
            v = back->value;
        }
        // Each way rounds to the nearest unit: the first round trip moves the value by at most one
        // thousandth of the dearer currency; after it the value is a fixed point.
        const sim::Money once = sim::convert(st, *sim::convert(st, {start, dear}, cheap), dear)->value;
        EXPECT_EQ(v, once) << start << ": later round trips change nothing";
        EXPECT_LE(std::abs(once - start), 1) << start;
    }
}

// Interest every month for a century on a large debt stays exact and finite; zero development and
// zero quantities do not break the markets.
TEST(Robustness, RecurringCalculationsAndZeroQuantities) {
    const auto er = economy_rules();
    sim::Money paid = 0;
    const sim::Money debt = 1'000'000'000 * sim::kDucat;
    for (int m = 0; m < 1200; ++m) paid += sim::monthly_interest(er, debt);
    EXPECT_EQ(paid, 1200 * sim::monthly_interest(er, debt));
    EXPECT_GT(paid, 0);
    // A world of provinces with no development at all.
    const auto gr = goods_rules();
    world::Campaign c;
    c.start_date = "1444-01-01";
    world::Nation n;
    n.tag = "AAA";
    n.name = "AAA";
    c.nations = {n};
    c.provinces["a1"].owner = "AAA";
    c.provinces["a2"].owner = "AAA";
    sim::Setup setup;
    setup.scenario = "test";
    sim::Simulation s(std::move(c), setup);
    sim::install_economy(s, er, nullptr);
    for (auto& [id, p] : s.state().provinces) p.development = 0;
    sim::build_markets(s.state(), gr, {{"a1", "a2"}});
    sim::install_goods(s, gr, nullptr);
    EXPECT_EQ(sim::expected_purchases(s.state(), gr, "AAA"), 0);
    sim::InvariantMonitor monitor(s.state());
    for (int d = 0; d < 400; ++d) {
        s.advance(1);
        for (const std::string& v : monitor.observe(s.state())) ADD_FAILURE() << v;
    }
    EXPECT_GT(monitor.months_checked(), 12);
    for (const auto& [g, mg] : s.state().markets.at("mkt_a1").goods) EXPECT_GT(mg.price_micro, 0) << g;
}

// A rule file with a value that is not a usable number is refused where it is loaded, with the
// value in the message, instead of being rounded into an arbitrary integer.
TEST(Robustness, RuleValuesThatAreNotNumbersAreRefused) {
    std::ifstream in(test::source_dir() / "data/rules/economy.json");
    json j = json::parse(in);
    const auto dir = test::temp_dir("robustness_rules");
    for (const double bad : {1e300, -1e300, 1e17}) {
        j["income"]["tax_per_development_yearly"] = bad;
        write(dir / "economy.json", j);
        geo::IssueLog log;
        EXPECT_FALSE(sim::load_economy_rules(dir / "economy.json", log).has_value()) << bad;
        ASSERT_FALSE(log.items().empty());
        EXPECT_NE(log.items().front().message.find("valore numerico non valido"), std::string::npos) << log.items().front().message;
    }
    std::ifstream gin(test::source_dir() / "data/rules/goods.json");
    json g = json::parse(gin);
    g["markets"]["private_economy"]["market_dues"] = 3e9;  // beyond an int of thousandths
    write(dir / "goods.json", g);
    geo::IssueLog log;
    EXPECT_FALSE(sim::load_goods_rules(dir / "goods.json", log).has_value());
}

// Saved games: a valid one loads and passes every invariant; every kind of damage is refused
// with a reason, never loaded with a repaired value.
TEST(Robustness, BrokenSavesAreRefusedWithAReason) {
    std::string error;
    {
        auto ok = load(valid_save(), error);
        ASSERT_TRUE(ok.has_value()) << error;
        EXPECT_TRUE(sim::check_invariants(ok->state()).empty());
    }
    const json valid = read(valid_save());
    const auto dir = valid_save().parent_path();
    const std::string tag = valid["state"]["economy"]["countries"].begin().key();
    const std::string currency = valid["state"]["economy"]["currencies"].begin().key();
    const std::string province = valid["state"]["goods"]["provinces"].begin().key();
    const std::string good = valid["state"]["goods"]["provinces"][province]["goods"].begin().key();
    const std::string market = valid["state"]["goods"]["markets"].begin().key();
    const std::string mgood = valid["state"]["goods"]["markets"][market]["goods"].begin().key();
    struct Case {
        const char* name;
        std::function<void(json&)> damage;
        const char* expect;  // a piece of the error
    };
    const std::vector<Case> cases = {
        {"private money negative", [&](json& j) { j["state"]["economy"]["countries"][tag]["private_money"] = -5; }, "economia privata negativo"},
        {"rate zero", [&](json& j) { j["state"]["economy"]["currencies"][currency]["rate_micro"] = 0; }, "cambio non positivo"},
        {"rate negative", [&](json& j) { j["state"]["economy"]["currencies"][currency]["rate_micro"] = -1000; }, "cambio non positivo"},
        {"unknown currency", [&](json& j) { j["state"]["economy"]["countries"][tag]["currency"] = "cur_NOPE"; }, "valuta inesistente"},
        {"stock negative", [&](json& j) { j["state"]["goods"]["provinces"][province]["goods"][good][0] = -1; }, "scorta negativo"},
        {"price zero", [&](json& j) { j["state"]["goods"]["markets"][market]["goods"][mgood][0] = 0; }, "prezzo non positivo"},
        {"treasury at the limit", [&](json& j) { j["state"]["economy"]["countries"][tag]["treasury"] = kMax; }, "al limite di int64"},
        {"text for a number", [&](json& j) { j["state"]["economy"]["countries"][tag]["treasury"] = "molto"; }, "danneggiato"},
        {"supply above 1000", [&](json& j) { j["state"]["economy"]["provinces"][province][2] = 5000; }, "approvvigionamento"},
    };
    for (const Case& c : cases) {
        json j = valid;
        c.damage(j);
        test::reseal_save(j);  // phase 2.13: the damage reaches the invariants, past the integrity check
        write(dir / "broken.json", j);
        error.clear();
        EXPECT_FALSE(load(dir / "broken.json", error).has_value()) << c.name;
        EXPECT_NE(error.find(c.expect), std::string::npos) << c.name << ": " << error;
    }
    // A truncated file, an empty one, and one that is not a save.
    std::ifstream in(valid_save());
    std::stringstream text;
    text << in.rdbuf();
    const std::string full = text.str();
    for (const std::string& bytes : {full.substr(0, full.size() / 2), std::string{}, std::string{"{\"hello\": 1}"}}) {
        std::ofstream(dir / "cut.json") << bytes;
        error.clear();
        EXPECT_FALSE(load(dir / "cut.json", error).has_value());
        EXPECT_FALSE(error.empty());
    }
}

// A campaign saved after a year and resumed for another year, with every system installed again
// as the game does, ends exactly where the same campaign without a pause ends: checksum, every
// treasury, private account and merchant capital, every stock.
TEST(Robustness, SavedAndResumedCampaignEndsTheSame) {
    auto straight = world_1444(), paused = world_1444();
    months(straight, 12);
    months(paused, 12);
    const auto dir = test::temp_dir("robustness_resume");
    std::string error;
    ASSERT_TRUE(sim::write_save(paused, {}, dir / "year.json", error)) << error;
    std::vector<std::string> warnings;
    auto resumed = sim::load_save(dir / "year.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(resumed.has_value()) << error;
    EXPECT_TRUE(warnings.empty()) << warnings.front();
    install(*resumed);
    EXPECT_EQ(resumed->checksum(), straight.checksum());
    months(straight, 12);
    months(*resumed, 12);
    EXPECT_EQ(resumed->checksum(), straight.checksum());
    const sim::GameState& a = straight.state();
    const sim::GameState& b = resumed->state();
    for (const auto& [tag, c] : a.countries) {
        EXPECT_EQ(b.countries.at(tag).treasury, c.treasury) << tag;
        EXPECT_EQ(b.countries.at(tag).private_money, c.private_money) << tag;
        EXPECT_EQ(b.countries.at(tag).last_month.uncollected, c.last_month.uncollected) << tag;
    }
    for (const auto& [id, m] : a.merchants) EXPECT_EQ(b.merchants.at(id).capital, m.capital) << id;
    for (const auto& [id, pg] : a.province_goods)
        for (const auto& [g, f] : pg.goods) EXPECT_EQ(b.province_goods.at(id).goods.at(g).stock, f.stock) << id << " " << g;
    for (const auto& [id, m] : a.markets)
        for (const auto& [g, mg] : m.goods) EXPECT_EQ(b.markets.at(id).goods.at(g).price_micro, mg.price_micro) << id << " " << g;
}

// Two years of the world: no invariant broken; and the monitor does see a broken one: a good that
// appears without a cause, a negative private account, a speed that is not a number.
TEST(Robustness, InvariantsHoldAndTheMonitorSeesWhenTheyDoNot) {
    auto s = world_1444();
    sim::InvariantMonitor monitor(s.state());
    for (int d = 0; d < 730; ++d) {
        s.advance(1);
        for (const std::string& v : monitor.observe(s.state())) ADD_FAILURE() << v;
    }
    EXPECT_EQ(monitor.violations(), 0);
    EXPECT_GE(monitor.months_checked(), 23);
    // A good from nowhere: seven units added after the monitor's picture, seen at the next close.
    sim::GameState& st = s.state();
    sim::InvariantMonitor fresh(st);
    st.province_goods.begin()->second.goods.begin()->second.stock += 7;
    bool caught = false;
    while (fresh.months_checked() == 0) {
        s.advance(1);
        for (const std::string& v : fresh.observe(st)) caught = caught || v.find("la merce non torna") != std::string::npos;
    }
    EXPECT_TRUE(caught) << "seven units out of nowhere";
    // State invariants.
    st.countries.begin()->second.private_money = -1;
    sim::Army army;
    army.id = 999'999;
    army.km_per_day = std::nan("");
    st.armies[army.id] = army;
    const auto broken = sim::check_invariants(st);
    EXPECT_TRUE(std::any_of(broken.begin(), broken.end(), [](const std::string& v) { return v.find("economia privata negativo") != std::string::npos; }));
    EXPECT_TRUE(std::any_of(broken.begin(), broken.end(), [](const std::string& v) { return v.find("velocità non valida") != std::string::npos; }));
}
