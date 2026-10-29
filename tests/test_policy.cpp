// Trade policy, Trade phase 5 (docs/trade_policy.md): duties paid by merchants at the
// border and collected by states, concessions, trade treaties; embargoes, wars and
// capacities above them all; nothing made, nothing counted twice.

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <set>

#include <nlohmann/json.hpp>

#include "sim/ai.hpp"
#include "sim/currency.hpp"
#include "sim/date.hpp"
#include "sim/diplomacy.hpp"
#include "sim/economy.hpp"
#include "sim/goods.hpp"
#include "sim/merchants.hpp"
#include "sim/policy.hpp"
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
    EXPECT_TRUE(r.has_value());
    return r ? *r : sim::MerchantRules{};
}
sim::PolicyRules policy_rules() {
    geo::IssueLog log;
    auto r = sim::load_policy_rules(test::source_dir() / "data/rules/trade_policy.json", log);
    EXPECT_TRUE(r.has_value()) << (log.items().empty() ? "" : log.items().front().message);
    return r ? *r : sim::PolicyRules{};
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

void install(sim::Simulation& s, bool policy) {
    sim::install_core_rules(s);
    const auto er = economy_rules();
    sim::install_economy(s, er, &world_map());
    sim::install_currencies(s, currency_rules());
    const auto tr = trade_rules();
    const auto gr = goods_rules();
    const auto mr = merchant_rules();
    const auto pr = policy_rules();
    sim::install_goods(s, gr, &world_map(), &tr, &mr, policy ? &pr : nullptr);
    sim::install_merchants(s, mr, gr, tr);
    if (policy) sim::install_policy(s, pr, gr);
    sim::install_economic_ai(s, er);
}

sim::Simulation game_1444(bool policy = true) {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    sim::Simulation s(std::move(*c), setup);
    sim::schedule_documented_events(s);
    install(s, policy);
    return s;
}

struct LinkSpec {
    std::string a, b, mode;
    int km = 100;
};

std::string province_of(const std::string& tag) {
    std::string p = tag;
    for (char& ch : p) ch = static_cast<char>(ch - 'A' + 'a');
    return p;
}

// The synthetic states are all AI: their January review would undo the duties a test sets,
// so here it never acts (its rule is tested on the 1444 world).
sim::PolicyRules quiet_policy() {
    auto r = policy_rules();
    r.ai_low_treasury_months = 0;
    r.ai_high_treasury_months = 1'000'000'000;
    return r;
}

// Salt worth a thousand times more: duties of whole thousandths, not lost in rounding.
sim::GoodsRules dear_salt() {
    auto r = goods_rules();
    for (auto& g : r.catalog)
        if (g.id == "salt") g.base_price_micro *= 1000;
    return r;
}

struct Net {
    sim::GoodsRules gr = goods_rules();
    sim::TradeRules tr = trade_rules();
    sim::MerchantRules mr = merchant_rules();
    sim::PolicyRules pr = quiet_policy();
    bool policy = true;
    // At development 10 a month's salt between two provinces earns less than two thousandths:
    // the roundings up would eat it, so merchants rightly leave it. Larger provinces where the
    // money must be measurable.
    int development = 10;
};

// One province per state ("AAA" holds "aaa"), one market each, given links; merchants and policy on.
sim::Simulation network(const std::vector<std::string>& tags, const std::set<std::string>& coastal, const std::vector<LinkSpec>& links, const Net& n = {}) {
    const sim::GoodsRules& gr = n.gr;
    world::Campaign c;
    c.start_date = "1444-01-01";
    std::vector<std::vector<std::string>> groups;
    for (const std::string& t : tags) {
        world::Nation nation;
        nation.tag = t;
        nation.name = "Stato " + t;
        c.nations.push_back(nation);
        c.provinces[province_of(t)].owner = t;
        groups.push_back({province_of(t)});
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
        const sim::TradeRules::Mode& m = l.mode == "land" ? n.tr.land : n.tr.sea;
        sim::TradeLink link;
        link.id = "lnk_" + a + "_" + b + "_" + l.mode;
        link.a = a;
        link.b = b;
        link.mode = l.mode;
        link.km = l.km;
        link.cost_micro = m.cost_per_link_micro + m.cost_per_100km_micro * l.km / 100;
        link.capacity = m.capacity;
        s.state().trade_links[link.id] = link;
    }
    sim::install_goods(s, gr, nullptr, &n.tr, &n.mr, n.policy ? &n.pr : nullptr);
    sim::install_merchants(s, n.mr, gr, n.tr);
    if (n.policy) sim::install_policy(s, n.pr, gr);
    for (auto& [tag, ce] : s.state().countries) ce.treasury = 100'000 * sim::kDucat;
    for (auto& [id, m] : s.state().merchants) m.capital = 100 * sim::kDucat;
    for (const std::string& p : coastal) s.state().province_goods[p].goods["salt"].stock = 40 * sim::kUnit;
    return s;
}

void month(sim::Simulation& s) {
    const auto m = s.state().months_run;
    while (s.state().months_run == m) s.advance(1);
}

sim::Quantity salt_in(const sim::GameState& s, const std::string& p) { return s.province_goods.at(p).goods.at("salt").imported; }

sim::Money duties_paid(const sim::GameState& s) {
    sim::Money d = 0;
    for (const auto& [id, m] : s.merchants) d += m.month.duties;
    return d;
}

// The month's books: states' sales, purchases and duties against the merchants' margins, in d.c.
sim::Money books(const sim::GameState& s) {
    sim::Money states = 0, actors = 0;
    for (const auto& [tag, c] : s.countries) states += sim::to_account(s, tag, c.trade_balance) + sim::to_account(s, tag, c.customs);
    for (const auto& [id, m] : s.merchants) actors += m.month.sold - m.month.bought - m.month.transport - m.month.duties;
    return states + actors;
}

void add_war(sim::GameState& s, const std::string& a, const std::string& b) { s.campaign.relations.push_back({"war", a, b, "", "game", "", ""}); }

// AAA's company, with capital from its treasury.
std::uint64_t company_of(sim::GameState& s, const sim::MerchantRules& mr, const std::string& tag, sim::Money capital = 50 * sim::kDucat) {
    for (const auto& [id, m] : s.merchants)
        if (m.kind == "company" && m.state == tag) return id;
    std::uint64_t id = 0;
    EXPECT_TRUE(sim::found_company(s, mr, tag, capital, &id).ok);
    return id;
}

}  // namespace

// --- duties ------------------------------------------------------------------------

// An import duty: paid by the merchants on the landed value, collected by the importing state.
TEST(Policy, ImportDutyIsPaidAndCollected) {
    Net n;
    auto s = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}}, n);
    sim::GameState& st = s.state();
    ASSERT_TRUE(sim::set_tariff(st, n.pr, "BBB", "import", 100).ok);
    int taxed = 0;
    for (int m = 0; m < 12; ++m) {
        month(s);
        const sim::CountryEconomy& b = st.countries.at("BBB");
        EXPECT_EQ(st.countries.at("AAA").customs, 0) << "AAA levies nothing";
        EXPECT_EQ(b.customs, duties_paid(st)) << "what the merchants paid, the state collected (at par)";
        EXPECT_EQ(books(st), 0) << "month " << m;
        if (b.customs > 0) {
            ++taxed;
            // 10% of the base, a thousandth of rounding up per lot at most.
            EXPECT_GE(b.customs * 10, b.customs_base);
            EXPECT_LE(b.customs * 10, b.customs_base + 10 * 4);
        }
    }
    EXPECT_GT(taxed, 0);
}

// An export duty: collected by the exporting state, on the value at departure.
TEST(Policy, ExportDutyIsCollectedByTheExporter) {
    Net n;
    auto s = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}}, n);
    sim::GameState& st = s.state();
    ASSERT_TRUE(sim::set_tariff(st, n.pr, "AAA", "export", 100).ok);
    sim::Money collected = 0;
    for (int m = 0; m < 12; ++m) {
        month(s);
        collected += st.countries.at("AAA").customs;
        EXPECT_EQ(st.countries.at("BBB").customs, 0);
        EXPECT_EQ(books(st), 0);
    }
    EXPECT_GT(collected, 0);
}

// No rate, no duty: the same trade as without any policy.
TEST(Policy, ZeroRatesChangeNothing) {
    Net with;
    Net without;
    without.policy = false;
    auto a = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}}, with);
    auto b = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}}, without);
    for (int m = 0; m < 12; ++m) {
        month(a);
        month(b);
        ASSERT_EQ(salt_in(a.state(), "bbb"), salt_in(b.state(), "bbb")) << "month " << m;
        ASSERT_EQ(duties_paid(a.state()), 0);
    }
    EXPECT_EQ(sim::duty_rates(a.state(), with.pr, "AAA", "AAA", "salt").import_permille, 0) << "inside a state there is no border";
}

// The highest rate is allowed, beyond it refused; a duty that eats the margin stops the trade.
TEST(Policy, MaximumRateAndTradeThatNoLongerPays) {
    Net n;
    EXPECT_TRUE(sim::can_set_tariff(network({"AAA"}, {}, {}, n).state(), n.pr, "AAA", "import", n.pr.max_tariff_permille).ok);
    EXPECT_FALSE(sim::can_set_tariff(network({"AAA"}, {}, {}, n).state(), n.pr, "AAA", "import", n.pr.max_tariff_permille + 1).ok);
    EXPECT_FALSE(sim::can_set_tariff(network({"AAA"}, {}, {}, n).state(), n.pr, "AAA", "import", -1).ok);
    // Far apart (1500 km by land), the carriage leaves a thin margin: a duty as large as the
    // landed value kills it. (At 3000 km not even free trade pays: salt's price at most
    // doubles where it lacks.)
    Net wide;
    wide.pr.max_tariff_permille = 1000;
    wide.development = 100;
    auto free_trade = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 1500}}, wide);
    auto taxed = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 1500}}, wide);
    ASSERT_TRUE(sim::set_tariff(taxed.state(), wide.pr, "BBB", "import", 1000).ok);
    sim::Quantity open = 0, shut = 0;
    for (int m = 0; m < 24; ++m) {
        month(free_trade);
        month(taxed);
        open += salt_in(free_trade.state(), "bbb");
        shut += salt_in(taxed.state(), "bbb");
        for (const auto& [id, x] : taxed.state().merchants) EXPECT_GE(x.month.profit(), 0) << "no merchant trades at a loss";
    }
    EXPECT_GT(open, 0);
    EXPECT_EQ(shut, 0) << "the duty leaves no margin: nobody imports";
}

// Duties in the importer's currency: the state collects its own units.
TEST(Policy, DutiesThroughCurrencies) {
    Net n;
    auto s = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}}, n);
    sim::GameState& st = s.state();
    const std::string cb = st.countries.at("BBB").currency;
    st.currencies.at(cb).rate_micro = st.currencies.at(cb).intrinsic_micro = 500'000;
    ASSERT_TRUE(sim::set_tariff(st, n.pr, "BBB", "import", 100).ok);
    int checked = 0;
    for (int m = 0; m < 12; ++m) {
        month(s);
        const sim::Money paid = duties_paid(st);  // d.c.
        if (paid == 0) continue;
        ++checked;
        EXPECT_NEAR(static_cast<double>(st.countries.at("BBB").customs), 2.0 * static_cast<double>(paid), 1.0) << "half-value units: twice as many";
    }
    EXPECT_GT(checked, 0);
}

// --- concessions -------------------------------------------------------------------

// Granted for a fee from the beneficiary's capital to the grantor; revoked by the grantor only.
TEST(Policy, ConcessionIsGrantedAndRevoked) {
    Net n;
    auto s = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}}, n);
    sim::GameState& st = s.state();
    const std::uint64_t co = company_of(st, n.mr, "AAA");
    const sim::Money capital = st.merchants.at(co).capital, treasury = st.countries.at("AAA").treasury;
    std::uint64_t id = 0;
    ASSERT_TRUE(sim::grant_concession(st, n.pr, "AAA", co, "mkt_aaa", "salt", 24, &id).ok);
    const sim::Money fee = n.pr.concession_fee_per_year * 2;
    EXPECT_EQ(st.merchants.at(co).capital, capital - fee);
    EXPECT_EQ(st.countries.at("AAA").treasury, treasury + fee) << "a transfer: no capital made";
    EXPECT_EQ(st.concessions.at(id).status, "active");
    EXPECT_NE(sim::concession_for(st, "mkt_aaa", "salt", "AAA"), nullptr);
    EXPECT_FALSE(sim::revoke_concession(st, "BBB", id).ok) << "not the grantor";
    ASSERT_TRUE(sim::revoke_concession(st, "AAA", id).ok);
    EXPECT_EQ(st.concessions.at(id).status, "revoked");
    EXPECT_EQ(sim::concession_for(st, "mkt_aaa", "salt", "AAA"), nullptr);
    EXPECT_FALSE(sim::revoke_concession(st, "AAA", id).ok);
    EXPECT_EQ(st.countries.at("AAA").treasury, treasury + fee) << "no refund";
}

// Only to a company or guild, in a market the grantor holds, not twice, not across an embargo.
TEST(Policy, ConcessionNeedsAValidBeneficiaryAndNoConflict) {
    Net n;
    auto s = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}}, n);
    sim::GameState& st = s.state();
    std::uint64_t house = 0;
    for (const auto& [id, m] : st.merchants)
        if (m.kind == "house" && m.home == "mkt_aaa") house = id;
    EXPECT_FALSE(sim::can_grant_concession(st, n.pr, "AAA", house, "mkt_aaa", "salt", 12).ok) << "a house is not a company";
    EXPECT_FALSE(sim::can_grant_concession(st, n.pr, "AAA", 9999, "mkt_aaa", "salt", 12).ok);
    const std::uint64_t co = company_of(st, n.mr, "AAA");
    EXPECT_FALSE(sim::can_grant_concession(st, n.pr, "AAA", co, "mkt_bbb", "salt", 12).ok) << "AAA holds nothing in that market";
    EXPECT_FALSE(sim::can_grant_concession(st, n.pr, "AAA", co, "mkt_aaa", "salt", 0).ok);
    ASSERT_TRUE(sim::grant_concession(st, n.pr, "AAA", co, "mkt_aaa", "salt", 12).ok);
    EXPECT_FALSE(sim::can_grant_concession(st, n.pr, "AAA", co, "mkt_aaa", "salt", 12).ok) << "the same scope twice";
    EXPECT_TRUE(sim::can_grant_concession(st, n.pr, "AAA", co, "mkt_aaa", "fish", 12).ok) << "another good is another scope";
    const std::uint64_t foreign = company_of(st, n.mr, "BBB");
    ASSERT_TRUE(sim::declare_embargo(st, "AAA", "BBB").ok);
    EXPECT_FALSE(sim::can_grant_concession(st, n.pr, "AAA", foreign, "mkt_aaa", "fish", 12).ok) << "across an embargo";
    st.merchants.at(co).capital = 0;
    EXPECT_FALSE(sim::can_grant_concession(st, n.pr, "AAA", co, "mkt_aaa", "fish", 12).ok) << "the fee must be paid";
}

// It expires at its term.
TEST(Policy, ConcessionExpires) {
    Net n;
    auto s = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}}, n);
    sim::GameState& st = s.state();
    std::uint64_t id = 0;
    ASSERT_TRUE(sim::grant_concession(st, n.pr, "AAA", company_of(st, n.mr, "AAA"), "mkt_aaa", "salt", 1, &id).ok);
    for (int m = 0; m < 3; ++m) month(s);
    EXPECT_EQ(st.concessions.at(id).status, "expired");
    EXPECT_EQ(sim::concession_for(st, "mkt_aaa", "salt", "AAA"), nullptr);
}

// The privilege: only the beneficiary trades the good with the grantor's provinces there, free of
// the grantor's duties; it brings nothing without trade, and gives no capital.
TEST(Policy, ConcessionHasRealEffects) {
    Net n;
    n.development = 100;
    auto open = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}}, n);
    auto granted = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}}, n);
    for (sim::Simulation* x : {&open, &granted}) ASSERT_TRUE(sim::set_tariff(x->state(), n.pr, "AAA", "export", 100).ok);
    // A company that, once its fee is paid, keeps one ducat to trade with: if it alone may carry
    // the salt, less salt goes.
    const std::uint64_t co = company_of(granted.state(), n.mr, "AAA");
    ASSERT_TRUE(sim::grant_concession(granted.state(), n.pr, "AAA", co, "mkt_aaa", "salt", 120).ok);
    granted.state().merchants.at(co).capital = 30;  // after its fee: thirty thousandths to trade with
    sim::Quantity salt_open = 0, salt_granted = 0;
    sim::Money customs_open = 0, customs_granted = 0;
    sim::Money company_profit = 0;
    for (int m = 0; m < 12; ++m) {
        granted.state().merchants.at(co).capital = std::min<sim::Money>(granted.state().merchants.at(co).capital, 30);
        month(open);
        month(granted);
        salt_open += salt_in(open.state(), "bbb");
        salt_granted += salt_in(granted.state(), "bbb");
        customs_open += open.state().countries.at("AAA").customs;
        customs_granted += granted.state().countries.at("AAA").customs;
        company_profit += granted.state().merchants.at(co).month.profit();
        EXPECT_EQ(books(granted.state()), 0) << "month " << m;
    }
    EXPECT_LT(salt_granted, salt_open) << "the others may no longer carry AAA's salt";
    EXPECT_GT(salt_granted, 0) << "the beneficiary does";
    EXPECT_GE(company_profit, 0);
    EXPECT_LT(customs_granted, customs_open) << "the beneficiary carries the salt free of AAA's export duty";
}

// --- treaties ------------------------------------------------------------------------

// Signed with the other state's consent, once; refused when the rule says no.
TEST(Policy, TradeTreatyNeedsConsentAndValidConditions) {
    Net n;
    auto s = network({"AAA", "BBB", "CCC"}, {"aaa"}, {{"aaa", "bbb", "land", 100}}, n);
    sim::GameState& st = s.state();
    ASSERT_TRUE(sim::propose_trade_treaty(st, n.pr, "AAA", "BBB", "trade_exemption", 60).ok);
    const sim::Treaty* t = sim::trade_treaty(st, "AAA", "BBB");
    ASSERT_NE(t, nullptr);
    EXPECT_EQ(t->type, "trade_exemption");
    EXPECT_GT(t->until, st.today);
    EXPECT_FALSE(sim::propose_trade_treaty(st, n.pr, "AAA", "BBB", "tariff_reduction", 60).ok) << "one accord at a time";
    EXPECT_FALSE(sim::propose_trade_treaty(st, n.pr, "AAA", "CCC", "trade_exemption", 7).ok) << "a term the rules do not offer";
    EXPECT_FALSE(sim::propose_trade_treaty(st, n.pr, "AAA", "AAA", "trade_exemption", 60).ok);
    EXPECT_FALSE(sim::propose_trade_treaty(st, n.pr, "AAA", "CCC", "customs_union", 60).ok);
    ASSERT_TRUE(sim::set_tariff(st, n.pr, "CCC", "import", 100).ok);
    const auto refused = sim::propose_trade_treaty(st, n.pr, "AAA", "CCC", "trade_exemption", 60);
    EXPECT_FALSE(refused.ok);
    EXPECT_NE(refused.reason.find("dazi"), std::string::npos) << refused.reason;
    add_war(st, "AAA", "CCC");
    EXPECT_FALSE(sim::propose_trade_treaty(st, n.pr, "AAA", "CCC", "tariff_reduction", 60).ok) << "at war";
    st.player = "BBB";
    ASSERT_TRUE(sim::end_trade_treaty(st, "AAA", "BBB").ok);
    EXPECT_FALSE(sim::propose_trade_treaty(st, n.pr, "AAA", "BBB", "trade_exemption", 60).ok) << "the governed state answers on its own card";
}

// An exemption removes the duties between the two, a reduction halves them; others still pay.
TEST(Policy, TreatiesChangeTheDuties) {
    Net n;
    n.gr = dear_salt();
    auto exempt = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}}, n);
    auto reduced = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}}, n);
    auto ordinary = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}}, n);
    ASSERT_TRUE(sim::propose_trade_treaty(exempt.state(), n.pr, "AAA", "BBB", "trade_exemption", 60).ok);
    ASSERT_TRUE(sim::propose_trade_treaty(reduced.state(), n.pr, "AAA", "BBB", "tariff_reduction", 60).ok);
    for (sim::Simulation* x : {&exempt, &reduced, &ordinary}) {
        ASSERT_TRUE(sim::set_tariff(x->state(), n.pr, "BBB", "import", 100).ok);
        ASSERT_TRUE(sim::set_tariff(x->state(), n.pr, "AAA", "export", 100).ok);
    }
    EXPECT_EQ(sim::duty_rates(exempt.state(), n.pr, "AAA", "BBB", "salt").import_permille, 0);
    EXPECT_EQ(sim::duty_rates(reduced.state(), n.pr, "AAA", "BBB", "salt").import_permille, 100 * (1000 - n.pr.reduction_permille) / 1000);
    EXPECT_EQ(sim::duty_rates(ordinary.state(), n.pr, "AAA", "BBB", "salt").import_permille, 100);
    sim::Money e = 0, r = 0, o = 0;
    for (int m = 0; m < 12; ++m) {
        month(exempt);
        month(reduced);
        month(ordinary);
        e += duties_paid(exempt.state());
        r += duties_paid(reduced.state());
        o += duties_paid(ordinary.state());
    }
    EXPECT_EQ(e, 0);
    EXPECT_GT(r, 0);
    EXPECT_LT(r, o);
}

// At its term the treaty ends (with the right words) and the ordinary duties come back.
TEST(Policy, TreatyExpiresAndOrdinaryDutiesReturn) {
    Net n;
    n.development = 100;
    auto s = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}}, n);
    sim::GameState& st = s.state();
    ASSERT_TRUE(sim::propose_trade_treaty(st, n.pr, "AAA", "BBB", "trade_exemption", 60).ok);
    ASSERT_TRUE(sim::set_tariff(st, n.pr, "BBB", "import", 100).ok);
    for (sim::Treaty& t : st.treaties)
        if (t.type == "trade_exemption") t.until = st.today + 40;
    for (int m = 0; m < 3; ++m) month(s);
    EXPECT_EQ(sim::trade_treaty(st, "AAA", "BBB"), nullptr);
    bool told = false;
    for (const sim::DiploRecord& e : st.diplomatic_history) told |= e.text.find("scade l'esenzione dai dazi") != std::string::npos;
    EXPECT_TRUE(told) << "the expiry says what expired";
    sim::Money after = 0;
    for (int m = 0; m < 6; ++m) {
        month(s);
        after += duties_paid(st);
    }
    EXPECT_GT(after, 0) << "the ordinary regime again";
}

// --- integration ---------------------------------------------------------------------

// Above treaties, concessions and duties: embargo and war still forbid.
TEST(Policy, EmbargoesAndWarsComeFirst) {
    Net n;
    auto s = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}}, n);
    sim::GameState& st = s.state();
    ASSERT_TRUE(sim::propose_trade_treaty(st, n.pr, "AAA", "BBB", "trade_exemption", 60).ok);
    const std::uint64_t co = company_of(st, n.mr, "AAA");
    ASSERT_TRUE(sim::grant_concession(st, n.pr, "AAA", co, "mkt_aaa", "salt", 120).ok);
    ASSERT_TRUE(sim::declare_embargo(st, "AAA", "BBB").ok);
    EXPECT_FALSE(sim::propose_trade_treaty(st, n.pr, "BBB", "AAA", "tariff_reduction", 60).ok) << "no new treaty across an embargo";
    for (int m = 0; m < 6; ++m) {
        month(s);
        ASSERT_EQ(salt_in(st, "bbb"), 0) << "neither the treaty nor the privilege opens an embargo";
    }
    ASSERT_TRUE(sim::lift_embargo(st, "AAA", "BBB").ok);
    add_war(st, "AAA", "BBB");
    for (int m = 0; m < 4; ++m) {
        month(s);
        ASSERT_EQ(salt_in(st, "bbb"), 0) << "nor a war";
        ASSERT_FALSE(st.trade_links.at("lnk_mkt_aaa_mkt_bbb_land").open);
    }
}

// Duties do not lift a capacity: a link still carries at most its tonnes.
TEST(Policy, CapacitiesHold) {
    Net n;
    n.tr.land.capacity = sim::kUnit / 5;
    auto s = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}}, n);
    ASSERT_TRUE(sim::set_tariff(s.state(), n.pr, "BBB", "import", 50).ok);
    for (int m = 0; m < 12; ++m) {
        month(s);
        ASSERT_LE(s.state().trade_links.at("lnk_mkt_aaa_mkt_bbb_land").used, n.tr.land.capacity);
    }
}

// The 1444 world: the AI reviews its duties once a year by its rule; books balance; deterministic.
TEST(Policy, WorldAiIsDeterministicAndBooksBalance) {
    auto a = game_1444(), b = game_1444();
    const auto pr = policy_rules();
    for (int m = 0; m < 24; ++m) {
        month(a);
        month(b);
        const sim::GameState& st = a.state();
        int parties = 0;
        for (const auto& [tag, c] : st.countries) parties += c.trade_balance != 0 || c.customs != 0 ? 1 : 0;
        // Each party's net converted once (half a thousandth), read back in d.c.
        EXPECT_LE(std::abs(books(st)), 2 * (parties + static_cast<int>(st.merchants.size()))) << "month " << m;
    }
    EXPECT_EQ(a.checksum(), b.checksum());
    int taxing = 0;
    sim::Money customs = 0;
    for (const auto& [tag, p] : a.state().trade_policies) {
        if (tag == "VEN") continue;
        EXPECT_EQ(sim::from_serial(p.since).month, 1) << tag << ": the AI changes its duties only in January";
        if (p.import_permille > 0) {
            ++taxing;
            EXPECT_EQ(p.import_permille, pr.ai_revenue_tariff_permille);
        }
    }
    for (const auto& [tag, c] : a.state().countries) customs += sim::to_account(a.state(), tag, c.customs);
    RecordProperty("ai_states_with_import_duty", taxing);
    RecordProperty("customs_last_month_dc_milli", static_cast<int>(customs));
}

// Saves keep duties, concessions and treaties; nothing doubles; format 13 migrates.
TEST(Policy, SaveLoadAndMigration) {
    const auto pr = policy_rules();
    const auto mr = merchant_rules();
    auto s = game_1444();
    sim::GameState& st = s.state();
    ASSERT_TRUE(sim::set_tariff(st, pr, "VEN", "import", 100).ok);
    ASSERT_TRUE(sim::set_tariff(st, pr, "VEN", "export", 50, "salt").ok);
    // Capital enough for the concession's fee (a ducat a year, ten years).
    const sim::Money capital = mr.company_capital_min + pr.concession_fee_per_year * 10;
    ASSERT_GE(st.countries.at("VEN").treasury, capital) << "Venice can found a company";
    const std::uint64_t co = company_of(st, mr, "VEN", capital);
    const std::string market = st.province_goods.at(st.campaign.nation("VEN")->capital).market;
    ASSERT_TRUE(sim::grant_concession(st, pr, "VEN", co, market, "cloth", 120).ok) << sim::can_grant_concession(st, pr, "VEN", co, market, "cloth", 120).reason;
    s.advance(60);
    const auto dir = test::temp_dir("policy_save");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "p.json", error)) << error;
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "p.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    install(*back, true);
    EXPECT_EQ(back->checksum(), s.checksum());
    EXPECT_EQ(back->state().trade_policies.at("VEN").import_permille, 100);
    EXPECT_EQ(back->state().trade_policies.at("VEN").goods.at("salt").second, 50);
    EXPECT_EQ(back->state().concessions.size(), st.concessions.size());
    s.advance(300);
    back->advance(300);
    EXPECT_EQ(back->checksum(), s.checksum()) << "no duty or concession doubled, the same January";

    auto old = game_1444(false);
    old.advance(30);
    ASSERT_TRUE(sim::write_save(old, {}, dir / "old.json", error)) << error;
    nlohmann::json root;
    {
        std::ifstream in(dir / "old.json");
        root = nlohmann::json::parse(in);
    }
    root["meta"]["format"] = 13;
    // A save of that format had the prices of before the rescale of format 15 (docs/economy_integration.md): /20.
    for (auto& [id, mk] : root["state"]["goods"]["markets"].items())
        for (auto& [g, a] : mk["goods"].items()) a[0] = a[0].get<std::int64_t>() / 20;
    if (root["state"]["goods"].contains("links"))
        for (auto& [id, l] : root["state"]["goods"]["links"].items()) l["cost"] = l["cost"].get<std::int64_t>() / 20;
    if (root["state"]["goods"].contains("contracts"))
        for (auto& [id, k] : root["state"]["goods"]["contracts"].items()) k["price"] = k["price"].get<std::int64_t>() / 20;
    for (const char* key : {"policies", "concessions", "next_concession_id"}) root["state"]["goods"].erase(key);
    std::ofstream(dir / "old.json") << root.dump();
    auto migrated = sim::load_save(dir / "old.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(migrated.has_value()) << error;
    // The old save held prices twenty times smaller: what /20 dropped, the reference drops too.
    for (auto& [id, mk] : old.state().markets)
        for (auto& [g, mg] : mk.goods) mg.price_micro = mg.price_micro / 20 * 20;
    for (auto& [id, l] : old.state().trade_links) l.cost_micro = l.cost_micro / 20 * 20;
    for (auto& [id, k] : old.state().contracts) k.price_micro = k.price_micro / 20 * 20;
    EXPECT_EQ(migrated->checksum(), old.checksum()) << "format 13 reads as it was";
    install(*migrated, true);
    migrated->advance(60);
}

// Why the companies and loans of phase 4 do not appear in the 1444 world: the measures.
TEST(Policy, Phase4LimitsMeasured) {
    auto s = game_1444();
    const auto mr = merchant_rules();
    sim::Money unfunded = 0;
    for (int m = 0; m < 24; ++m) {
        month(s);
        for (const auto& [id, x] : s.state().merchants) unfunded += x.month.unfunded;
    }
    double best = 0;
    std::string richest;
    for (const auto& [tag, c] : s.state().countries) {
        if (tag == "VEN" || sim::provinces_held(s.state(), tag) == 0 || c.last_month.income() <= 0) continue;
        const double months = static_cast<double>(sim::treasury_account(s.state(), tag)) / static_cast<double>(c.last_month.income());
        if (months > best) {
            best = months;
            richest = tag;
        }
    }
    RecordProperty("unfunded_dc_milli_in_24_months", static_cast<int>(unfunded));
    RecordProperty("best_ai_treasury_months_x10", static_cast<int>(best * 10));
    RecordProperty("company_threshold_months", mr.ai_company_treasury_months);
    std::cout << "richest AI treasury: " << richest << " " << best << " months of income; unfunded " << unfunded << " thousandths of d.c.\n";
}

// The cost of the trade policy on the 1444 world.
TEST(Policy, Performance) {
    auto plain = game_1444(false), with = game_1444(true);
    const auto a0 = std::chrono::steady_clock::now();
    plain.advance(365);
    const auto a1 = std::chrono::steady_clock::now();
    with.advance(365);
    const auto a2 = std::chrono::steady_clock::now();
    const double without_ms = std::chrono::duration<double, std::milli>(a1 - a0).count(), with_ms = std::chrono::duration<double, std::milli>(a2 - a1).count();
    RecordProperty("year_without_policy_ms", static_cast<int>(without_ms));
    RecordProperty("year_with_policy_ms", static_cast<int>(with_ms));
    EXPECT_LT(with_ms, without_ms + 12 * 20.0) << without_ms << " ms without, " << with_ms << " ms with";
}

// The AI's January review, by its rule: a revenue duty when the treasury is low (essential goods
// exempt), lifted when it is ample, nothing in between and nothing in the other months.
TEST(Policy, AiReviewsItsDutiesInJanuary) {
    Net n;
    n.pr = policy_rules();  // the real thresholds
    n.pr.ai_minimum_imports = std::numeric_limits<sim::Money>::max();  // the revenue motive alone (protection: test_economy_integration.cpp)
    auto s = network({"AAA", "BBB", "CCC"}, {"aaa"}, {{"aaa", "bbb", "land", 100}}, n);
    sim::GameState& st = s.state();
    for (int m = 0; m < 3; ++m) month(s);  // a month of accounts first: income is known
    const sim::Money income = st.countries.at("AAA").last_month.income();
    ASSERT_GT(income, 0);
    st.countries.at("AAA").treasury = income;       // a month of income: low
    st.countries.at("BBB").treasury = income * 12;  // between the thresholds
    st.countries.at("CCC").treasury = income * 100; // ample
    ASSERT_TRUE(sim::set_tariff(st, n.pr, "CCC", "import", 250).ok);
    const int march = sim::from_serial(st.today).month;
    while (sim::from_serial(st.today).month != 1 || st.today == 0) {
        month(s);
        if (sim::from_serial(st.today).month != 1) {
            EXPECT_EQ(st.trade_policies.count("AAA"), 0u) << "no change before January";
            st.countries.at("AAA").treasury = income;
            st.countries.at("BBB").treasury = income * 12;
            st.countries.at("CCC").treasury = income * 100;
        }
    }
    (void)march;
    EXPECT_EQ(st.trade_policies.at("AAA").import_permille, n.pr.ai_revenue_tariff_permille);
    EXPECT_EQ(st.trade_policies.at("AAA").goods.at("grain").first, 0) << "bread enters free";
    EXPECT_EQ(st.trade_policies.count("BBB"), 0u) << "between the thresholds: unchanged";
    EXPECT_EQ(st.trade_policies.at("CCC").import_permille, 0) << "ample treasury: lifted";
}
