// P1.3.3, the merchants' cash (docs/merchants.md, "Cassa e arrotondamenti"): an actor never pays more
// than its cash, a free trade is made only if it earns more than it pays (every rounding up counted),
// an operation is made in full or not at all, and the money of a trade is conserved. The case of 1472
// (seed 1444): a house with little cash, a market of many selling lots, several buyer states with import
// duties: every lot of every deal rounded its purchase and its duty up, and the actor ended below zero.

#include <gtest/gtest.h>

#include <algorithm>
#include <limits>
#include <map>
#include <set>

#include "sim/currency.hpp"
#include "sim/economy.hpp"
#include "sim/goods.hpp"
#include "sim/merchants.hpp"
#include "sim/policy.hpp"
#include "sim/trade.hpp"
#include "test_support.hpp"

using namespace aeternum;

namespace {

template <class T, class F>
T rules_of(const char* file, F load) {
    geo::IssueLog log;
    auto r = load(test::source_dir() / "data/rules" / file, log);
    EXPECT_TRUE(r.has_value()) << file;
    return r ? *r : T{};
}

struct Net {
    sim::GoodsRules gr = rules_of<sim::GoodsRules>("goods.json", sim::load_goods_rules);
    sim::TradeRules tr = rules_of<sim::TradeRules>("trade.json", sim::load_trade_rules);
    sim::MerchantRules mr = rules_of<sim::MerchantRules>("merchants.json", sim::load_merchant_rules);
    sim::PolicyRules pr = [] {
        auto r = rules_of<sim::PolicyRules>("trade_policy.json", sim::load_policy_rules);
        r.ai_low_treasury_months = 0;  // the January review would undo the duties set here
        r.ai_high_treasury_months = 1'000'000'000;
        return r;
    }();
};

std::string lower(std::string t) {
    for (char& ch : t) ch = static_cast<char>(ch - 'A' + 'a');
    return t;
}

// Two markets joined by land: `sellers` (coastal: they make salt) in one, `buyers` in the other;
// every state one province; merchants with `capital` each.
sim::Simulation two_markets(const Net& n, const std::vector<std::string>& sellers, const std::vector<std::string>& buyers, sim::Money capital, int km = 300) {
    world::Campaign c;
    c.start_date = "1444-01-01";
    std::vector<std::vector<std::string>> groups(2);
    for (const auto& [list, g] : {std::pair{&sellers, 0}, std::pair{&buyers, 1}})
        for (const std::string& t : *list) {
            world::Nation nation;
            nation.tag = t;
            nation.name = "Stato " + t;
            c.nations.push_back(nation);
            c.provinces[lower(t)].owner = t;
            groups[static_cast<std::size_t>(g)].push_back(lower(t));
        }
    sim::Setup setup;
    setup.scenario = "test";
    sim::Simulation s(std::move(c), setup);
    sim::install_economy(s, rules_of<sim::EconomyRules>("economy.json", sim::load_economy_rules), nullptr);
    for (auto& [id, p] : s.state().provinces) {
        p.development = 10;
        p.coastal = std::find(sellers.begin(), sellers.end(), [&] { std::string t = id; for (char& ch : t) ch = static_cast<char>(ch - 'a' + 'A'); return t; }()) != sellers.end();
    }
    sim::install_currencies(s, rules_of<sim::CurrencyRules>("currencies.json", sim::load_currency_rules));
    sim::build_markets(s.state(), n.gr, groups);
    const std::string a = s.state().markets.begin()->first, b = std::next(s.state().markets.begin())->first;
    sim::TradeLink link;
    link.id = "lnk_" + a + "_" + b + "_land";
    link.a = a;
    link.b = b;
    link.mode = "land";
    link.km = km;
    link.cost_micro = n.tr.land.cost_per_link_micro + n.tr.land.cost_per_100km_micro * km / 100;
    link.capacity = n.tr.land.capacity;
    s.state().trade_links[link.id] = link;
    sim::install_goods(s, n.gr, nullptr, &n.tr, &n.mr, &n.pr);
    sim::install_merchants(s, n.mr, n.gr, n.tr);
    sim::install_policy(s, n.pr, n.gr);
    for (auto& [tag, ce] : s.state().countries) ce.treasury = 100'000 * sim::kDucat;
    for (auto& [id, m] : s.state().merchants) m.capital = capital;
    for (const std::string& t : sellers) s.state().province_goods[lower(t)].goods["salt"].stock = 40 * sim::kUnit;
    return s;
}

void month(sim::Simulation& s) {
    const auto m = s.state().months_run;
    while (s.state().months_run == m) s.advance(1);
}

// The month's books of the trade: what the states sold, bought and collected against the merchants'
// margins, in d.c.: zero when no money is made or lost by the trade itself.
sim::Money books(const sim::GameState& s) {
    sim::Money states = 0, actors = 0;
    for (const auto& [tag, c] : s.countries) states += sim::to_account(s, tag, c.trade_balance) + sim::to_account(s, tag, c.customs);
    for (const auto& [id, m] : s.merchants) actors += m.month.sold - m.month.bought - m.month.transport - m.month.duties;
    return states + actors;
}

sim::Money least_capital(const sim::GameState& s) {
    sim::Money least = std::numeric_limits<sim::Money>::max();
    for (const auto& [id, m] : s.merchants) least = std::min(least, m.capital);
    return least;
}

std::int64_t diagnostic(const sim::GameState& s, const char* kind) {
    const auto it = s.ai_diagnostics.find(kind);
    return it == s.ai_diagnostics.end() ? 0 : it->second;
}

const std::vector<std::string> kSellers = {"SAA", "SAB", "SAC", "SAD", "SAE", "SAF", "SAG"};
const std::vector<std::string> kBuyers = {"BAA", "BAB", "BAC", "BAD", "BAE"};

}  // namespace

// Enough cash: the trade is made, the actors earn, and every ducat-thousandth is accounted for.
TEST(MerchantCash, WithEnoughCashTheTradeIsMadeAndBalanced) {
    Net n;
    auto s = two_markets(n, kSellers, kBuyers, 100 * sim::kDucat);
    sim::Money traded = 0;
    for (int m = 0; m < 12; ++m) {
        month(s);
        ASSERT_EQ(books(s.state()), 0) << "month " << m;
        for (const auto& [id, x] : s.state().merchants) {
            traded += x.month.bought;
            EXPECT_GE(x.month.profit(), 0) << "a free trade earns";
        }
    }
    EXPECT_GT(traded, 0);
    EXPECT_GE(least_capital(s.state()), 0);
}

// No cash: nothing is bought; a capital at zero stays at zero.
TEST(MerchantCash, WithoutCashNothingIsBought) {
    Net n;
    auto s = two_markets(n, kSellers, kBuyers, 0);
    for (int m = 0; m < 6; ++m) {
        month(s);
        for (const auto& [id, x] : s.state().merchants) {
            EXPECT_EQ(x.month.bought, 0);
            EXPECT_EQ(x.capital, 0);
        }
    }
}

// The case of 1472: many lots, several buyer states each with an import duty (one deal each), little
// cash. Whatever the cash, no actor ever pays more than it has, no free trade loses, the books
// balance; the operations the cash could not pay or the roundings would have made a loss are left.
TEST(MerchantCash, ManyLotsManyBuyerStatesAndDutiesNeverOverspend) {
    Net n;
    for (const sim::Money cash : {sim::Money{20}, sim::Money{77}, sim::Money{300}, sim::Money{2'000}, sim::Money{20'000}}) {
        SCOPED_TRACE(cash);
        auto s = two_markets(n, kSellers, kBuyers, cash, 600);
        for (const std::string& b : kBuyers) ASSERT_TRUE(sim::set_tariff(s.state(), n.pr, b, "import", n.pr.max_tariff_permille).ok);
        for (int m = 0; m < 18; ++m) {
            month(s);
            ASSERT_GE(least_capital(s.state()), 0) << "month " << m << ": a merchant spent money it did not have";
            ASSERT_EQ(books(s.state()), 0) << "month " << m;
            for (const auto& [id, x] : s.state().merchants) ASSERT_GE(x.month.profit(), 0) << "month " << m << ": a free trade at a loss";
        }
    }
}

// Transport: paid out of the cash with the goods; the carriers' share goes to the selling states.
TEST(MerchantCash, TransportIsPaidOutOfTheCash) {
    Net n;
    auto near = two_markets(n, {"SAA"}, {"BAA"}, 50 * sim::kDucat, 100);
    auto far = two_markets(n, {"SAA"}, {"BAA"}, 50 * sim::kDucat, 900);
    sim::Money carriage_near = 0, carriage_far = 0, bought_near = 0, bought_far = 0;
    for (int m = 0; m < 12; ++m) {
        month(near);
        month(far);
        for (const auto& [id, x] : near.state().merchants) {
            carriage_near += x.month.transport;
            bought_near += x.month.bought;
        }
        for (const auto& [id, x] : far.state().merchants) {
            carriage_far += x.month.transport;
            bought_far += x.month.bought;
        }
        ASSERT_EQ(books(far.state()), 0);
        ASSERT_GE(least_capital(far.state()), 0);
    }
    ASSERT_GT(bought_far, 0);
    EXPECT_GT(carriage_far, 0);
    ASSERT_GT(bought_near, 0);
    EXPECT_GT(carriage_far * bought_near, carriage_near * bought_far) << "farther, dearer carriage for the same goods";
}

// Several operations of one actor in the same month, buying and selling, with duties: the cash is
// what is left after each, and it never goes below zero; the counts of the guard are diagnostics.
TEST(MerchantCash, SeveralOperationsInOneMonth) {
    Net n;
    n.mr.max_operations = 12;
    auto s = two_markets(n, kSellers, kBuyers, 500, 400);
    // Two goods to carry: salt, and grain where the sellers have plenty.
    for (const std::string& t : kSellers) s.state().province_goods[lower(t)].goods["grain"].stock = 400 * sim::kUnit;
    for (const std::string& b : kBuyers) ASSERT_TRUE(sim::set_tariff(s.state(), n.pr, b, "import", n.pr.max_tariff_permille / 2).ok);
    int busy = 0;
    for (int m = 0; m < 12; ++m) {
        month(s);
        int operations = 0;
        for (const auto& [id, x] : s.state().merchants) operations += x.month.operations;
        busy += operations > 1 ? 1 : 0;
        ASSERT_GE(least_capital(s.state()), 0);
        ASSERT_EQ(books(s.state()), 0);
    }
    EXPECT_GT(busy + diagnostic(s.state(), "merchant_operations_unpaid") + diagnostic(s.state(), "merchant_operations_at_a_loss"), 0)
        << "the actors traded several times a month, or the guard left operations it could not pay";
}

// Roundings between currencies: what a capital can pay, converted back, is never more than the capital.
TEST(MerchantCash, SpendableCashNeverExceedsTheCapital) {
    Net n;
    auto s = two_markets(n, kSellers, kBuyers, 100);
    const sim::GameState& st = s.state();
    ASSERT_FALSE(st.currencies.empty());
    int checked = 0;
    for (const auto& [id, cur] : st.currencies)
        for (sim::Money capital : {sim::Money{0}, sim::Money{1}, sim::Money{3}, sim::Money{35}, sim::Money{77}, sim::Money{999}, sim::Money{123'457}}) {
            const sim::Money cash = sim::spendable(st, id, capital);
            ASSERT_GE(cash, 0);
            const auto back = sim::convert(st, {cash, ""}, id);
            ASSERT_TRUE(back.has_value());
            EXPECT_LE(back->value, capital) << id << " " << capital;
            // Spending it all leaves the capital at zero or above (the conversion is symmetric).
            const auto spent = sim::convert(st, {-cash, ""}, id);
            EXPECT_GE(capital + spent->value, 0) << id << " " << capital;
            ++checked;
        }
    EXPECT_GT(checked, 0);
}

// Buying and selling at once: goods go both ways between the markets (salt one way, the other's
// surplus back); both directions keep the books and the cash.
TEST(MerchantCash, BuyingAndSellingAtOnce) {
    Net n;
    auto s = two_markets(n, {"SAA", "SAB"}, {"BAA", "BAB"}, 30 * sim::kDucat, 300);
    for (const std::string& b : {"BAA", "BAB"}) s.state().province_goods[lower(b)].goods["grain"].stock = 200 * sim::kUnit;
    for (int m = 0; m < 12; ++m) {
        month(s);
        ASSERT_GE(least_capital(s.state()), 0);
        ASSERT_EQ(books(s.state()), 0);
    }
}
