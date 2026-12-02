// Armies stuck abroad (P1.2.8, docs/audit/MILITARY_STUCK_ARMIES.md): an army in forced return with no
// way home over the lands of peace (own, bound, truce) goes home through the lands of its enemies,
// which it may enter at war, rather than waiting for ever; with no legal way at all it waits, neither
// moved nor destroyed, and looks again once a month (or when its province changes hands), not daily.

#include <gtest/gtest.h>

#include <algorithm>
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

//  f - a - b - c - d - e      a b: AAA (capital a); c d e: BBB (capital e); f: DDD, AAA's ally
//                  |          x y: CCC (capital y); k: KKK's only province (capital k)
//                  x - y - k
std::shared_ptr<sim::MovementGraph> graph() {
    return std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_parts(
        {"a", "b", "c", "d", "e", "f", "x", "y", "k"},
        {{0, 0}, {0.5, 0}, {1.0, 0}, {1.5, 0}, {2.0, 0}, {-0.5, 0}, {1.5, -0.5}, {2.0, -0.5}, {2.5, -0.5}},
        {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {5, 0}, {3, 6}, {6, 7}, {7, 8}}));
}
sim::Simulation five_states() {
    world::Campaign c;
    c.start_date = "1444-01-01";
    const auto nation = [](const char* tag, const char* capital) {
        world::Nation n;
        n.tag = tag;
        n.name = tag;
        n.capital = capital;
        return n;
    };
    c.nations = {nation("AAA", "a"), nation("BBB", "e"), nation("CCC", "y"), nation("DDD", "f"), nation("KKK", "k")};
    for (const char* id : {"a", "b"}) c.provinces[id].owner = "AAA";
    for (const char* id : {"c", "d", "e"}) c.provinces[id].owner = "BBB";
    for (const char* id : {"x", "y"}) c.provinces[id].owner = "CCC";
    c.provinces["f"].owner = "DDD";
    c.provinces["k"].owner = "KKK";
    c.relations.push_back({"alliance", "AAA", "DDD", "1444", "draft", "low", "test"});
    sim::Setup setup;
    setup.scenario = "test";
    setup.player = "AAA";
    return sim::Simulation(std::move(c), setup);
}
struct World {
    sim::EconomyRules er = economy_rules();
    sim::MilitaryRules mr = [this] {
        auto r = military_rules(er);
        for (sim::UnitType& u : r.units) u.km_per_day = kDegreeKm;
        r.km_per_day = kDegreeKm;
        return r;
    }();
    std::shared_ptr<sim::MovementGraph> g = graph();
};
sim::Simulation world_of(const World& w) {
    auto s = five_states();
    sim::install_economy(s, w.er, nullptr);
    sim::install_military(s, w.mr, w.g);
    for (auto& [tag, c] : s.state().countries) c.treasury = 1000 * sim::kDucat;
    return s;
}
std::int64_t searches(const sim::GameState& st) {
    const auto it = st.ai_diagnostics.find("return_searches");
    return it == st.ai_diagnostics.end() ? 0 : it->second;
}
// Day by day until it stands at home or `days` pass; the provinces it went through.
std::vector<std::string> follow(sim::Simulation& s, const World& w, std::uint64_t army, int days) {
    std::vector<std::string> seen;
    for (int d = 0; d < days; ++d) {
        s.advance(1);
        const sim::Army& a = s.state().armies.at(army);
        if (seen.empty() || seen.back() != a.province) seen.push_back(a.province);
        if (!a.moving() && !sim::in_forced_return(s.state(), w.mr, a) && s.state().campaign.provinces.at(a.province).owner == a.owner) break;
    }
    return seen;
}

}  // namespace

// Lost access: the alliance with DDD ends while AAA's army is in DDD's lands: forced return, home.
TEST(StuckArmies, AccessLostTheArmyGoesHome) {
    const World w;
    auto s = world_of(w);
    auto& st = s.state();
    const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "f", {"infantry"});
    auto& rel = st.campaign.relations;
    rel.erase(std::remove_if(rel.begin(), rel.end(), [](const world::Relation& r) { return r.type == "alliance"; }), rel.end());
    ASSERT_TRUE(sim::in_forced_return(st, w.mr, st.armies.at(army)));
    const auto seen = follow(s, w, army, 20);
    EXPECT_EQ(seen.back(), "a");
}

// The case of P1.2.7 (Cambodia in Đại Việt's lands): AAA's army in BBB's province d, which CCC (at war
// with BBB, at peace with AAA) takes: d is a neutral's now; its only way home is through BBB's lands,
// AAA's enemy's. Before P1.2.8 it waited (no truce, enemies excluded); now it goes through c.
TEST(StuckArmies, ATakenProvinceWithTheEnemyAsTheOnlyWayHome) {
    const World w;
    auto s = world_of(w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    ASSERT_TRUE(sim::declare_war(st, w.mr, "CCC", "BBB").ok);
    const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "d", {"infantry"});
    st.campaign.provinces.at("d").controller = "CCC";
    st.taken_from["d"] = "BBB";
    sim::record_province_change(st, "d", {st.today, "controller", 0, 0, "", "CCC"});
    ASSERT_TRUE(sim::in_forced_return(st, w.mr, st.armies.at(army))) << "a neutral holds d";
    const auto seen = follow(s, w, army, 20);
    EXPECT_EQ(seen.back(), "b");
    EXPECT_NE(std::find(seen.begin(), seen.end(), "c"), seen.end()) << "through the enemy's c";
    EXPECT_EQ(std::find(seen.begin(), seen.end(), "x"), seen.end()) << "never through the neutral's x";
    EXPECT_TRUE(st.battles.empty());
    EXPECT_TRUE(sim::check_invariants(st).empty());
}

// The end of a war with no truce left (a peace made without the diplomacy): no way at all; it waits;
// an alliance restores its access (it may stay); a new war opens the enemy's lands again.
TEST(StuckArmies, NoAccessLeftThenAnAllianceThenAWar) {
    const World w;
    {
        auto s = world_of(w);
        auto& st = s.state();
        ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
        const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "e", {"infantry"});
        ASSERT_TRUE(sim::make_peace(st, "AAA", "BBB").ok);  // no truce: no right of return
        s.advance(20);
        EXPECT_EQ(st.armies.at(army).province, "e") << "not moved";
        EXPECT_TRUE(sim::in_forced_return(st, w.mr, st.armies.at(army)));
        st.campaign.relations.push_back({"alliance", "AAA", "BBB", "1444", "game", "", "test"});
        EXPECT_FALSE(sim::in_forced_return(st, w.mr, st.armies.at(army))) << "an ally's lands: it may stay";
        s.advance(5);
        EXPECT_EQ(st.armies.at(army).province, "e");
    }
    {
        auto s = world_of(w);
        auto& st = s.state();
        ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
        const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "e", {"infantry"});
        ASSERT_TRUE(sim::make_peace(st, "AAA", "BBB").ok);
        s.advance(20);
        ASSERT_TRUE(sim::in_forced_return(st, w.mr, st.armies.at(army)));
        ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
        EXPECT_FALSE(sim::in_forced_return(st, w.mr, st.armies.at(army))) << "at war again: the enemy's lands are open";
    }
}

// No legal destination at all: KKK holds no province (k taken by BBB) and has no ally; its army in
// CCC's lands waits, neither moved nor destroyed, and looks for a way once a month, not every day.
TEST(StuckArmies, NoDestinationItWaitsAndLooksOnceAMonth) {
    const World w;
    auto s = world_of(w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "BBB", "KKK").ok);
    st.campaign.provinces.at("k").controller = "BBB";
    st.taken_from["k"] = "KKK";
    const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "KKK", "x", {"infantry", "infantry"});
    s.advance(61);  // to 1444-03-02
    ASSERT_TRUE(st.armies.count(army)) << "not destroyed";
    EXPECT_EQ(st.armies.at(army).province, "x") << "not moved";
    EXPECT_FALSE(st.armies.at(army).moving());
    EXPECT_TRUE(sim::in_forced_return(st, w.mr, st.armies.at(army)));
    EXPECT_LE(searches(st), 3) << "the 2nd of each month (and its first day), not 61 times";
    EXPECT_GE(searches(st), 2);
}

// An army with a valid target is no stuck army: at war in the enemy's lands it is not in forced
// return and occupies; in a province of no state it may stand.
TEST(StuckArmies, AValidTargetAndALandOfNoState) {
    const World w;
    auto s = world_of(w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "c", {"infantry", "infantry"});
    EXPECT_FALSE(sim::in_forced_return(st, w.mr, st.armies.at(army)));
    s.advance(w.mr.occupation_days + 1);
    EXPECT_EQ(st.campaign.provinces.at("c").controller, "AAA");
    // A province of no state.
    st.campaign.provinces.at("x").owner.clear();
    const std::uint64_t nomad = sim::place_army_for_tests(st, w.mr, "AAA", "x", {"infantry"});
    EXPECT_FALSE(sim::in_forced_return(st, w.mr, st.armies.at(nomad))) << "lands of no state may be entered";
}

// The same scenario twice: the same way home, the same campaign.
TEST(StuckArmies, Deterministic) {
    const World w;
    auto run = [&] {
        auto s = world_of(w);
        auto& st = s.state();
        EXPECT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
        EXPECT_TRUE(sim::declare_war(st, w.mr, "CCC", "BBB").ok);
        const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "d", {"infantry"});
        st.campaign.provinces.at("d").controller = "CCC";
        st.taken_from["d"] = "BBB";
        const auto seen = follow(s, w, army, 20);
        return std::pair{seen, s.checksum()};
    };
    EXPECT_EQ(run(), run());
}

// In the 1444 world, saved during a return through the enemy's lands and loaded: the same march.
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

}  // namespace

TEST(StuckArmies, AReturnThroughTheEnemySurvivesASave) {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    ASSERT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    sim::Simulation s(std::move(*c), setup);
    install_world(s);
    auto& st = s.state();
    const auto mr = military_rules(economy_rules());
    // Venice at war with Milan; Savoy (at peace with Venice) takes a Milanese province where Venice's army stands.
    ASSERT_TRUE(sim::declare_war(st, mr, "VEN", "MIL").ok);
    ASSERT_TRUE(sim::declare_war(st, mr, "SAV", "MIL").ok);
    std::string taken;
    for (const auto& [id, p] : st.campaign.provinces)
        if (p.owner == "MIL" && id != st.campaign.nation("MIL")->capital) taken = id;
    const std::uint64_t army = sim::place_army_for_tests(st, mr, "VEN", taken, {"infantry", "infantry"});
    st.campaign.provinces.at(taken).controller = "SAV";
    st.taken_from[taken] = "MIL";
    sim::record_province_change(st, taken, {st.today, "controller", 0, 0, "", "SAV"});
    ASSERT_TRUE(sim::in_forced_return(st, mr, st.armies.at(army)));
    s.advance(1);
    ASSERT_TRUE(st.armies.at(army).moving()) << "a way home through Milan's lands";
    const auto dir = test::temp_dir("stuck_armies");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "returning.json", error)) << error;
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "returning.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    install_world(*back);
    EXPECT_EQ(back->checksum(), s.checksum());
    for (int d = 0; d < 60; ++d) {
        s.advance(1);
        back->advance(1);
        ASSERT_EQ(back->state().armies.at(army).province, st.armies.at(army).province) << "day " << d;
    }
    EXPECT_EQ(back->checksum(), s.checksum());
    EXPECT_EQ(st.campaign.provinces.at(st.armies.at(army).province).owner, "VEN") << "home";
}
