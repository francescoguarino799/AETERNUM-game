// Merchants, companies, credit and supply contracts, Trade phase 4 (docs/merchants.md):
// actors with their own capital carry the trade between markets, borrow and lend,
// deliver under contract; nothing is made or lost, embargoes and capacities hold.

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <set>

#include <nlohmann/json.hpp>

#include "sim/ai.hpp"
#include "sim/currency.hpp"
#include "sim/diplomacy.hpp"
#include "sim/economy.hpp"
#include "sim/goods.hpp"
#include "sim/merchants.hpp"
#include "sim/save.hpp"
#include "sim/trade.hpp"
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
    EXPECT_TRUE(r.has_value());
    return r ? *r : sim::GoodsRules{};
}
sim::TradeRules trade_rules() {
    geo::IssueLog log;
    auto r = sim::load_trade_rules(test::source_dir() / "data/rules/trade.json", log);
    EXPECT_TRUE(r.has_value());
    return r ? *r : sim::TradeRules{};
}
sim::MerchantRules merchant_rules() {
    geo::IssueLog log;
    auto r = sim::load_merchant_rules(test::source_dir() / "data/rules/merchants.json", log);
    EXPECT_TRUE(r.has_value()) << (log.items().empty() ? "" : log.items().front().message);
    return r ? *r : sim::MerchantRules{};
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

void install(sim::Simulation& s, bool merchants) {
    sim::install_core_rules(s);
    const auto er = economy_rules();
    sim::install_economy(s, er, &world_map());
    sim::install_currencies(s, currency_rules());
    const auto tr = trade_rules();
    const auto gr = goods_rules();
    const auto mr = merchant_rules();
    sim::install_goods(s, gr, &world_map(), &tr, merchants ? &mr : nullptr);
    if (merchants) sim::install_merchants(s, mr, gr, tr);
    sim::install_economic_ai(s, er);
}

sim::Simulation game_1444(bool merchants = true) {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    sim::Simulation s(std::move(*c), setup);
    sim::schedule_documented_events(s);
    install(s, merchants);
    return s;
}

struct LinkSpec {
    std::string a, b, mode;
    int km = 100;
    std::vector<std::uint32_t> zones{};
};

std::string province_of(const std::string& tag) {
    std::string p = tag;
    for (char& ch : p) ch = static_cast<char>(ch - 'A' + 'a');
    return p;
}

// One province per state ("AAA" holds "aaa"), one market each; given links; merchants on.
sim::Simulation network(const std::vector<std::string>& tags, const std::set<std::string>& coastal, const std::vector<LinkSpec>& links,
                        const sim::TradeRules& tr = trade_rules(), const sim::MerchantRules& mr = merchant_rules(), int development = 10) {
    const auto gr = goods_rules();
    world::Campaign c;
    c.start_date = "1444-01-01";
    std::vector<std::vector<std::string>> groups;
    for (const std::string& t : tags) {
        world::Nation n;
        n.tag = t;
        n.name = "Stato " + t;
        c.nations.push_back(n);
        c.provinces[province_of(t)].owner = t;
        groups.push_back({province_of(t)});
    }
    sim::Setup setup;
    setup.scenario = "test";
    sim::Simulation s(std::move(c), setup);
    sim::install_economy(s, economy_rules(), nullptr);
    for (auto& [id, p] : s.state().provinces) {
        p.development = development;
        p.coastal = coastal.count(id) > 0;
    }
    sim::install_currencies(s, currency_rules());
    sim::build_markets(s.state(), gr, groups);
    for (const LinkSpec& l : links) {
        const std::string a = "mkt_" + std::min(l.a, l.b), b = "mkt_" + std::max(l.a, l.b);
        const sim::TradeRules::Mode& m = l.mode == "land" ? tr.land : tr.sea;
        sim::TradeLink link;
        link.id = "lnk_" + a + "_" + b + "_" + l.mode;
        link.a = a;
        link.b = b;
        link.mode = l.mode;
        link.km = l.km;
        link.cost_micro = m.cost_per_link_micro + m.cost_per_100km_micro * l.km / 100;
        link.capacity = m.capacity;
        link.zones = l.zones;
        s.state().trade_links[link.id] = link;
    }
    sim::install_goods(s, gr, nullptr, &tr, &mr);
    sim::install_merchants(s, mr, gr, tr);
    for (auto& [tag, ce] : s.state().countries) ce.treasury = 100'000 * sim::kDucat;
    for (const std::string& p : coastal) s.state().province_goods[p].goods["salt"].stock = 40 * sim::kUnit;
    return s;
}

void month(sim::Simulation& s) {
    const auto m = s.state().months_run;
    while (s.state().months_run == m) s.advance(1);
}

sim::Merchant& house_of(sim::GameState& s, const std::string& market) {
    for (auto& [id, m] : s.merchants)
        if (m.kind == "house" && m.home == market) return m;
    throw std::runtime_error("no house in " + market);
}

sim::Quantity salt(const sim::GameState& s, const std::string& p, sim::Quantity sim::GoodFlow::*field) { return s.province_goods.at(p).goods.at("salt").*field; }

// d.c. held by every party: treasuries and merchants.
sim::Money capitals(const sim::GameState& s) {
    sim::Money t = 0;
    for (const auto& [id, m] : s.merchants) t += sim::cash_of(s, sim::party_merchant(id));
    return t;
}

void add_war(sim::GameState& s, const std::string& a, const std::string& b) { s.campaign.relations.push_back({"war", a, b, "", "game", "", ""}); }

}  // namespace

// --- merchants and companies ---------------------------------------------------------

// Houses in every market with a state, guilds where a state has enough houses; stable ids.
TEST(Merchants, ActorsAreCreatedAndIdentified) {
    const auto a = game_1444(), b = game_1444();
    const sim::GameState& s = a.state();
    ASSERT_EQ(s.merchants.size(), b.state().merchants.size());
    std::map<std::string, int> houses;
    std::set<std::string> homes;
    for (const auto& [id, m] : s.merchants) {
        EXPECT_EQ(m.id, id);
        EXPECT_EQ(b.state().merchants.at(id).name, m.name) << "the same ids for the same campaign";
        EXPECT_GE(m.capital, 0);
        EXPECT_FALSE(m.currency.empty());
        if (m.kind == "house") {
            ++houses[m.state];
            EXPECT_TRUE(homes.insert(m.home).second) << "one house per market";
            EXPECT_EQ(sim::market_owner(s, s.markets.at(m.home)), m.state);
        }
    }
    int guilds = 0;
    for (const auto& [id, m] : s.merchants)
        if (m.kind == "guild") {
            ++guilds;
            EXPECT_GE(houses[m.state], merchant_rules().guild_min_houses);
            EXPECT_EQ(static_cast<int>(m.members.size()), houses[m.state]);
        }
    EXPECT_GT(homes.size(), 50u);
    EXPECT_GT(guilds, 0);
    RecordProperty("houses", static_cast<int>(homes.size()));
    RecordProperty("guilds", guilds);
    // The state owns none: no company until a state founds one.
    for (const auto& [id, m] : s.merchants) EXPECT_NE(m.kind, "company");
}

// The trade between markets is carried by the merchants: bought cheap, sold dear.
TEST(Merchants, BuyAndSellBetweenMarkets) {
    auto s = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}});
    sim::Quantity moved = 0;
    sim::Money profit = 0;
    for (int m = 0; m < 12; ++m) {
        month(s);
        for (const auto& [id, x] : s.state().merchants) {
            moved += x.month.moved;
            profit += x.month.profit();
            if (x.month.moved > 0) {
                EXPECT_GT(x.month.bought, 0);
                EXPECT_GT(x.month.sold, x.month.bought) << "it sells dearer than it buys";
            }
        }
    }
    EXPECT_GT(moved, 0);
    EXPECT_GT(salt(s.state(), "bbb", &sim::GoodFlow::imported), 0) << "the salt reached the inland";
    EXPECT_GT(profit, 0);
}

// The capital moves by what was sold less what was bought and carried (and interest).
TEST(Merchants, ProfitIsAccountedExactly) {
    auto s = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}});
    for (int m = 0; m < 12; ++m) {
        std::map<std::uint64_t, sim::Money> before;
        for (const auto& [id, x] : s.state().merchants) before[id] = sim::cash_of(s.state(), sim::party_merchant(id));
        month(s);
        for (const auto& [id, x] : s.state().merchants) {
            if (!before.count(id)) continue;  // founded this month (the AI's companies): its capital came from a treasury
            const sim::Money change = sim::cash_of(s.state(), sim::party_merchant(id)) - before[id];
            EXPECT_EQ(change, x.month.profit() - x.month.dividends) << x.name << " month " << m;  // every currency at par here
        }
    }
}

// No cash: no purchase; what more capital would have bought is recorded.
TEST(Merchants, NoCashNoTrade) {
    auto s = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}});
    for (auto& [id, m] : s.state().merchants) m.capital = 0;
    sim::Money unfunded = 0;
    for (int m = 0; m < 6; ++m) {
        month(s);
        ASSERT_EQ(salt(s.state(), "bbb", &sim::GoodFlow::imported), 0);
        for (const auto& [id, x] : s.state().merchants) {
            EXPECT_EQ(x.month.bought, 0);
            unfunded += x.month.unfunded;
        }
    }
    EXPECT_GT(unfunded, 0);
}

// A link carries no more than its capacity, whoever pays.
TEST(Merchants, CapacityHolds) {
    auto tr = trade_rules();
    tr.land.capacity = sim::kUnit / 10;  // a tenth of a tonne a month
    auto s = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}}, tr);
    for (auto& [id, m] : s.state().merchants) m.capital = 1000 * sim::kDucat;
    for (int m = 0; m < 12; ++m) {
        month(s);
        ASSERT_LE(s.state().trade_links.at("lnk_mkt_aaa_mkt_bbb_land").used, tr.land.capacity);
        ASSERT_LE(salt(s.state(), "bbb", &sim::GoodFlow::imported), tr.land.capacity);
    }
}

// Two actors for the same flow share it in proportion to what each can pay.
TEST(Merchants, ActorsCompeteForTheSameGoods) {
    // Development 100: a month's flow worth more than the roundings (see test_policy.cpp).
    auto s = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}}, trade_rules(), merchant_rules(), 100);
    sim::Merchant& a = house_of(s.state(), "mkt_aaa");
    sim::Merchant& b = house_of(s.state(), "mkt_bbb");
    // Little cash each (thousandths of a ducat), one three times the other.
    int both = 0;
    for (int m = 0; m < 12; ++m) {
        a.capital = 20;
        b.capital = 60;
        month(s);
        if (a.month.moved > 0 && b.month.moved > 0) {
            ++both;
            EXPECT_GT(b.month.moved, a.month.moved) << "more cash, a larger share";
        }
    }
    EXPECT_GT(both, 0);
}

// Goods and money: every stock adds up; what states pay and receive is what merchants gain or lose.
TEST(Merchants, NothingIsCountedTwice) {
    auto s = network({"AAA", "BBB", "CCC"}, {"aaa"}, {{"aaa", "bbb", "land", 100}, {"aaa", "ccc", "land", 100}});
    for (int m = 0; m < 12; ++m) {
        std::map<std::string, std::map<std::string, sim::Quantity>> before;
        for (const auto& [id, p] : s.state().province_goods)
            for (const auto& [g, f] : p.goods) before[id][g] = f.stock;
        month(s);
        const sim::GameState& st = s.state();
        sim::Quantity in = 0, out = 0, moved = 0;
        for (const auto& [id, p] : st.province_goods)
            for (const auto& [g, f] : p.goods) {
                ASSERT_GE(f.stock, 0);
                ASSERT_EQ(before[id][g] + f.produced + f.bought + f.imported - f.consumed - f.sold - f.exported - f.spoiled, f.stock) << id << " " << g;
                in += f.imported;
                out += f.exported;
            }
        sim::Money states = 0, actors = 0;
        for (const auto& [tag, c] : st.countries) states += sim::to_account(st, tag, c.trade_balance);
        for (const auto& [id, x] : st.merchants) {
            actors += x.month.sold - x.month.bought - x.month.transport;
            moved += x.month.moved;
        }
        EXPECT_EQ(in, out);
        EXPECT_EQ(in, moved) << "every unit moved by an actor, once";
        EXPECT_EQ(states + actors, 0) << "month " << m << ": what the states lost the merchants gained";
    }
}

// --- credit -------------------------------------------------------------------------

// Paid out once, repaid in instalments: interest apart from principal, then repaid.
TEST(Merchants, LoanIsPaidOutAndRepaid) {
    auto mr = merchant_rules();
    mr.loan_months = 6;
    auto s = network({"AAA", "BBB"}, {}, {}, trade_rules(), mr);
    sim::GameState& st = s.state();
    sim::Merchant& h = house_of(st, "mkt_bbb");
    h.capital = 50 * sim::kDucat;
    const sim::Money treasury = st.countries.at("AAA").treasury, capital = h.capital;
    std::uint64_t id = 0;
    ASSERT_TRUE(sim::lend(st, mr, sim::party_state("AAA"), sim::party_merchant(h.id), 20 * sim::kDucat, &id).ok);
    EXPECT_EQ(st.countries.at("AAA").treasury, treasury - 20 * sim::kDucat);
    EXPECT_EQ(h.capital, capital + 20 * sim::kDucat) << "paid out once";
    const sim::FinanceLoan& l = st.finance_loans.at(id);
    EXPECT_EQ(l.currency, st.countries.at("AAA").currency) << "in the lender's currency";
    // First instalment: a month of interest on the whole, a sixth of the principal.
    month(s);
    EXPECT_EQ(l.paid_interest, sim::muldiv(20 * sim::kDucat, mr.loan_rate_permille, 12'000));
    EXPECT_EQ(l.paid_principal, (20 * sim::kDucat + 5) / 6);
    EXPECT_EQ(l.outstanding, 20 * sim::kDucat - l.paid_principal);
    for (int m = 0; m < 8 && l.status == "active"; ++m) month(s);
    EXPECT_EQ(l.status, "repaid");
    EXPECT_EQ(l.paid_principal, 20 * sim::kDucat);
    EXPECT_EQ(l.outstanding, 0);
    EXPECT_GT(l.paid_interest, 0);
}

// A borrower short of cash pays what it can, interest first; the rest is arrears; then default.
TEST(Merchants, PartialPaymentsArrearsAndDefault) {
    auto mr = merchant_rules();
    auto s = network({"AAA", "BBB"}, {}, {}, trade_rules(), mr);
    sim::GameState& st = s.state();
    sim::Merchant& h = house_of(st, "mkt_bbb");
    h.capital = 10 * sim::kDucat;
    std::uint64_t id = 0;
    ASSERT_TRUE(sim::lend(st, mr, sim::party_state("AAA"), sim::party_merchant(h.id), 10 * sim::kDucat, &id).ok);
    h.capital = 100;  // spent: a tenth of a ducat left
    month(s);
    const sim::FinanceLoan& l = st.finance_loans.at(id);
    const sim::Money interest = sim::muldiv(10 * sim::kDucat, mr.loan_rate_permille, 12'000);
    const sim::Money instalment = (10 * sim::kDucat + mr.loan_months - 1) / mr.loan_months;
    EXPECT_EQ(l.missed, 1);
    EXPECT_EQ(l.paid_interest, interest) << "interest is paid first";
    EXPECT_EQ(l.paid_principal, 100 - interest) << "then what is left goes to the principal";
    EXPECT_EQ(l.arrears_principal, instalment - (100 - interest));
    EXPECT_EQ(l.arrears_interest, 0);
    EXPECT_EQ(h.capital, 0) << "all it had, nothing more";
    for (int m = 0; m < 3; ++m) month(s);
    EXPECT_EQ(l.status, "defaulted");
    EXPECT_GT(h.credit_until, st.today);
    EXPECT_FALSE(sim::can_lend(st, mr, sim::party_state("AAA"), sim::party_merchant(h.id), sim::kDucat).ok) << "no credit after a default";
    const sim::Money left = l.outstanding;
    month(s);
    EXPECT_EQ(l.outstanding, left) << "a defaulted loan earns no more interest and takes no more money";
}

// Amounts in different currencies through the rates of phase 1.
TEST(Merchants, LoansConvertBetweenCurrencies) {
    auto mr = merchant_rules();
    auto s = network({"AAA", "BBB"}, {}, {}, trade_rules(), mr);
    sim::GameState& st = s.state();
    const std::string ca = st.countries.at("AAA").currency;
    st.currencies.at(ca).rate_micro = st.currencies.at(ca).intrinsic_micro = 500'000;  // AAA's unit: half a d.c.
    sim::Merchant& h = house_of(st, "mkt_bbb");
    h.capital = 100 * sim::kDucat;
    const sim::Money before = h.capital;
    std::uint64_t id = 0;
    ASSERT_TRUE(sim::lend(st, mr, sim::party_state("AAA"), sim::party_merchant(h.id), 20 * sim::kDucat, &id).ok);
    EXPECT_EQ(h.capital - before, 10 * sim::kDucat) << "20 of AAA's half-value units are 10 d.c.";
    EXPECT_EQ(st.finance_loans.at(id).currency, ca);
    EXPECT_EQ(st.finance_loans.at(id).outstanding, 20 * sim::kDucat) << "owed in the lender's currency: the borrower bears the exchange";
}

// What cannot be done is refused, with a reason.
TEST(Merchants, ImpossibleOperationsAreRefused) {
    auto mr = merchant_rules();
    auto s = network({"AAA", "BBB"}, {}, {}, trade_rules(), mr);
    sim::GameState& st = s.state();
    sim::Merchant& h = house_of(st, "mkt_bbb");
    h.capital = 10 * sim::kDucat;
    EXPECT_FALSE(sim::lend(st, mr, sim::party_state("AAA"), sim::party_merchant(h.id), 0).ok);
    EXPECT_FALSE(sim::lend(st, mr, sim::party_state("AAA"), sim::party_state("BBB"), sim::kDucat).ok) << "only merchants borrow";
    EXPECT_FALSE(sim::lend(st, mr, sim::party_state("AAA"), sim::party_merchant(h.id), 1'000'000 * sim::kDucat).ok) << "no cover";
    EXPECT_FALSE(sim::lend(st, mr, sim::party_state("AAA"), sim::party_merchant(h.id), 50 * sim::kDucat).ok) << "beyond the debt limit";
    EXPECT_FALSE(sim::lend(st, mr, sim::party_merchant(h.id), sim::party_merchant(h.id), sim::kDucat).ok);
    std::uint64_t id = 0;
    ASSERT_TRUE(sim::lend(st, mr, sim::party_state("AAA"), sim::party_merchant(h.id), 5 * sim::kDucat, &id).ok);
    EXPECT_FALSE(sim::repay(st, id, 6 * sim::kDucat).ok) << "not more than what is owed";
    EXPECT_TRUE(sim::repay(st, id, 2 * sim::kDucat).ok);
    EXPECT_EQ(st.finance_loans.at(id).outstanding, 3 * sim::kDucat);
    h.capital = 0;
    EXPECT_FALSE(sim::repay(st, id, sim::kDucat).ok) << "no cash, no repayment";
    ASSERT_TRUE(sim::declare_embargo(st, "AAA", "BBB").ok);
    h.capital = 10 * sim::kDucat;
    EXPECT_FALSE(sim::lend(st, mr, sim::party_state("AAA"), sim::party_merchant(h.id), sim::kDucat).ok) << "no credit across an embargo";
    EXPECT_FALSE(sim::found_company(st, mr, "AAA", 1).ok) << "below the minimum capital";
    EXPECT_TRUE(sim::found_company(st, mr, "AAA", 10 * sim::kDucat).ok);
    EXPECT_FALSE(sim::found_company(st, mr, "AAA", 10 * sim::kDucat).ok) << "one company per state";
}

// --- contracts -----------------------------------------------------------------------

// Signed, delivered month by month at the fixed price, completed.
TEST(Merchants, ContractIsSignedDeliveredAndCompleted) {
    const auto gr = goods_rules();
    const auto tr = trade_rules();
    const auto mr = merchant_rules();
    auto s = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}}, tr, mr);
    sim::GameState& st = s.state();
    for (auto& [id, m] : st.merchants) m.capital = 100 * sim::kDucat;
    month(s);  // the inland lacks salt, the coast has some to spare
    std::uint64_t id = 0;
    ASSERT_TRUE(sim::sign_contract(st, gr, tr, mr, "BBB", "mkt_bbb", "salt", 2, &id).ok) << sim::can_sign_contract(st, gr, tr, mr, "BBB", "mkt_bbb", "salt", 2).reason;
    const sim::SupplyContract& k = st.contracts.at(id);
    EXPECT_EQ(k.from, "mkt_aaa");
    EXPECT_EQ(k.total, 2 * k.per_month);
    EXPECT_GT(k.price_micro, 0);
    EXPECT_FALSE(sim::sign_contract(st, gr, tr, mr, "BBB", "mkt_bbb", "salt", 2).ok) << "one at a time for the same good and market";
    month(s);
    EXPECT_GT(k.last_month, 0);
    EXPECT_EQ(k.paid, sim::cost_of(k.last_month, k.price_micro)) << "paid for what was delivered, at the contract's price";
    EXPECT_LE(st.countries.at("BBB").trade_balance, -k.paid) << "out of the buyer's treasury (and whatever else it bought)";
    for (int m = 0; m < 4 && k.status == "active"; ++m) month(s);
    EXPECT_EQ(k.status, "completed");
    EXPECT_LE(k.delivered, k.total) << "never more than agreed";
}

// Short deliveries count; three months in a row: default. A closed route stops it.
TEST(Merchants, ContractShortfallsAndDefault) {
    const auto gr = goods_rules();
    const auto tr = trade_rules();
    const auto mr = merchant_rules();
    auto s = network({"AAA", "BBB", "CCC"}, {"aaa"}, {{"aaa", "bbb", "land", 100}}, tr, mr);
    sim::GameState& st = s.state();
    for (auto& [id, m] : st.merchants) m.capital = 100 * sim::kDucat;
    month(s);
    std::uint64_t id = 0;
    ASSERT_TRUE(sim::sign_contract(st, gr, tr, mr, "BBB", "mkt_bbb", "salt", 12, &id).ok);
    add_war(st, "AAA", "BBB");  // the only route is closed
    const sim::SupplyContract& k = st.contracts.at(id);
    month(s);
    EXPECT_EQ(k.last_month, 0);
    EXPECT_GT(k.last_due, 0);
    EXPECT_EQ(k.shortfalls, 1);
    EXPECT_EQ(k.paid, 0) << "no delivery, no payment";
    for (int m = 0; m < 3 && k.status == "active"; ++m) month(s);
    EXPECT_EQ(k.status, "defaulted");
}

// Partial: the capacity limits a month's delivery below what is due.
TEST(Merchants, ContractPartialDelivery) {
    const auto gr = goods_rules();
    auto tr = trade_rules();
    const auto mr = merchant_rules();
    tr.land.capacity = 20;  // twenty kilograms a month
    auto s = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}}, tr, mr);
    sim::GameState& st = s.state();
    for (auto& [id, m] : st.merchants) m.capital = 100 * sim::kDucat;
    month(s);
    std::uint64_t id = 0;
    ASSERT_TRUE(sim::sign_contract(st, gr, tr, mr, "BBB", "mkt_bbb", "salt", 12, &id).ok);
    month(s);
    const sim::SupplyContract& k = st.contracts.at(id);
    EXPECT_GT(k.last_month, 0);
    EXPECT_LT(k.last_month, k.last_due);
    EXPECT_EQ(k.shortfalls, 1);
}

// Only the buyer cancels; after that nothing is delivered or paid.
TEST(Merchants, ContractCancellation) {
    const auto gr = goods_rules();
    const auto tr = trade_rules();
    const auto mr = merchant_rules();
    auto s = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}}, tr, mr);
    sim::GameState& st = s.state();
    for (auto& [id, m] : st.merchants) m.capital = 100 * sim::kDucat;
    month(s);
    std::uint64_t id = 0;
    ASSERT_TRUE(sim::sign_contract(st, gr, tr, mr, "BBB", "mkt_bbb", "salt", 12, &id).ok);
    EXPECT_FALSE(sim::cancel_contract(st, "AAA", id).ok) << "not the buyer";
    ASSERT_TRUE(sim::cancel_contract(st, "BBB", id).ok);
    EXPECT_FALSE(sim::cancel_contract(st, "BBB", id).ok) << "already cancelled";
    const sim::Money paid = st.contracts.at(id).paid;
    month(s);
    EXPECT_EQ(st.contracts.at(id).status, "cancelled");
    EXPECT_EQ(st.contracts.at(id).paid, paid);
    EXPECT_EQ(st.contracts.at(id).last_month, 0);
}

// --- integration ---------------------------------------------------------------------

// Merchants obey embargoes, their own state's as well as the parties'.
TEST(Merchants, EmbargoesHold) {
    auto s = network({"AAA", "BBB", "CCC"}, {"aaa"}, {{"aaa", "bbb", "land", 100}, {"aaa", "ccc", "land", 100}});
    ASSERT_TRUE(sim::declare_embargo(s.state(), "AAA", "BBB").ok);
    for (auto& [id, m] : s.state().merchants) m.capital = 100 * sim::kDucat;
    sim::Quantity to_ccc = 0;
    for (int m = 0; m < 12; ++m) {
        month(s);
        ASSERT_EQ(salt(s.state(), "bbb", &sim::GoodFlow::imported), 0) << "month " << m;
        for (const sim::TradeFlow& f : s.state().trade_flows) ASSERT_FALSE(f.from == "mkt_aaa" && f.to == "mkt_bbb");
        to_ccc += salt(s.state(), "ccc", &sim::GoodFlow::imported);
    }
    EXPECT_GT(to_ccc, 0) << "lawful trade goes on";
}

// The 1444 world: merchants trade, goods and money add up, the AI decides the same way twice.
TEST(Merchants, WorldTradeIsConsistentAndDeterministic) {
    auto a = game_1444(), b = game_1444();
    const sim::Money start = capitals(a.state());
    sim::Quantity moved = 0;
    for (int m = 0; m < 24; ++m) {
        month(a);
        month(b);
        const sim::GameState& st = a.state();
        sim::Quantity in = 0, out = 0;
        for (const auto& [id, p] : st.province_goods)
            for (const auto& [g, f] : p.goods) {
                in += f.imported;
                out += f.exported;
            }
        ASSERT_EQ(in, out);
        sim::Money states = 0, actors = 0;
        for (const auto& [tag, c] : st.countries) states += sim::to_account(st, tag, c.trade_balance);
        for (const auto& [id, x] : st.merchants) {
            actors += x.month.sold - x.month.bought - x.month.transport;
            moved += x.month.moved;
            ASSERT_GE(x.capital, 0) << x.name;
        }
        int parties = 0;
        for (const auto& [tag, c] : st.countries) parties += c.trade_balance != 0 ? 1 : 0;
        // Each state's net is converted once, each actor's once: half a thousandth each, read back in d.c.
        EXPECT_LE(std::abs(states + actors), 2 * (parties + static_cast<int>(st.merchants.size()))) << "month " << m;
    }
    EXPECT_EQ(a.checksum(), b.checksum()) << "the AI of states and merchants decides the same way";
    EXPECT_GT(moved, 0);
    int companies = 0, contracts = 0, loans = 0;
    for (const auto& [id, m] : a.state().merchants) companies += m.kind == "company" ? 1 : 0;
    contracts = static_cast<int>(a.state().contracts.size());
    loans = static_cast<int>(a.state().finance_loans.size());
    RecordProperty("companies_after_2_years", companies);
    RecordProperty("contracts_after_2_years", contracts);
    std::map<std::string, int> by_status;
    for (const auto& [id, k] : a.state().contracts) ++by_status[k.status];
    for (const auto& [status, count] : by_status) RecordProperty("contracts_" + status, count);
    sim::Quantity delivered = 0;
    for (const auto& [id, k] : a.state().contracts) delivered += k.delivered;
    RecordProperty("contract_units_delivered", static_cast<int>(delivered / sim::kUnit));
    RecordProperty("loans_after_2_years", loans);
    RecordProperty("merchant_capital_start_dc", static_cast<int>(start / sim::kDucat));
    RecordProperty("merchant_capital_after_2_years_dc", static_cast<int>(capitals(a.state()) / sim::kDucat));
}

// Saves keep actors, loans and contracts; nothing is repeated after loading; format 12 migrates.
TEST(Merchants, SaveLoadMigrationAndReproducibility) {
    const auto gr = goods_rules();
    const auto tr = trade_rules();
    const auto mr = merchant_rules();
    auto s = game_1444();
    s.advance(60);
    sim::GameState& st = s.state();
    std::uint64_t company = 0, loan = 0;
    // As the economy card offers it: a tenth of the treasury, at least the minimum (P0.3.2: part of
    // the treasury started the private economy, so a tenth alone may fall short of it).
    const sim::Money capital = std::max(st.countries.at("VEN").treasury / 10, sim::convert(st, {mr.company_capital_min, ""}, st.countries.at("VEN").currency)->value);
    const auto founded = sim::found_company(st, mr, "VEN", capital, &company);
    ASSERT_TRUE(founded.ok) << founded.reason;
    ASSERT_TRUE(sim::lend(st, mr, sim::party_state("VEN"), sim::party_merchant(company), st.merchants.at(company).capital / 2, &loan).ok);
    s.advance(40);
    const auto dir = test::temp_dir("merchants_save");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "m.json", error)) << error;
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "m.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    install(*back, true);
    EXPECT_EQ(back->checksum(), s.checksum());
    EXPECT_EQ(back->state().merchants.size(), st.merchants.size()) << "no actor built twice";
    EXPECT_EQ(back->state().finance_loans.at(loan).outstanding, st.finance_loans.at(loan).outstanding);
    EXPECT_EQ(back->state().next_merchant_id, st.next_merchant_id);
    s.advance(200);
    back->advance(200);
    EXPECT_EQ(back->checksum(), s.checksum()) << "no instalment, interest or delivery repeated";
    EXPECT_EQ(back->state().finance_loans.at(loan).paid_interest, s.state().finance_loans.at(loan).paid_interest);

    auto old = game_1444(false);
    old.advance(40);
    ASSERT_TRUE(sim::write_save(old, {}, dir / "old.json", error)) << error;
    nlohmann::json root;
    {
        std::ifstream in(dir / "old.json");
        root = nlohmann::json::parse(in);
    }
    root["meta"]["format"] = 12;
    // A save of that format had the prices of before the rescale of format 15 (docs/economy_integration.md): /20.
    for (auto& [id, mk] : root["state"]["goods"]["markets"].items())
        for (auto& [g, a] : mk["goods"].items()) a[0] = a[0].get<std::int64_t>() / 20;
    if (root["state"]["goods"].contains("links"))
        for (auto& [id, l] : root["state"]["goods"]["links"].items()) l["cost"] = l["cost"].get<std::int64_t>() / 20;
    if (root["state"]["goods"].contains("contracts"))
        for (auto& [id, k] : root["state"]["goods"]["contracts"].items()) k["price"] = k["price"].get<std::int64_t>() / 20;
    for (const char* key : {"merchants", "next_merchant_id", "loans", "next_loan_id", "contracts", "next_contract_id"}) root["state"]["goods"].erase(key);
    std::ofstream(dir / "old.json") << root.dump();
    auto migrated = sim::load_save(dir / "old.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(migrated.has_value()) << error;
    // The old save held prices twenty times smaller: what /20 dropped, the reference drops too.
    for (auto& [id, mk] : old.state().markets)
        for (auto& [g, mg] : mk.goods) mg.price_micro = mg.price_micro / 20 * 20;
    for (auto& [id, l] : old.state().trade_links) l.cost_micro = l.cost_micro / 20 * 20;
    for (auto& [id, k] : old.state().contracts) k.price_micro = k.price_micro / 20 * 20;
    EXPECT_EQ(migrated->checksum(), old.checksum()) << "format 12 reads as it was";
    install(*migrated, true);
    EXPECT_FALSE(migrated->state().merchants.empty()) << "houses and guilds built for the old save";
    migrated->advance(60);
}

// The cost of the merchants on the 1444 world.
TEST(Merchants, Performance) {
    auto plain = game_1444(false), with = game_1444(true);
    const auto a0 = std::chrono::steady_clock::now();
    plain.advance(365);
    const auto a1 = std::chrono::steady_clock::now();
    with.advance(365);
    const auto a2 = std::chrono::steady_clock::now();
    const double without_ms = std::chrono::duration<double, std::milli>(a1 - a0).count(), with_ms = std::chrono::duration<double, std::milli>(a2 - a1).count();
    RecordProperty("year_without_merchants_ms", static_cast<int>(without_ms));
    RecordProperty("year_with_merchants_ms", static_cast<int>(with_ms));
    EXPECT_LT(with_ms, without_ms + 12 * 30.0) << without_ms << " ms without, " << with_ms << " ms with";
}
