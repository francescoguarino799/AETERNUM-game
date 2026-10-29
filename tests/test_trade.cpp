// Trade networks, transport and flows between markets, Trade phase 3
// (docs/trade.md): links from the map, cheapest routes, costs and capacities,
// flows that only move existing goods, payments through the currencies, war and
// blockades, saves, and the markets of phase 2 that keep working.

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <set>

#include <nlohmann/json.hpp>

#include "sim/ai.hpp"
#include "sim/currency.hpp"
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
    EXPECT_TRUE(r.has_value()) << (log.items().empty() ? "" : log.items().front().message);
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

void install(sim::Simulation& s, bool trade, bool ai) {
    sim::install_core_rules(s);
    const auto er = economy_rules();
    sim::install_economy(s, er, &world_map());
    sim::install_currencies(s, currency_rules());
    const auto tr = trade_rules();
    sim::install_goods(s, goods_rules(), &world_map(), trade ? &tr : nullptr);
    if (ai) sim::install_economic_ai(s, er);
}

sim::Simulation game_1444(bool trade = true, bool ai = true) {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    sim::Simulation s(std::move(*c), setup);
    sim::schedule_documented_events(s);
    install(s, trade, ai);
    return s;
}

struct LinkSpec {
    std::string a, b, mode;
    int km = 100;
    std::vector<std::uint32_t> zones{};
};

// One province and one market per state: "AAA" holds "aaa" in market "mkt_aaa".
// The links are given, with the costs and capacities of the rules.
sim::Simulation network(const std::vector<std::string>& tags, const std::set<std::string>& coastal, const std::vector<LinkSpec>& links,
                        const sim::GoodsRules& gr, const sim::TradeRules& tr) {
    world::Campaign c;
    c.start_date = "1444-01-01";
    std::vector<std::vector<std::string>> groups;
    for (const std::string& t : tags) {
        world::Nation n;
        n.tag = t;
        n.name = "Stato " + t;
        c.nations.push_back(n);
        std::string p = t;
        for (char& ch : p) ch = static_cast<char>(ch - 'A' + 'a');
        c.provinces[p].owner = t;
        groups.push_back({p});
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
    sim::install_goods(s, gr, nullptr, &tr);
    for (auto& [tag, ce] : s.state().countries) ce.treasury = 100'000 * sim::kDucat;
    return s;
}

std::size_t market_index(const sim::GameState& s, const std::string& id) {
    std::size_t i = 0;
    for (const auto& [mid, m] : s.markets) {
        if (mid == id) return i;
        ++i;
    }
    return i;
}

std::vector<std::string> route_markets(const sim::GameState& s, const sim::Route& r, const std::string& from) {
    std::vector<const sim::TradeLink*> links;
    for (const auto& [id, l] : s.trade_links) links.push_back(&l);
    std::vector<std::string> out{from};
    for (const std::size_t li : r.links) out.push_back(links[li]->a == out.back() ? links[li]->b : links[li]->a);
    return out;
}

void add_war(sim::GameState& s, const std::string& a, const std::string& b) { s.campaign.relations.push_back({"war", a, b, "", "game", "", ""}); }

void end_war(sim::GameState& s, const std::string& a, const std::string& b) {
    auto& rel = s.campaign.relations;
    rel.erase(std::remove_if(rel.begin(), rel.end(), [&](const world::Relation& r) { return r.type == "war" && ((r.a == a && r.b == b) || (r.a == b && r.b == a)); }), rel.end());
}

void month(sim::Simulation& s) {
    const auto m = s.state().months_run;
    while (s.state().months_run == m) s.advance(1);
}

// The army that eats more grain than "bbb" grows: a deficit next door to a surplus.
void hungry_army(sim::GameState& s, const std::string& province) {
    sim::Army a;
    a.id = 1;
    a.owner = "BBB";
    a.province = province;
    sim::Regiment r;
    r.men = 3000;
    a.regiments = {r};
    s.armies[1] = a;
}

}  // namespace

// 1. The land network of the 1444 world is the same every time, and every land link
// joins two markets whose provinces share a border.
TEST(Trade, LandNetworkIsDeterministicAndFollowsBorders) {
    const auto a = game_1444(true, false), b = game_1444(true, false);
    ASSERT_EQ(a.state().trade_links.size(), b.state().trade_links.size());
    for (const auto& [id, l] : a.state().trade_links) {
        ASSERT_TRUE(b.state().trade_links.count(id)) << id;
        EXPECT_EQ(b.state().trade_links.at(id).km, l.km);
        EXPECT_EQ(b.state().trade_links.at(id).cost_micro, l.cost_micro);
    }
    const sim::GameState& s = a.state();
    std::map<std::string, std::size_t> index;
    for (std::size_t i = 0; i < world_map().provinces.size(); ++i) index[world_map().provinces[i].id] = i;
    int land = 0, sea = 0;
    for (const auto& [id, l] : s.trade_links) {
        EXPECT_LT(l.a, l.b) << id;
        EXPECT_NE(l.a, l.b);
        if (l.mode == "sea") {
            ++sea;
            continue;
        }
        ++land;
        bool border = false;
        for (const std::string& p : s.markets.at(l.a).provinces) {
            const auto it = index.find(p);
            if (it == index.end()) continue;
            for (const std::uint32_t n : world_map().provinces[it->second].neighbors)
                if (s.province_goods.at(world_map().provinces[n].id).market == l.b) border = true;
        }
        EXPECT_TRUE(border) << id << ": a land link only across a border";
    }
    EXPECT_GT(land, 100);
    EXPECT_GT(sea, 50);
    RecordProperty("markets", static_cast<int>(s.markets.size()));
    RecordProperty("land_links", land);
    RecordProperty("sea_links", sea);
}

// 2. Sea links only between coastal markets on sailed zones; no global web of coasts.
TEST(Trade, SeaLinksAreCoastalAndLocal) {
    const auto g = game_1444(true, false);
    const sim::GameState& s = g.state();
    const auto tr = trade_rules();
    std::map<std::string, std::set<std::uint32_t>> zones_of;  // market -> zones of its coasts
    for (const world::ProvinceRecord& p : world_map().provinces)
        if (const auto pg = s.province_goods.find(p.id); pg != s.province_goods.end())
            for (const std::uint32_t z : p.sea_zones) zones_of[pg->second.market].insert(z);
    std::size_t sea = 0;
    for (const auto& [id, l] : s.trade_links) {
        if (l.mode != "sea") continue;
        ++sea;
        ASSERT_FALSE(l.zones.empty()) << id;
        for (const std::uint32_t z : l.zones)
            EXPECT_EQ(std::count(tr.unsailed_categories.begin(), tr.unsailed_categories.end(), world_map().sea_zones[z].category), 0) << id << ": the open ocean is not sailed";
        // Each end touches one of the link's zones.
        EXPECT_TRUE(zones_of[l.a].count(l.zones.front()) || zones_of[l.a].count(l.zones.back())) << id;
        EXPECT_TRUE(zones_of[l.b].count(l.zones.front()) || zones_of[l.b].count(l.zones.back())) << id;
    }
    // Local: one zone, or two zones that touch (a passage between them in the map).
    for (const auto& [id, l] : s.trade_links) {
        if (l.mode != "sea") continue;
        ASSERT_LE(l.zones.size(), 2u) << id;
        if (l.zones.size() == 2) {
            bool touching = false;
            for (const world::SeaLink& link : world_map().sea_zones[l.zones[0]].links) touching |= link.zone == l.zones[1];
            EXPECT_TRUE(touching) << id << ": two zones that do not touch";
        }
    }
    RecordProperty("sea_links", static_cast<int>(sea));
    // Inland markets have no sea link.
    for (const auto& [id, l] : s.trade_links)
        if (l.mode == "sea") {
            EXPECT_FALSE(zones_of[l.a].empty());
            EXPECT_FALSE(zones_of[l.b].empty());
        }
}

// 3. A market without links has no route, and none reaches it.
TEST(Trade, IsolatedMarketsHaveNoRoutes) {
    const auto gr = goods_rules();
    const auto tr = trade_rules();
    auto s = network({"AAA", "BBB", "CCC"}, {}, {{"aaa", "bbb", "land", 100}}, gr, tr);
    sim::TradeRoutes routes;
    routes.refresh(s.state(), tr);
    const std::size_t c = market_index(s.state(), "mkt_ccc");
    EXPECT_TRUE(routes.from(c).empty());
    for (std::size_t m = 0; m < routes.markets(); ++m)
        for (const sim::Route& r : routes.from(m)) EXPECT_NE(r.to, c);
    // In the world, markets without any link (islands on the open ocean) are reached by none.
    auto g = game_1444(true, false);
    std::set<std::string> linked;
    for (const auto& [id, l] : g.state().trade_links) {
        linked.insert(l.a);
        linked.insert(l.b);
    }
    sim::TradeRoutes world_routes;
    world_routes.refresh(g.state(), tr);
    std::size_t i = 0, isolated = 0;
    std::set<std::size_t> alone;
    for (const auto& [id, m] : g.state().markets) {
        if (!linked.count(id)) {
            alone.insert(i);
            EXPECT_TRUE(world_routes.from(i).empty()) << id;
            ++isolated;
        }
        ++i;
    }
    for (std::size_t m = 0; m < world_routes.markets(); ++m)
        for (const sim::Route& r : world_routes.from(m)) EXPECT_FALSE(alone.count(r.to));
    RecordProperty("isolated_markets", static_cast<int>(isolated));
}

// 4. The cheapest route, not the shortest in links.
TEST(Trade, CheapestRouteIsChosen) {
    const auto gr = goods_rules();
    const auto tr = trade_rules();
    auto s = network({"AAA", "BBB", "CCC"}, {}, {{"aaa", "bbb", "land", 100}, {"bbb", "ccc", "land", 100}, {"aaa", "ccc", "land", 500}}, gr, tr);
    sim::TradeRoutes routes;
    routes.refresh(s.state(), tr);
    const std::size_t a = market_index(s.state(), "mkt_aaa"), c = market_index(s.state(), "mkt_ccc");
    const sim::Route* to_c = nullptr;
    for (const sim::Route& r : routes.from(a))
        if (r.to == c) to_c = &r;
    ASSERT_NE(to_c, nullptr);
    EXPECT_EQ(route_markets(s.state(), *to_c, "mkt_aaa"), (std::vector<std::string>{"mkt_aaa", "mkt_bbb", "mkt_ccc"}));
    EXPECT_EQ(to_c->cost_micro, 2 * (tr.land.cost_per_link_micro + tr.land.cost_per_100km_micro));
}

// 5. Equal costs: the route through the lower market id, whatever the order of the links.
TEST(Trade, EqualCostsBreakTiesTheSameWay) {
    const auto gr = goods_rules();
    const auto tr = trade_rules();
    const std::vector<LinkSpec> one{{"aaa", "bbb", "land", 100}, {"bbb", "ddd", "land", 100}, {"aaa", "ccc", "land", 100}, {"ccc", "ddd", "land", 100}};
    const std::vector<LinkSpec> two{{"ccc", "ddd", "land", 100}, {"aaa", "ccc", "land", 100}, {"bbb", "ddd", "land", 100}, {"aaa", "bbb", "land", 100}};
    for (const auto& links : {one, two}) {
        auto s = network({"AAA", "BBB", "CCC", "DDD"}, {}, links, gr, tr);
        sim::TradeRoutes routes;
        routes.refresh(s.state(), tr);
        const std::size_t a = market_index(s.state(), "mkt_aaa"), d = market_index(s.state(), "mkt_ddd");
        for (const sim::Route& r : routes.from(a))
            if (r.to == d) EXPECT_EQ(route_markets(s.state(), r, "mkt_aaa")[1], "mkt_bbb");
    }
}

// 6. Cost grows with distance, by the same rule on every link; the sea is cheaper per km.
TEST(Trade, CostFollowsDistance) {
    const auto g = game_1444(true, false);
    const auto tr = trade_rules();
    for (const auto& [id, l] : g.state().trade_links) {
        const sim::TradeRules::Mode& m = l.mode == "land" ? tr.land : tr.sea;
        ASSERT_EQ(l.cost_micro, m.cost_per_link_micro + m.cost_per_100km_micro * l.km / 100) << id;
        ASSERT_EQ(l.capacity, m.capacity);
        ASSERT_GT(l.km, 0) << id;
    }
    EXPECT_LT(tr.sea.cost_per_100km_micro, tr.land.cost_per_100km_micro);
    const auto gr = goods_rules();
    auto s = network({"AAA", "BBB", "CCC"}, {}, {{"aaa", "bbb", "land", 100}, {"aaa", "ccc", "land", 300}}, gr, tr);
    EXPECT_LT(s.state().trade_links.at("lnk_mkt_aaa_mkt_bbb_land").cost_micro, s.state().trade_links.at("lnk_mkt_aaa_mkt_ccc_land").cost_micro);
}

// 9 and 19. Grain goes from a surplus to a deficit next door, and the shortage there shrinks.
TEST(Trade, GoodsFlowFromSurplusToDeficit) {
    const auto gr = goods_rules();
    const auto tr = trade_rules();
    auto with = network({"AAA", "BBB"}, {}, {{"aaa", "bbb", "land", 100}}, gr, tr);
    auto without = network({"AAA", "BBB"}, {}, {}, gr, tr);
    for (sim::Simulation* x : {&with, &without}) {
        hungry_army(x->state(), "bbb");
        x->state().province_goods["aaa"].goods["grain"].stock = 60 * sim::kUnit;
    }
    sim::Quantity imported = 0, unmet_with = 0, unmet_without = 0;
    int supply_with = 0, supply_without = 0;
    for (int m = 0; m < 12; ++m) {
        month(with);
        month(without);
        imported += with.state().province_goods.at("bbb").goods.at("grain").imported;
        unmet_with += with.state().province_goods.at("bbb").goods.at("grain").unmet;
        unmet_without += without.state().province_goods.at("bbb").goods.at("grain").unmet;
        supply_with += with.state().provinces.at("bbb").supply_permille;
        supply_without += without.state().provinces.at("bbb").supply_permille;
    }
    EXPECT_GT(imported, 0) << "grain arrived";
    EXPECT_LT(unmet_with, unmet_without) << "the shortage shrinks";
    EXPECT_GT(supply_with, supply_without) << "and so does its cost in income";
    EXPECT_GT(with.state().province_goods.at("aaa").goods.at("grain").exported + imported, 0);
    bool flow = false;
    for (const sim::TradeFlow& f : with.state().trade_flows) flow |= f.good == "grain" && f.from == "mkt_aaa" && f.to == "mkt_bbb";
    EXPECT_TRUE(flow || imported > 0);
}

// 10. When the margin does not pay the transport, nothing moves.
TEST(Trade, NoArbitrageWhenTransportCostsMore) {
    const auto gr = goods_rules();
    const auto tr = trade_rules();
    // 1000 km by land: grain's widest margin (base x (4 - 0.25)) is less than the carriage.
    const std::int64_t widest = gr.good("grain")->base_price_micro * (gr.price_max_permille - gr.price_min_permille) / 1000;
    ASSERT_LT(widest, tr.land.cost_per_100km_micro * 10);
    auto s = network({"AAA", "BBB"}, {}, {{"aaa", "bbb", "land", 1000}}, gr, tr);
    hungry_army(s.state(), "bbb");
    s.state().province_goods["aaa"].goods["grain"].stock = 60 * sim::kUnit;
    for (int m = 0; m < 24; ++m) {
        month(s);
        ASSERT_EQ(s.state().province_goods.at("bbb").goods.at("grain").imported, 0) << "month " << m;
    }
    EXPECT_GT(s.state().province_goods.at("bbb").goods.at("grain").unmet, 0);
}

// 7-8. A link carries at most its capacity a month, shared by the goods, the dearest per tonne first.
TEST(Trade, CapacityIsAHardLimitSharedByGoods) {
    const auto gr = goods_rules();
    auto tr = trade_rules();
    tr.land.capacity = 2 * sim::kUnit;  // two tonnes a month
    auto s = network({"AAA", "BBB"}, {"aaa"}, {{"aaa", "bbb", "land", 100}}, gr, tr);
    hungry_army(s.state(), "bbb");
    s.state().province_goods["aaa"].goods["grain"].stock = 100 * sim::kUnit;
    s.state().province_goods["aaa"].goods["salt"].stock = 100 * sim::kUnit;
    int both = 0;
    for (int m = 0; m < 12; ++m) {
        month(s);
        const sim::TradeLink& l = s.state().trade_links.at("lnk_mkt_aaa_mkt_bbb_land");
        ASSERT_LE(l.used, tr.land.capacity) << "month " << m;
        sim::Quantity tonnes = 0;
        std::vector<std::string> order;
        for (const sim::TradeFlow& f : s.state().trade_flows) {
            tonnes += f.quantity * gr.good(f.good)->tonnes_per_unit_milli / 1000;
            order.push_back(f.good);
        }
        ASSERT_LE(tonnes, tr.land.capacity);
        const auto salt = std::find(order.begin(), order.end(), "salt"), grain = std::find(order.begin(), order.end(), "grain");
        if (salt != order.end() && grain != order.end()) {
            ++both;
            EXPECT_LT(salt, grain) << "salt is worth more per tonne than grain: it goes first";
        }
    }
    EXPECT_GT(s.state().province_goods.at("bbb").goods.at("salt").imported + s.state().province_goods.at("bbb").goods.at("grain").imported, 0);
    RecordProperty("months_with_both_goods", both);
}

// 11-13. In the world: what is imported is what was exported, every stock adds up, nothing negative.
TEST(Trade, FlowsOnlyMoveExistingGoods) {
    auto s = game_1444(true, true);
    s.advance(120);
    std::map<std::string, std::map<std::string, sim::Quantity>> before;
    for (const auto& [id, p] : s.state().province_goods)
        for (const auto& [g, f] : p.goods) before[id][g] = f.stock;
    month(s);
    const sim::GameState& st = s.state();
    std::map<std::string, std::pair<sim::Quantity, sim::Quantity>> by_good;  // imported, exported
    for (const auto& [id, p] : st.province_goods)
        for (const auto& [g, f] : p.goods) {
            for (const sim::Quantity q : {f.stock, f.produced, f.demand, f.consumed, f.bought, f.sold, f.unmet, f.spoiled, f.imported, f.exported})
                ASSERT_GE(q, 0) << id << " " << g;
            ASSERT_EQ(before[id][g] + f.produced + f.bought + f.imported - f.consumed - f.sold - f.exported - f.spoiled, f.stock) << id << " " << g;
            by_good[g].first += f.imported;
            by_good[g].second += f.exported;
        }
    sim::Quantity flows = 0, moved = 0;
    for (const auto& [g, ie] : by_good) {
        EXPECT_EQ(ie.first, ie.second) << g << ": imported = exported";
        moved += ie.first;
    }
    for (const sim::TradeFlow& f : st.trade_flows) flows += f.quantity;
    EXPECT_EQ(flows, moved);
    EXPECT_GT(moved, 0) << "markets trade with each other";
    for (const auto& [id, l] : st.trade_links) EXPECT_LE(l.used, l.capacity) << id;
    RecordProperty("flows_in_a_month", static_cast<int>(st.trade_flows.size()));
    s.advance(365);
    for (const auto& [id, p] : s.state().province_goods)
        for (const auto& [g, f] : p.goods) ASSERT_GE(f.stock, 0) << id << " " << g;
}

// 14-15. Payments: the importer pays the exporter's price plus the carriage, in its own
// currency; the exporter receives the same value in its own; nothing is made or lost.
TEST(Trade, PaymentsThroughCurrenciesBalance) {
    const auto gr = goods_rules();
    const auto tr = trade_rules();
    auto s = network({"AAA", "BBB"}, {}, {{"aaa", "bbb", "land", 100}}, gr, tr);
    sim::GameState& st = s.state();
    const std::string cb = st.countries.at("BBB").currency;
    st.currencies.at(cb).rate_micro = st.currencies.at(cb).intrinsic_micro = 500'000;
    hungry_army(st, "bbb");
    st.province_goods["aaa"].goods["grain"].stock = 60 * sim::kUnit;
    int months_traded = 0;
    sim::Money carriage = 0;
    for (int m = 0; m < 12; ++m) {
        month(s);
        sim::Money paid = 0, transport = 0;
        for (const sim::TradeFlow& f : st.trade_flows) {
            paid += f.paid;
            transport += f.transport;
            // The carriage is paid on top of the exporter's price.
            ASSERT_GT(f.paid, f.transport);
        }
        if (paid == 0) continue;
        ++months_traded;
        EXPECT_EQ(st.countries.at("AAA").trade_balance, paid) << "the exporter receives all, carriage included (its carriers)";
        EXPECT_EQ(st.countries.at("BBB").trade_balance, -2 * paid) << "the importer pays twice as many of its half-value units";
        EXPECT_EQ(sim::to_account(st, "AAA", st.countries.at("AAA").trade_balance) + sim::to_account(st, "BBB", st.countries.at("BBB").trade_balance), 0);
        carriage += transport;
    }
    EXPECT_GT(months_traded, 0);
    EXPECT_GT(carriage, 0) << "the grain pays its carriage (tiny lots of weapons round it to nothing)";
}

// 15. Over the world, every month: what states pay and receive adds to nothing but rounding.
TEST(Trade, WorldPaymentsBalance) {
    auto s = game_1444(true, false);
    for (int m = 0; m < 12; ++m) {
        month(s);
        sim::Money net = 0;
        int states = 0;
        for (const auto& [tag, c] : s.state().countries) {
            net += sim::to_account(s.state(), tag, c.trade_balance);
            states += c.trade_balance != 0 ? 1 : 0;
        }
        // Each settlement converts once (half a thousandth) and each balance is read back in d.c.:
        // twice for the markets' own exchanges, twice for the trade between markets.
        EXPECT_LE(std::abs(net), 4 * states) << "month " << m;
    }
}

// 16. The same world twice, the same trade; the order the links are given does not matter.
TEST(Trade, DeterministicAndIndependentOfOrder) {
    auto a = game_1444(true, true), b = game_1444(true, true);
    a.advance(365);
    b.advance(365);
    EXPECT_EQ(a.checksum(), b.checksum());
    ASSERT_EQ(a.state().trade_flows.size(), b.state().trade_flows.size());
    for (std::size_t i = 0; i < a.state().trade_flows.size(); ++i) {
        EXPECT_EQ(a.state().trade_flows[i].quantity, b.state().trade_flows[i].quantity);
        EXPECT_EQ(a.state().trade_flows[i].to, b.state().trade_flows[i].to);
    }
    const auto gr = goods_rules();
    const auto tr = trade_rules();
    auto x = network({"AAA", "BBB", "CCC"}, {"aaa"}, {{"aaa", "bbb", "land", 100}, {"aaa", "ccc", "land", 100}}, gr, tr);
    auto y = network({"CCC", "AAA", "BBB"}, {"aaa"}, {{"ccc", "aaa", "land", 100}, {"bbb", "aaa", "land", 100}}, gr, tr);
    for (sim::Simulation* t : {&x, &y}) t->state().province_goods["aaa"].goods["salt"].stock = 50 * sim::kUnit;
    x.advance(200);
    y.advance(200);
    // The checksum also mixes the order of the nations in the campaign: compare the trade itself.
    for (const auto& [id, p] : x.state().province_goods)
        for (const auto& [g, f] : p.goods) {
            const sim::GoodFlow& h = y.state().province_goods.at(id).goods.at(g);
            ASSERT_EQ(f.stock, h.stock) << id << " " << g;
            ASSERT_EQ(f.imported, h.imported) << id << " " << g;
            ASSERT_EQ(f.exported, h.exported) << id << " " << g;
        }
    for (const auto& [tag, c] : x.state().countries) EXPECT_EQ(c.treasury, y.state().countries.at(tag).treasury) << tag;
    EXPECT_GT(x.state().province_goods.at("ccc").goods.at("salt").imported + x.state().province_goods.at("bbb").goods.at("salt").imported, 0);
}

// 17-18. War closes the links between enemies and their trade; a blockade by an enemy
// closes a sea link; the routes are rebuilt only when the network changes.
TEST(Trade, WarAndBlockadesCloseLinksAndRoutesFollow) {
    const auto gr = goods_rules();
    const auto tr = trade_rules();
    auto s = network({"AAA", "BBB", "CCC"}, {"aaa", "bbb"}, {{"aaa", "bbb", "sea", 300, {7}}, {"bbb", "ccc", "land", 100}}, gr, tr);
    sim::GameState& st = s.state();
    sim::TradeRoutes routes;
    EXPECT_TRUE(routes.refresh(st, tr));
    EXPECT_FALSE(routes.refresh(st, tr)) << "nothing changed: the routes are kept";
    const std::size_t a = market_index(st, "mkt_aaa");
    EXPECT_EQ(routes.from(a).size(), 2u);
    // A blockade by a state at peace with both closes nothing.
    sim::set_naval_blockade(st, 7, "CCC");
    EXPECT_FALSE(routes.refresh(st, tr));
    EXPECT_TRUE(st.trade_links.at("lnk_mkt_aaa_mkt_bbb_sea").open);
    // At war with BBB, its blockade closes the sea link: AAA is cut off.
    add_war(st, "CCC", "BBB");
    EXPECT_TRUE(routes.refresh(st, tr));
    EXPECT_FALSE(st.trade_links.at("lnk_mkt_aaa_mkt_bbb_sea").open);
    EXPECT_EQ(st.trade_links.at("lnk_mkt_aaa_mkt_bbb_sea").closed, "blockade");
    EXPECT_FALSE(st.trade_links.at("lnk_mkt_bbb_mkt_ccc_land").open) << "and war closes the land link to CCC";
    EXPECT_TRUE(routes.from(a).empty());
    // No goods pass a closed link.
    hungry_army(st, "bbb");
    st.province_goods["aaa"].goods["grain"].stock = 60 * sim::kUnit;
    for (int m = 0; m < 6; ++m) {
        month(s);
        ASSERT_EQ(st.province_goods.at("bbb").goods.at("grain").imported, 0);
    }
    // Lifted and at peace: the routes come back.
    sim::lift_naval_blockade(st, 7);
    end_war(st, "CCC", "BBB");
    EXPECT_TRUE(routes.refresh(st, tr));
    EXPECT_EQ(routes.from(a).size(), 2u);
    // Enemies do not trade even through a third market.
    add_war(st, "AAA", "CCC");
    routes.refresh(st, tr);
    st.province_goods["aaa"].goods["salt"].stock = 50 * sim::kUnit;
    for (int m = 0; m < 6; ++m) {
        month(s);
        for (const sim::TradeFlow& f : st.trade_flows) EXPECT_FALSE(f.from == "mkt_aaa" && f.to == "mkt_ccc") << "trade with the enemy";
    }
}

// 19. Without trade rules the markets of phase 2 work as before; with them, the world's
// shortages of grain do not grow.
TEST(Trade, Phase2MarketsStillWork) {
    auto plain = game_1444(false, true), with = game_1444(true, true);
    EXPECT_TRUE(plain.state().trade_links.empty());
    plain.advance(365 * 2);
    with.advance(365 * 2);
    for (const auto& [id, p] : plain.state().province_goods)
        for (const auto& [g, f] : p.goods) ASSERT_EQ(f.imported + f.exported, 0) << "no trade between markets without its rules";
    int short_plain = 0, short_with = 0;
    for (const auto& [id, p] : plain.state().provinces) short_plain += p.supply_permille < 1000 ? 1 : 0;
    for (const auto& [id, p] : with.state().provinces) short_with += p.supply_permille < 1000 ? 1 : 0;
    RecordProperty("grain_short_without_trade", short_plain);
    RecordProperty("grain_short_with_trade", short_with);
    EXPECT_LE(short_with, short_plain) << "trade does not make shortages";
    for (const auto& [tag, c] : with.state().countries)
        if (sim::provinces_held(with.state(), tag) > 0) EXPECT_GE(c.treasury, 0) << tag;
}

// 20. Save and load keep the network and the blockades; a format 11 save gets the network built.
TEST(Trade, SaveLoadAndMigration) {
    auto s = game_1444(true, true);
    sim::set_naval_blockade(s.state(), 3, "VEN");
    s.advance(100);
    const auto dir = test::temp_dir("trade_save");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "t.json", error)) << error;
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "t.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    install(*back, true, true);
    EXPECT_EQ(back->checksum(), s.checksum());
    EXPECT_EQ(back->state().trade_links.size(), s.state().trade_links.size());
    EXPECT_EQ(back->state().naval_blockades, s.state().naval_blockades);
    s.advance(200);
    back->advance(200);
    EXPECT_EQ(back->checksum(), s.checksum()) << "no divergence after loading";

    auto old = game_1444(false, true);
    old.advance(60);
    ASSERT_TRUE(sim::write_save(old, {}, dir / "old.json", error)) << error;
    nlohmann::json root;
    {
        std::ifstream in(dir / "old.json");
        root = nlohmann::json::parse(in);
    }
    root["meta"]["format"] = 11;
    // A save of that format had the prices of before the rescale of format 15 (docs/economy_integration.md): /20.
    for (auto& [id, mk] : root["state"]["goods"]["markets"].items())
        for (auto& [g, a] : mk["goods"].items()) a[0] = a[0].get<std::int64_t>() / 20;
    if (root["state"]["goods"].contains("links"))
        for (auto& [id, l] : root["state"]["goods"]["links"].items()) l["cost"] = l["cost"].get<std::int64_t>() / 20;
    if (root["state"]["goods"].contains("contracts"))
        for (auto& [id, k] : root["state"]["goods"]["contracts"].items()) k["price"] = k["price"].get<std::int64_t>() / 20;
    root["state"]["goods"].erase("links");
    root["state"]["goods"].erase("blockades");
    for (auto& [id, p] : root["state"]["goods"]["provinces"].items())
        for (auto& [g, a] : p["goods"].items()) {
            a.erase(10);
            a.erase(9);
        }
    for (auto& [id, m] : root["state"]["goods"]["markets"].items()) {
        m.erase("lat");
        m.erase("lon");
        for (auto& [g, a] : m["goods"].items()) {
            a.erase(5);
            a.erase(4);
        }
    }
    std::ofstream(dir / "old.json") << root.dump();
    auto migrated = sim::load_save(dir / "old.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(migrated.has_value()) << error;
    // The old save held prices twenty times smaller: what /20 dropped, the reference drops too.
    for (auto& [id, mk] : old.state().markets)
        for (auto& [g, mg] : mk.goods) mg.price_micro = mg.price_micro / 20 * 20;
    for (auto& [id, l] : old.state().trade_links) l.cost_micro = l.cost_micro / 20 * 20;
    for (auto& [id, k] : old.state().contracts) k.price_micro = k.price_micro / 20 * 20;
    EXPECT_EQ(migrated->checksum(), old.checksum()) << "format 11 reads as it was";
    install(*migrated, true, true);
    const auto fresh = game_1444(true, false);
    EXPECT_EQ(migrated->state().trade_links.size(), fresh.state().trade_links.size()) << "the same network as a new game";
    migrated->advance(60);
}

// 21. The trade of the whole world, a month at a time.
TEST(Trade, PerformanceOnTheWholeWorld) {
    auto s = game_1444(true, false);
    const auto gr = goods_rules();
    const auto tr = trade_rules();
    sim::TradeRoutes routes;
    const auto t0 = std::chrono::steady_clock::now();
    routes.refresh(s.state(), tr);
    const double build_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    const auto t1 = std::chrono::steady_clock::now();
    for (int i = 0; i < 24; ++i) sim::markets_month(s.state(), gr, &tr, &routes);
    const double month_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count() / 24.0;
    const auto t2 = std::chrono::steady_clock::now();
    for (int i = 0; i < 24; ++i) sim::markets_month(s.state(), gr);
    const double month_plain_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t2).count() / 24.0;
    RecordProperty("routes_build_us", static_cast<int>(build_ms * 1000));
    RecordProperty("month_with_trade_us", static_cast<int>(month_ms * 1000));
    RecordProperty("month_without_trade_us", static_cast<int>(month_plain_ms * 1000));
    RecordProperty("route_rebuilds", static_cast<int>(routes.rebuilds()));
    EXPECT_EQ(routes.rebuilds(), 1u) << "at peace the routes are built once";
    EXPECT_LT(build_ms, 500.0);
    EXPECT_LT(month_ms, month_plain_ms + 20.0) << month_ms << " ms with trade, " << month_plain_ms << " without";
    auto plain = game_1444(false, true), with = game_1444(true, true);
    const auto a0 = std::chrono::steady_clock::now();
    plain.advance(365);
    const auto a1 = std::chrono::steady_clock::now();
    with.advance(365);
    const auto a2 = std::chrono::steady_clock::now();
    RecordProperty("year_without_trade_ms", static_cast<int>(std::chrono::duration<double, std::milli>(a1 - a0).count()));
    RecordProperty("year_with_trade_ms", static_cast<int>(std::chrono::duration<double, std::milli>(a2 - a1).count()));
}

// 3.2. Metrics of the world's grain shortages and of what the network can do about
// them, in classes: no state (no trade by design), no grain grown (above 62°), and
// the others, with how much grain arrived from other markets.
TEST(Trade, ShortageMetrics) {
    auto s = game_1444(true, true);
    s.advance(365 * 2);
    const sim::GameState& st = s.state();
    int total = 0, no_state = 0, no_grain = 0, others = 0, others_linked = 0;
    std::set<std::string> linked;
    for (const auto& [id, l] : st.trade_links) {
        linked.insert(l.a);
        linked.insert(l.b);
    }
    for (const auto& [id, p] : st.provinces) {
        if (p.supply_permille >= 1000) continue;
        ++total;
        const world::ProvinceState* ps = st.campaign.state(id);
        const sim::ProvinceGoods& pg = st.province_goods.at(id);
        if (!ps || ps->owner.empty()) {
            ++no_state;
            EXPECT_EQ(pg.goods.at("grain").imported, 0) << id << ": without a state there is no one to pay";
        } else if (pg.goods.at("grain").produced == 0) {
            ++no_grain;
        } else {
            ++others;
            others_linked += linked.count(pg.market) ? 1 : 0;
        }
    }
    EXPECT_EQ(no_state + no_grain + others, total);
    sim::Quantity grain_moved = 0, all_moved = 0;
    for (const auto& [id, pg] : st.province_goods)
        for (const auto& [g, f] : pg.goods) {
            all_moved += f.imported;
            if (g == "grain") grain_moved += f.imported;
        }
    RecordProperty("short_total", total);
    RecordProperty("short_no_state", no_state);
    RecordProperty("short_no_grain_grown", no_grain);
    RecordProperty("short_others", others);
    RecordProperty("short_others_in_linked_markets", others_linked);
    RecordProperty("grain_imported_last_month_units", static_cast<int>(grain_moved / sim::kUnit));
    RecordProperty("all_goods_imported_last_month_units", static_cast<int>(all_moved / sim::kUnit));
}
