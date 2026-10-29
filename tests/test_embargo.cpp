// Trade embargoes, Trade phase 3.1 (docs/trade.md): promulgated and revoked by a
// state, they forbid every exchange of goods between it and its target, in a
// market and between markets, along any route; apart from war and blockades.

#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>
#include <set>

#include <nlohmann/json.hpp>

#include "sim/ai.hpp"
#include "sim/currency.hpp"
#include "sim/diplomacy.hpp"
#include "sim/economy.hpp"
#include "sim/goods.hpp"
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

const world::WorldMap& world_map() {
    static const world::WorldMap map = [] {
        std::string error;
        auto m = world::read_world_map(test::source_dir() / "data/geo/build/world.aegeo", error);
        EXPECT_TRUE(m.has_value()) << error;
        return m ? std::move(*m) : world::WorldMap{};
    }();
    return map;
}

void install(sim::Simulation& s) {
    sim::install_core_rules(s);
    const auto er = economy_rules();
    sim::install_economy(s, er, &world_map());
    sim::install_currencies(s, currency_rules());
    const auto tr = trade_rules();
    sim::install_goods(s, goods_rules(), &world_map(), &tr);
    sim::install_economic_ai(s, er);
}

sim::Simulation game_1444() {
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

// One province per state ("AAA" holds "aaa"); markets as grouped (default: one each),
// links between the markets of the given provinces.
sim::Simulation network(const std::vector<std::string>& tags, const std::set<std::string>& coastal, const std::vector<LinkSpec>& links,
                        std::vector<std::vector<std::string>> groups = {}) {
    const auto gr = goods_rules();
    const auto tr = trade_rules();
    world::Campaign c;
    c.start_date = "1444-01-01";
    const bool alone = groups.empty();
    for (const std::string& t : tags) {
        world::Nation n;
        n.tag = t;
        n.name = "Stato " + t;
        c.nations.push_back(n);
        c.provinces[province_of(t)].owner = t;
        if (alone) groups.push_back({province_of(t)});
    }
    sim::Setup setup;
    setup.scenario = "test";
    sim::Simulation s(std::move(c), setup);
    sim::install_economy(s, economy_rules(), nullptr);
    for (auto& [id, p] : s.state().provinces) {
        p.development = 10;
        p.coastal = coastal.count(id) > 0;
    }
    sim::install_currencies(s, currency_rules());
    sim::build_markets(s.state(), gr, groups);
    for (const LinkSpec& l : links) {
        const std::string ma = s.state().province_goods.at(l.a).market, mb = s.state().province_goods.at(l.b).market;
        const std::string a = std::min(ma, mb), b = std::max(ma, mb);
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
    sim::install_goods(s, gr, nullptr, &tr);
    for (auto& [tag, ce] : s.state().countries) ce.treasury = 100'000 * sim::kDucat;
    // Salt only on the coasts: a stock to sell from the start.
    for (const std::string& p : coastal) s.state().province_goods[p].goods["salt"].stock = 40 * sim::kUnit;
    return s;
}

void month(sim::Simulation& s) {
    const auto m = s.state().months_run;
    while (s.state().months_run == m) s.advance(1);
}

void add_war(sim::GameState& s, const std::string& a, const std::string& b) { s.campaign.relations.push_back({"war", a, b, "", "game", "", ""}); }
void end_war(sim::GameState& s, const std::string& a, const std::string& b) {
    auto& rel = s.campaign.relations;
    rel.erase(std::remove_if(rel.begin(), rel.end(), [&](const world::Relation& r) { return r.type == "war" && ((r.a == a && r.b == b) || (r.a == b && r.b == a)); }), rel.end());
}

sim::Quantity salt(const sim::GameState& s, const std::string& p, sim::Quantity sim::GoodFlow::*field) { return s.province_goods.at(p).goods.at("salt").*field; }

bool flow_between(const sim::GameState& s, const std::string& from, const std::string& to) {
    for (const sim::TradeFlow& f : s.trade_flows)
        if (f.from == from && f.to == to) return true;
    return false;
}

// AAA (coast, salt) — CCC — BBB, by land: BBB's only way to AAA is through CCC's market.
sim::Simulation line(bool ccc_coastal = false) {
    std::set<std::string> coast{"aaa"};
    if (ccc_coastal) coast.insert("ccc");
    return network({"AAA", "BBB", "CCC"}, coast, {{"aaa", "ccc", "land", 100}, {"ccc", "bbb", "land", 100}});
}

}  // namespace

// 1. Promulgated: in force, both ways for trade, listed for both states, recorded.
TEST(Embargo, IsPromulgated) {
    auto s = network({"AAA", "BBB"}, {}, {});
    sim::GameState& st = s.state();
    ASSERT_TRUE(sim::can_declare_embargo(st, "AAA", "BBB").ok);
    ASSERT_TRUE(sim::declare_embargo(st, "AAA", "BBB").ok);
    const sim::Treaty* e = sim::embargo_by(st, "AAA", "BBB");
    ASSERT_NE(e, nullptr);
    EXPECT_EQ(e->type, "embargo");
    EXPECT_EQ(e->since, st.today);
    EXPECT_EQ(e->until, 0) << "in force until revoked";
    EXPECT_TRUE(sim::embargoed(st, "AAA", "BBB"));
    EXPECT_TRUE(sim::embargoed(st, "BBB", "AAA")) << "trade is forbidden both ways";
    EXPECT_EQ(sim::embargo_by(st, "BBB", "AAA"), nullptr) << "the target is not the author of an embargo";
    EXPECT_EQ(sim::embargoes_by(st, "AAA"), std::vector<std::string>{"BBB"});
    EXPECT_EQ(sim::embargoes_against(st, "BBB"), std::vector<std::string>{"AAA"});
    EXPECT_TRUE(sim::embargoes_by(st, "BBB").empty());
    EXPECT_EQ(st.log.back().kind, "embargo");
    EXPECT_EQ(st.diplomatic_history.back().kind, "embargo");
}

// 2. Not twice; not against oneself or an unknown state; the target may answer with its own.
TEST(Embargo, CannotBeDuplicated) {
    auto s = network({"AAA", "BBB"}, {}, {});
    sim::GameState& st = s.state();
    ASSERT_TRUE(sim::declare_embargo(st, "AAA", "BBB").ok);
    const auto again = sim::declare_embargo(st, "AAA", "BBB");
    EXPECT_FALSE(again.ok);
    EXPECT_NE(again.reason.find("già in vigore"), std::string::npos) << again.reason;
    EXPECT_FALSE(sim::declare_embargo(st, "AAA", "AAA").ok);
    EXPECT_FALSE(sim::declare_embargo(st, "AAA", "ZZZ").ok);
    EXPECT_FALSE(sim::declare_embargo(st, "", "BBB").ok);
    int count = 0;
    for (const sim::Treaty& t : st.treaties) count += t.type == "embargo" ? 1 : 0;
    EXPECT_EQ(count, 1);
    EXPECT_TRUE(sim::declare_embargo(st, "BBB", "AAA").ok) << "an embargo of the other side is a different one";
    EXPECT_FALSE(sim::can_lift_embargo(st, "CCC", "AAA").ok);
}

// 3. No direct exchange: neither between markets nor inside a market they share.
TEST(Embargo, BlocksDirectTrade) {
    auto open = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}});
    auto shut = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}});
    ASSERT_TRUE(sim::declare_embargo(shut.state(), "AAA", "BBB").ok);
    sim::Quantity open_in = 0;
    for (int m = 0; m < 12; ++m) {
        month(open);
        month(shut);
        open_in += salt(open.state(), "bbb", &sim::GoodFlow::imported);
        ASSERT_EQ(salt(shut.state(), "bbb", &sim::GoodFlow::imported), 0) << "month " << m;
        ASSERT_FALSE(flow_between(shut.state(), "mkt_aaa", "mkt_bbb"));
        EXPECT_EQ(shut.state().countries.at("BBB").trade_balance, 0) << "nothing bought, nothing paid";
    }
    EXPECT_GT(open_in, 0) << "without the embargo the salt goes";
    // In one market: the exchanges among its provinces skip the forbidden pair.
    auto together = network({"AAA", "BBB"}, {"aaa"}, {}, {{"aaa", "bbb"}});
    auto apart = network({"AAA", "BBB"}, {"aaa"}, {}, {{"aaa", "bbb"}});
    ASSERT_TRUE(sim::declare_embargo(apart.state(), "BBB", "AAA").ok) << "either side's embargo forbids it";
    sim::Quantity bought = 0;
    for (int m = 0; m < 6; ++m) {
        month(together);
        month(apart);
        bought += salt(together.state(), "bbb", &sim::GoodFlow::bought);
        ASSERT_EQ(salt(apart.state(), "bbb", &sim::GoodFlow::bought), 0);
        ASSERT_EQ(salt(apart.state(), "aaa", &sim::GoodFlow::sold), 0);
    }
    EXPECT_GT(bought, 0);
}

// 4-5. Not through a third market either; the third state keeps trading with both, and
// what it buys it consumes: it does not sell the target the embargoed state's goods.
TEST(Embargo, BlocksTradeThroughThirdStatesAndKeepsTheRest) {
    auto s = line();
    ASSERT_TRUE(sim::declare_embargo(s.state(), "AAA", "BBB").ok);
    sim::Quantity to_ccc = 0;
    for (int m = 0; m < 12; ++m) {
        month(s);
        const sim::GameState& st = s.state();
        ASSERT_FALSE(flow_between(st, "mkt_aaa", "mkt_bbb")) << "not along the route through CCC";
        ASSERT_EQ(salt(st, "bbb", &sim::GoodFlow::imported), 0) << "only AAA has salt";
        ASSERT_EQ(salt(st, "ccc", &sim::GoodFlow::exported), 0) << "CCC does not resell AAA's salt";
        to_ccc += salt(st, "ccc", &sim::GoodFlow::imported);
    }
    EXPECT_GT(to_ccc, 0) << "AAA still sells to CCC";
    // With salt of its own, CCC sells it to BBB: lawful trade goes on.
    auto t = line(true);
    ASSERT_TRUE(sim::declare_embargo(t.state(), "AAA", "BBB").ok);
    sim::Quantity from_ccc = 0;
    for (int m = 0; m < 12; ++m) {
        month(t);
        ASSERT_FALSE(flow_between(t.state(), "mkt_aaa", "mkt_bbb"));
        from_ccc += salt(t.state(), "bbb", &sim::GoodFlow::imported);
    }
    EXPECT_GT(from_ccc, 0);
}

// 6. Effects through supply and demand only: the target lacks more and pays more, the
// promulgating state sells less and its own price is no higher.
TEST(Embargo, EffectsComeFromSupplyAndDemand) {
    auto open = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}});
    auto shut = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}});
    ASSERT_TRUE(sim::declare_embargo(shut.state(), "AAA", "BBB").ok);
    sim::Quantity unmet_open = 0, unmet_shut = 0, sold_open = 0, sold_shut = 0;
    for (int m = 0; m < 12; ++m) {
        month(open);
        month(shut);
        unmet_open += salt(open.state(), "bbb", &sim::GoodFlow::unmet);
        unmet_shut += salt(shut.state(), "bbb", &sim::GoodFlow::unmet);
        sold_open += salt(open.state(), "aaa", &sim::GoodFlow::exported);
        sold_shut += salt(shut.state(), "aaa", &sim::GoodFlow::exported);
    }
    EXPECT_GT(unmet_shut, unmet_open);
    EXPECT_LT(sold_shut, sold_open);
    const auto price = [](const sim::Simulation& x, const std::string& m) { return x.state().markets.at(m).goods.at("salt").price_micro; };
    EXPECT_GE(price(shut, "mkt_bbb"), price(open, "mkt_bbb")) << "the target's salt is scarcer";
    EXPECT_LE(price(shut, "mkt_aaa"), price(open, "mkt_aaa")) << "what AAA cannot sell stays at home";
    const auto gr = goods_rules();
    EXPECT_LE(price(shut, "mkt_bbb"), gr.good("salt")->base_price_micro * gr.price_max_permille / 1000) << "the bounds of phase 2 hold";
}

// 7. Nothing made or doubled: every stock adds up, what leaves arrives, money balances.
TEST(Embargo, CreatesNeitherGoodsNorMoney) {
    auto s = network({"AAA", "BBB", "CCC"}, {"aaa", "ccc"}, {{"aaa", "bbb", "land", 100}, {"aaa", "ccc", "land", 100}, {"bbb", "ccc", "land", 100}},
                     {{"aaa", "bbb"}, {"ccc"}});
    ASSERT_TRUE(sim::declare_embargo(s.state(), "AAA", "BBB").ok);
    for (int m = 0; m < 12; ++m) {
        std::map<std::string, std::map<std::string, sim::Quantity>> before;
        for (const auto& [id, p] : s.state().province_goods)
            for (const auto& [g, f] : p.goods) before[id][g] = f.stock;
        month(s);
        const sim::GameState& st = s.state();
        sim::Quantity in = 0, out = 0, bought = 0, sold = 0;
        for (const auto& [id, p] : st.province_goods)
            for (const auto& [g, f] : p.goods) {
                ASSERT_GE(f.stock, 0);
                ASSERT_EQ(before[id][g] + f.produced + f.bought + f.imported - f.consumed - f.sold - f.exported - f.spoiled, f.stock) << id << " " << g;
                in += f.imported;
                out += f.exported;
                bought += f.bought;
                sold += f.sold;
            }
        EXPECT_EQ(in, out);
        EXPECT_EQ(bought, sold);
        sim::Money net = 0;
        for (const auto& [tag, c] : st.countries) net += sim::to_account(st, tag, c.trade_balance);
        EXPECT_EQ(net, 0) << "month " << m << ": every currency at par here, no rounding";
        EXPECT_EQ(salt(st, "bbb", &sim::GoodFlow::bought), 0) << "not from AAA in their shared market";
    }
}

// 8. Revoked: trade comes back when nothing else forbids it.
TEST(Embargo, RevocationRestoresTrade) {
    auto s = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}});
    sim::GameState& st = s.state();
    ASSERT_TRUE(sim::declare_embargo(st, "AAA", "BBB").ok);
    for (int m = 0; m < 4; ++m) month(s);
    EXPECT_EQ(salt(st, "bbb", &sim::GoodFlow::imported), 0);
    ASSERT_TRUE(sim::can_lift_embargo(st, "AAA", "BBB").ok);
    ASSERT_TRUE(sim::lift_embargo(st, "AAA", "BBB").ok);
    EXPECT_FALSE(sim::embargoed(st, "AAA", "BBB"));
    EXPECT_EQ(st.log.back().kind, "embargo_lifted");
    EXPECT_FALSE(sim::lift_embargo(st, "AAA", "BBB").ok) << "nothing left to revoke";
    sim::Quantity after = 0;
    for (int m = 0; m < 6; ++m) {
        month(s);
        after += salt(st, "bbb", &sim::GoodFlow::imported);
    }
    EXPECT_GT(after, 0);
}

// 9. Embargo, war and blockade are kept apart: an embargo closes no link (others still use
// it), revoking it reopens nothing war or a blockade keeps closed.
TEST(Embargo, KeptApartFromWarAndBlockades) {
    const auto tr = trade_rules();
    // Only AAA makes salt: BBB needs it, by the sea link (declared here, so no coast is needed for it).
    auto s = network({"AAA", "BBB", "CCC"}, {"aaa"}, {{"aaa", "bbb", "sea", 300, {4}}, {"bbb", "ccc", "land", 100}});
    sim::GameState& st = s.state();
    sim::TradeRoutes routes;
    ASSERT_TRUE(sim::declare_embargo(st, "AAA", "BBB").ok);
    routes.refresh(st, tr);
    EXPECT_TRUE(st.trade_links.at("lnk_mkt_aaa_mkt_bbb_sea").open) << "an embargo is not a closed link";
    EXPECT_TRUE(st.trade_links.at("lnk_mkt_aaa_mkt_bbb_sea").closed.empty());
    // War on top: closed for war; revoking the embargo does not reopen it.
    add_war(st, "AAA", "BBB");
    routes.refresh(st, tr);
    EXPECT_EQ(st.trade_links.at("lnk_mkt_aaa_mkt_bbb_sea").closed, "war");
    ASSERT_TRUE(sim::lift_embargo(st, "AAA", "BBB").ok);
    routes.refresh(st, tr);
    EXPECT_FALSE(st.trade_links.at("lnk_mkt_aaa_mkt_bbb_sea").open) << "the war still closes it";
    for (int m = 0; m < 4; ++m) {
        month(s);
        ASSERT_EQ(salt(st, "bbb", &sim::GoodFlow::imported), 0);
    }
    // Peace, but a blockade of the zone by an enemy of BBB: still closed, for the blockade.
    end_war(st, "AAA", "BBB");
    add_war(st, "CCC", "BBB");
    sim::set_naval_blockade(st, 4, "CCC");
    routes.refresh(st, tr);
    EXPECT_EQ(st.trade_links.at("lnk_mkt_aaa_mkt_bbb_sea").closed, "blockade");
    ASSERT_TRUE(sim::declare_embargo(st, "AAA", "BBB").ok);
    ASSERT_TRUE(sim::lift_embargo(st, "AAA", "BBB").ok);
    routes.refresh(st, tr);
    EXPECT_EQ(st.trade_links.at("lnk_mkt_aaa_mkt_bbb_sea").closed, "blockade") << "revoking an embargo does not lift a blockade";
    // All three gone: open again, and the salt goes.
    sim::lift_naval_blockade(st, 4);
    end_war(st, "CCC", "BBB");
    routes.refresh(st, tr);
    EXPECT_TRUE(st.trade_links.at("lnk_mkt_aaa_mkt_bbb_sea").open);
    sim::Quantity after = 0;
    for (int m = 0; m < 6; ++m) {
        month(s);
        after += salt(st, "bbb", &sim::GoodFlow::imported);
    }
    EXPECT_GT(after, 0);
}

// 10. Saved and loaded with the treaties (no new format); the checksum holds them.
TEST(Embargo, SaveLoadAndChecksum) {
    auto s = game_1444();
    sim::GameState& st = s.state();
    const auto before = s.checksum();
    ASSERT_TRUE(sim::declare_embargo(st, "VEN", "GEN").ok);
    EXPECT_NE(s.checksum(), before) << "an embargo is part of the state";
    ASSERT_TRUE(sim::declare_embargo(st, "FIR", "MIL").ok);
    s.advance(90);
    const auto dir = test::temp_dir("embargo_save");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "e.json", error)) << error;
    {
        std::ifstream in(dir / "e.json");
        const auto root = nlohmann::json::parse(in);
        EXPECT_EQ(root["meta"]["format"].get<int>(), sim::kSaveFormat);
        // Embargoes are treaties: saved with them, no structure of their own.
        int embargoes = 0;
        for (const auto& t : root["state"]["treaties"]) embargoes += t.value("type", "") == "embargo" ? 1 : 0;
        EXPECT_EQ(embargoes, 2);
    }
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "e.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    install(*back);
    EXPECT_EQ(back->checksum(), s.checksum());
    EXPECT_NE(sim::embargo_by(back->state(), "VEN", "GEN"), nullptr);
    EXPECT_EQ(sim::embargoes_by(back->state(), "FIR"), std::vector<std::string>{"MIL"});
    EXPECT_EQ(sim::embargo_pairs(back->state()), sim::embargo_pairs(st)) << "the restrictions are rebuilt from the save";
    s.advance(180);
    back->advance(180);
    EXPECT_EQ(back->checksum(), s.checksum()) << "no divergence after loading";
}

// 11. The same result whatever the order embargoes were promulgated in.
TEST(Embargo, DeterministicAndIndependentOfOrder) {
    const std::vector<LinkSpec> links{{"aaa", "bbb", "land", 100}, {"aaa", "ccc", "land", 100}, {"ccc", "ddd", "land", 100}, {"bbb", "ddd", "land", 100}};
    auto x = network({"AAA", "BBB", "CCC", "DDD"}, {"aaa", "ccc"}, links);
    auto y = network({"AAA", "BBB", "CCC", "DDD"}, {"aaa", "ccc"}, links);
    ASSERT_TRUE(sim::declare_embargo(x.state(), "AAA", "BBB").ok);
    ASSERT_TRUE(sim::declare_embargo(x.state(), "CCC", "DDD").ok);
    ASSERT_TRUE(sim::declare_embargo(y.state(), "CCC", "DDD").ok);
    ASSERT_TRUE(sim::declare_embargo(y.state(), "AAA", "BBB").ok);
    x.advance(300);
    y.advance(300);
    for (const auto& [id, p] : x.state().province_goods)
        for (const auto& [g, f] : p.goods) {
            const sim::GoodFlow& h = y.state().province_goods.at(id).goods.at(g);
            ASSERT_EQ(f.stock, h.stock) << id << " " << g;
            ASSERT_EQ(f.imported, h.imported) << id << " " << g;
        }
    for (const auto& [tag, c] : x.state().countries) EXPECT_EQ(c.treasury, y.state().countries.at(tag).treasury) << tag;
    auto a = game_1444(), b = game_1444();
    for (sim::Simulation* w : {&a, &b}) ASSERT_TRUE(sim::declare_embargo(w->state(), "VEN", "GEN").ok);
    a.advance(200);
    b.advance(200);
    EXPECT_EQ(a.checksum(), b.checksum());
}
