// The armies' supply (P1.2.6, docs/audit/MILITARY_LOGISTICS_AUDIT.md): it is made of grain only
// (the weapons the armies ask for are an economic demand, in crates: summing them with tonnes of grain
// kept an army with all the grain it needs below full supply); and a peace that gives a province back
// to its owner gives its army standing there full supply at once.

#include <gtest/gtest.h>

#include "sim/currency.hpp"
#include "sim/economy.hpp"
#include "sim/goods.hpp"
#include "sim/merchants.hpp"
#include "sim/military.hpp"
#include "sim/policy.hpp"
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
sim::MilitaryRules military_rules(const sim::EconomyRules& economy) {
    geo::IssueLog log;
    auto r = sim::load_military_rules(test::source_dir() / "data/rules/military.json", log, &economy);
    EXPECT_TRUE(r.has_value());
    return r ? *r : sim::MilitaryRules{};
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
sim::Simulation world_1444() {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    sim::Simulation s(std::move(*c), setup);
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
    return s;
}
void to_the_close_of_the_month(sim::Simulation& s) {
    const auto months = s.state().months_run;
    while (s.state().months_run == months) s.advance(1);
}

}  // namespace

// An army of one regiment (10 t of grain a month) in the enemy province with the most grain: all the
// grain it asks for, no weapons there: full supply, no man lost. Before P1.2.6 the weapons it could
// not find (0.5 crates, summed with the tonnes) kept it at 952 and it lost men every month.
TEST(Logistics, SupplyIsGrainOnly) {
    auto s = world_1444();
    auto& st = s.state();
    const auto mr = military_rules(economy_rules());
    ASSERT_TRUE(sim::declare_war(st, mr, "VEN", "MIL").ok);
    s.advance(30);  // the day before the close: still enemy land at the close
    std::string richest;
    sim::Quantity most = -1;
    for (const auto& [id, p] : st.campaign.provinces)
        if (p.owner == "MIL" && id != st.campaign.nation("MIL")->capital && st.province_goods.count(id)) {
            const auto& goods = st.province_goods.at(id).goods;
            const auto grain = goods.find("grain");
            if (grain != goods.end() && grain->second.stock > most) {
                most = grain->second.stock;
                richest = id;
            }
        }
    ASSERT_FALSE(richest.empty());
    const std::uint64_t army = sim::place_army_for_tests(st, mr, "VEN", richest, {"infantry"});
    to_the_close_of_the_month(s);
    const auto& goods = st.province_goods.at(richest).goods;
    ASSERT_EQ(goods.at("grain").requisitioned, goods.at("grain").troops) << "all the grain it asked for";
    ASSERT_LT(goods.at("weapons").requisitioned, goods.at("weapons").troops) << "not the weapons";
    EXPECT_EQ(st.armies.at(army).supply_permille, 1000);
    EXPECT_EQ(st.armies.at(army).men(), 1000) << "no attrition with all its grain";
}

// A peace on the first of the month gives the province back after the supply was measured: the army
// of its owner standing there has full supply at once; an army left in the former enemy's lands keeps
// what it was measured.
TEST(Logistics, ThePeaceGivesFullSupplyAtHome) {
    auto s = world_1444();
    auto& st = s.state();
    const auto mr = military_rules(economy_rules());
    ASSERT_TRUE(sim::declare_war(st, mr, "VEN", "MIL").ok);
    std::string taken, abroad;
    for (const auto& [id, p] : st.campaign.provinces) {
        if (p.owner == "VEN" && id != st.campaign.nation("VEN")->capital && taken.empty()) taken = id;
        if (p.owner == "MIL" && id != st.campaign.nation("MIL")->capital && abroad.empty()) abroad = id;
    }
    st.campaign.provinces.at(taken).controller = "MIL";
    st.taken_from[taken] = "VEN";
    s.advance(30);
    const std::uint64_t home = sim::place_army_for_tests(st, mr, "VEN", taken, std::vector<std::string>(8, "infantry"));
    const std::uint64_t away = sim::place_army_for_tests(st, mr, "VEN", abroad, std::vector<std::string>(8, "infantry"));
    to_the_close_of_the_month(s);
    ASSERT_LT(st.armies.at(home).supply_permille, 1000) << "measured while MIL held it";
    const int away_supply = st.armies.at(away).supply_permille;
    ASSERT_LT(away_supply, 1000);
    ASSERT_TRUE(sim::make_peace(st, "VEN", "MIL").ok);
    ASSERT_TRUE(st.campaign.provinces.at(taken).controller.empty());
    EXPECT_EQ(st.armies.at(home).supply_permille, 1000) << "home again: full supply at once";
    EXPECT_EQ(st.armies.at(away).supply_permille, away_supply) << "still abroad";
}
