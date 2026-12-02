// The armies' supply from their regional market (P1.2.7, docs/audit/MILITARY_REGIONAL_SUPPLY.md): an
// army in enemy lands (or lands of no state) takes, after its province, from the provinces of the same
// market within reach held by its state or its enemies, each giving at most a share of what it holds
// beyond its people's reserve; no ally, no neutral, no other market; nothing made, nothing counted twice.

#include <gtest/gtest.h>

#include <fstream>
#include <numbers>

#include "geo/geometry.hpp"
#include "sim/currency.hpp"
#include "sim/economy.hpp"
#include "sim/goods.hpp"
#include "sim/invariants.hpp"
#include "sim/merchants.hpp"
#include "sim/military.hpp"
#include "sim/policy.hpp"
#include "sim/save.hpp"
#include "sim/trade.hpp"
#include "test_support.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;

namespace {

const double kDegreeKm = geo::kEarthRadiusKm * std::numbers::pi / 180.0;
constexpr sim::Quantity kTonne = 1000;  // quantities are thousandths

template <class T, class F>
T rules_of(const char* file, F load) {
    geo::IssueLog log;
    auto r = load(test::source_dir() / "data/rules" / file, log);
    EXPECT_TRUE(r.has_value()) << file;
    return r ? *r : T{};
}
sim::EconomyRules economy_rules() { return rules_of<sim::EconomyRules>("economy.json", sim::load_economy_rules); }
sim::MilitaryRules military_rules(const sim::EconomyRules& economy) {
    geo::IssueLog log;
    auto r = sim::load_military_rules(test::source_dir() / "data/rules/military.json", log, &economy);
    EXPECT_TRUE(r.has_value());
    return r ? *r : sim::MilitaryRules{};
}

//          g                 a b: AAA (capital a); c d e h: BBB (capital e), the enemy; f: CCC, neutral;
//          |                 g: DDD, AAA's ally; u: no state's.
//  a - b - c - d - e         One market for all but h, a market of its own.
//          |   | \.
//          f   u   h
std::shared_ptr<sim::MovementGraph> graph() {
    return std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_parts(
        {"a", "b", "c", "d", "e", "f", "g", "u", "h"},
        {{0, 0}, {0.5, 0}, {1.0, 0}, {1.5, 0}, {2.0, 0}, {1.0, -0.5}, {1.0, 0.5}, {1.5, -0.5}, {2.0, -0.5}},
        {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {2, 5}, {2, 6}, {3, 7}, {3, 8}}));
}
sim::Simulation campaign() {
    world::Campaign c;
    c.start_date = "1444-01-01";
    const auto nation = [](const char* tag, const char* capital) {
        world::Nation n;
        n.tag = tag;
        n.name = tag;
        n.capital = capital;
        return n;
    };
    c.nations = {nation("AAA", "a"), nation("BBB", "e"), nation("CCC", "f"), nation("DDD", "g")};
    for (const char* id : {"a", "b"}) c.provinces[id].owner = "AAA";
    for (const char* id : {"c", "d", "e", "h"}) c.provinces[id].owner = "BBB";
    c.provinces["f"].owner = "CCC";
    c.provinces["g"].owner = "DDD";
    c.provinces["u"];  // no state's
    c.relations.push_back({"alliance", "AAA", "DDD", "1444", "draft", "low", "test"});
    sim::Setup setup;
    setup.scenario = "test";
    setup.player = "AAA";
    return sim::Simulation(std::move(c), setup);
}
struct World {
    sim::EconomyRules er = economy_rules();
    sim::GoodsRules gr = rules_of<sim::GoodsRules>("goods.json", sim::load_goods_rules);
    sim::MilitaryRules mr;
    std::shared_ptr<sim::MovementGraph> g = graph();
    World() : mr(military_rules(er)) {
        for (sim::UnitType& u : mr.units) u.km_per_day = kDegreeKm;
        mr.km_per_day = kDegreeKm;
        mr.supply.regional = {true, 7, 500, 1000};  // the rule file's values, stated here
    }
};
// The economy, the goods in two markets, the armies; every province of development 2 (2 t of grain a
// month for its people); AAA at war with BBB.
sim::Simulation at_war(const World& w) {
    auto s = campaign();
    auto& st = s.state();
    sim::install_economy(s, w.er, nullptr);
    sim::build_markets(st, w.gr, {{"a", "b", "c", "d", "e", "f", "g", "u"}, {"h"}});
    sim::install_goods(s, w.gr, nullptr);
    sim::install_military(s, w.mr, w.g);
    for (auto& [tag, c] : st.countries) c.treasury = 1000 * sim::kDucat;
    for (auto& [id, p] : st.provinces) p.development = 2;
    EXPECT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    return s;
}
sim::GoodFlow& grain(sim::GameState& st, const char* id) { return st.province_goods.at(id).goods["grain"]; }
void stock(sim::GameState& st, std::initializer_list<std::pair<const char*, int>> tonnes) {
    for (const auto& [id, t] : tonnes) grain(st, id).stock = t * kTonne;
}
void to_the_close(sim::Simulation& s) {
    const auto months = s.state().months_run;
    while (s.state().months_run == months) s.advance(1);
}
sim::Quantity diag(const sim::GameState& st, const std::string& key) {
    const auto it = st.supply_diagnostics.find(key);
    return it == st.supply_diagnostics.end() ? 0 : it->second;
}
// What a province gives at most: its share of the stock beyond its people's month (the stock it had
// before giving = what is left + what it gave).
sim::Quantity cap(const sim::GoodFlow& f, const World& w) {
    const sim::Quantity people = f.demand - f.troops;
    return (f.stock + f.foraged - people * w.mr.supply.regional.civil_reserve_months / 1000) * w.mr.supply.regional.source_share / 1000;
}

}  // namespace

// 1. An army of 1000 men (10 t of grain a month) in a province with grain to spare: fed there.
TEST(RegionalSupply, FedByItsProvince) {
    const World w;
    auto s = at_war(w);
    auto& st = s.state();
    s.advance(29);
    stock(st, {{"c", 25}});
    const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "c", {"infantry"});
    to_the_close(s);
    EXPECT_EQ(grain(st, "c").requisitioned, grain(st, "c").troops);
    EXPECT_EQ(st.armies.at(army).supply_permille, 1000);
    EXPECT_EQ(diag(st, "regional:grain"), 0) << "nothing asked of the market";
}

// 2, 6, 10: an empty province; its neighbour d (enemy, same market) gives at most half of what it holds
// beyond its people's month; what d gave is exactly what the army got; the people keep their month.
TEST(RegionalSupply, FedByItsMarket) {
    const World w;
    auto s = at_war(w);
    auto& st = s.state();
    s.advance(29);
    stock(st, {{"c", 0}, {"d", 20}, {"e", 0}, {"b", 0}, {"u", 0}, {"f", 0}, {"g", 0}, {"a", 0}, {"h", 0}});
    const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "c", {"infantry"});
    to_the_close(s);
    const sim::GoodFlow& d = grain(st, "d");
    const int local_only = static_cast<int>(grain(st, "c").requisitioned * 1000 / grain(st, "c").troops);
    EXPECT_GT(d.foraged, 0) << "d gave";
    EXPECT_EQ(d.foraged, diag(st, "regional:grain")) << "what d gave, the army got";
    EXPECT_EQ(diag(st, "given_minus_got:grain"), 0);
    EXPECT_LE(d.foraged, cap(d, w)) << "at most its share";
    EXPECT_GE(d.stock, d.demand - d.troops) << "its people keep their month";
    EXPECT_GT(st.armies.at(army).supply_permille, local_only);
    EXPECT_EQ(diag(st, "armies_supplied_by_the_market"), 1);
    EXPECT_EQ(diag(st, "market:" + st.province_goods.at("d").market + ":grain"), d.foraged);
}

// 3 and 4: a market with nothing beyond the people's month gives nothing; with a little, a little.
TEST(RegionalSupply, NoSurplusNothingLittleSurplusLittle) {
    const World w;
    {
        auto s = at_war(w);
        auto& st = s.state();
        s.advance(29);
        stock(st, {{"a", 0}, {"b", 0}, {"c", 0}, {"d", 0}, {"e", 0}, {"f", 0}, {"g", 0}, {"u", 0}});
        sim::place_army_for_tests(st, w.mr, "AAA", "c", {"infantry"});
        to_the_close(s);
        // After their people ate, each province holds 0.3 t (2.3 t made, 2 t eaten): below its people's
        // month (2 t), so none gives anything.
        EXPECT_EQ(diag(st, "regional:grain"), 0);
        for (const char* id : {"b", "d", "e", "u"}) {
            const sim::GoodFlow& f = grain(st, id);
            EXPECT_LT(f.stock, f.demand - f.troops) << id << ": below the reserve";
            EXPECT_EQ(f.foraged, 0) << id << ": nothing taken below the reserve";
        }
    }
    {
        auto s = at_war(w);
        auto& st = s.state();
        s.advance(29);
        stock(st, {{"c", 0}, {"d", 4}});
        const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "c", {"infantry"});
        to_the_close(s);
        EXPECT_GT(diag(st, "regional:grain"), 0);
        EXPECT_LT(st.armies.at(army).supply_permille, 1000) << "a little is not enough";
        EXPECT_LE(grain(st, "d").foraged, cap(grain(st, "d"), w));
    }
}

// 5 and 10: two armies on the same province's surplus: in the order of their ids, the first fed first;
// together they never get more than the province's share.
TEST(RegionalSupply, TwoArmiesShareOneSurplus) {
    const World w;
    auto s = at_war(w);
    auto& st = s.state();
    s.advance(29);
    stock(st, {{"a", 0}, {"b", 0}, {"c", 0}, {"d", 20}, {"e", 0}, {"u", 0}});
    const std::uint64_t first = sim::place_army_for_tests(st, w.mr, "AAA", "c", {"infantry"});
    const std::uint64_t second = sim::place_army_for_tests(st, w.mr, "AAA", "e", {"infantry"});
    to_the_close(s);
    const sim::GoodFlow& d = grain(st, "d");
    EXPECT_LE(d.foraged, cap(d, w)) << "one share for both";
    EXPECT_EQ(diag(st, "given_minus_got:grain"), 0) << "nothing counted twice";
    EXPECT_GE(st.armies.at(first).supply_permille, st.armies.at(second).supply_permille) << "the first id first";
}

// 7, 8, 9: in a province it occupies the army is supplied by its lines (and such a province gives
// like its own); in an ally's lands, by its lines; an ally's or a neutral's stock is never taken; in
// lands of no state it forages from its enemies; another market gives nothing.
TEST(RegionalSupply, WhoGivesAndWhoDoesNot) {
    const World w;
    auto s = at_war(w);
    auto& st = s.state();
    s.advance(29);
    stock(st, {{"a", 0}, {"b", 0}, {"c", 0}, {"d", 0}, {"e", 0}, {"f", 25}, {"g", 25}, {"h", 25}, {"u", 0}});
    st.campaign.provinces.at("e").controller = "AAA";  // occupied by AAA
    st.taken_from["e"] = "BBB";
    const std::uint64_t in_c = sim::place_army_for_tests(st, w.mr, "AAA", "c", {"infantry"});  // next to f (neutral) and g (ally)
    const std::uint64_t in_e = sim::place_army_for_tests(st, w.mr, "AAA", "e", {"infantry"});  // occupied
    const std::uint64_t in_g = sim::place_army_for_tests(st, w.mr, "AAA", "g", {"infantry"});  // ally
    const std::uint64_t in_u = sim::place_army_for_tests(st, w.mr, "AAA", "u", {"infantry"});  // no state's, next to h (other market)
    to_the_close(s);
    // E4.5: land only just taken gives what it has, and here it has nothing: taking it is not a line of supply.
    EXPECT_LT(st.armies.at(in_e).supply_permille, 1000) << "an occupied province with empty stores";
    EXPECT_EQ(st.armies.at(in_g).supply_permille, 1000) << "an ally's lands";
    EXPECT_EQ(grain(st, "f").foraged, 0) << "a neutral gives nothing";
    EXPECT_EQ(grain(st, "g").foraged, 0) << "an ally gives nothing";
    EXPECT_EQ(grain(st, "h").foraged, 0) << "another market gives nothing";
    EXPECT_LT(st.armies.at(in_c).supply_permille, 1000);
    EXPECT_LT(st.armies.at(in_u).supply_permille, 1000);
    EXPECT_EQ(diag(st, "armies_foraging"), 3) << "c (enemy lands), u (no state's), e (occupied, E4.5)";
}

// 11: nothing is made: month after month the goods of every province add up (the invariants'
// conservation, foraged included), and the market's grain only moves.
TEST(RegionalSupply, NoGrainIsMade) {
    const World w;
    auto s = at_war(w);
    auto& st = s.state();
    sim::InvariantMonitor monitor(st);
    sim::place_army_for_tests(st, w.mr, "AAA", "c", {"infantry", "infantry", "infantry"});
    for (int d = 0; d < 200; ++d) {
        s.advance(1);
        for (const std::string& v : monitor.observe(st)) ADD_FAILURE() << v;
        EXPECT_EQ(diag(st, "given_minus_got:grain"), 0);
    }
    EXPECT_GT(monitor.months_checked(), 5);
}

// 12: in the 1444 world, the same campaign twice, and across a save on the eve of the close.
namespace {

const world::WorldMap& world_map() {
    static const world::WorldMap map = [] {
        std::string error;
        auto m = world::read_world_map(test::source_dir() / "data/geo/build/world.aegeo", error);
        EXPECT_TRUE(m.has_value()) << error;
        return m ? std::move(*m) : world::WorldMap{};
    }();
    return map;
}
void install_world(sim::Simulation& s) {
    const auto er = economy_rules();
    const auto mr = military_rules(er);
    sim::install_core_rules(s);
    sim::install_economy(s, er, &world_map());
    sim::install_currencies(s, rules_of<sim::CurrencyRules>("currencies.json", sim::load_currency_rules));
    const auto gr = rules_of<sim::GoodsRules>("goods.json", sim::load_goods_rules);
    const auto tr = rules_of<sim::TradeRules>("trade.json", sim::load_trade_rules);
    const auto mer = rules_of<sim::MerchantRules>("merchants.json", sim::load_merchant_rules);
    const auto pr = rules_of<sim::PolicyRules>("trade_policy.json", sim::load_policy_rules);
    sim::install_goods(s, gr, &world_map(), &tr, &mer, &pr);
    sim::install_merchants(s, mer, gr, tr);
    sim::install_policy(s, pr, gr);
    sim::install_military(s, mr, std::make_shared<const sim::MovementGraph>(sim::MovementGraph::from_world(world_map())));
}
sim::Simulation venice_in_milan() {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    sim::Simulation s(std::move(*c), setup);
    install_world(s);
    auto& st = s.state();
    const auto mr = military_rules(economy_rules());
    EXPECT_TRUE(sim::declare_war(st, mr, "VEN", "MIL").ok);
    s.advance(30);  // the eve of the close: still enemy land at the close
    for (const auto& [id, p] : st.campaign.provinces)
        if (p.owner == "MIL" && id != st.campaign.nation("MIL")->capital) {
            sim::place_army_for_tests(st, mr, "VEN", id, std::vector<std::string>(6, "infantry"));
            break;
        }
    return s;
}

}  // namespace

TEST(RegionalSupply, DeterministicAndTheSameAcrossASave) {
    auto one = venice_in_milan();
    auto two = venice_in_milan();
    const auto dir = test::temp_dir("regional_supply");
    std::string error;
    ASSERT_TRUE(sim::write_save(one, {}, dir / "eve.json", error)) << error;
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "eve.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    install_world(*back);
    for (sim::Simulation* x : {&one, &two, &*back}) to_the_close(*x);
    EXPECT_GT(diag(one.state(), "asked:grain"), 0);
    EXPECT_EQ(one.state().supply_diagnostics, two.state().supply_diagnostics);
    EXPECT_EQ(one.state().supply_diagnostics, back->state().supply_diagnostics);
    EXPECT_EQ(one.checksum(), two.checksum());
    EXPECT_EQ(one.checksum(), back->checksum());
}
