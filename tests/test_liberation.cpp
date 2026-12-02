// Liberation of an occupied capital (P1.2.4, docs/military.md "Liberazione"): the owner taking back
// its capital frees it as any province of its own (30 days, no garrison), it does not besiege it; an
// offensive siege is unchanged; an ally is no liberator: it besieges the occupier and holds the
// capital itself until its peace with the occupier. Ownership never changes.

#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>
#include <numbers>

#include <nlohmann/json.hpp>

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

//  f - a - b - c - d - e    a b: AAA (capital a); c d e: BBB (capital e); f: DDD, AAA's ally
std::shared_ptr<sim::MovementGraph> graph() {
    return std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_parts(
        {"a", "b", "c", "d", "e", "f"}, {{0, 0}, {0.5, 0}, {1.0, 0}, {1.5, 0}, {2.0, 0}, {-0.5, 0}}, {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {5, 0}}));
}
sim::Simulation three_states() {
    world::Campaign c;
    c.start_date = "1444-01-01";
    const auto nation = [](const char* tag, const char* capital) {
        world::Nation n;
        n.tag = tag;
        n.name = tag;
        n.capital = capital;
        return n;
    };
    c.nations = {nation("AAA", "a"), nation("BBB", "e"), nation("DDD", "f")};
    for (const char* id : {"a", "b"}) c.provinces[id].owner = "AAA";
    for (const char* id : {"c", "d", "e"}) c.provinces[id].owner = "BBB";
    c.provinces["f"].owner = "DDD";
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
void install(sim::Simulation& s, const World& w) {
    sim::install_economy(s, w.er, nullptr);
    sim::install_military(s, w.mr, w.g);
    for (auto& [tag, c] : s.state().countries) c.treasury = 1000 * sim::kDucat;
}
int count(const sim::GameState& s, const std::string& kind, const std::string& subject = "") {
    return static_cast<int>(std::count_if(s.log.begin(), s.log.end(), [&](const sim::LogEntry& e) { return e.kind == kind && (subject.empty() || e.subject == subject); }));
}
const std::vector<std::string> kInfantry4{"infantry", "infantry", "infantry", "infantry"};
// BBB at war with AAA takes AAA's capital a by a siege; its besiegers then go.
void bbb_takes_a(sim::Simulation& s, const World& w) {
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "BBB", "AAA").ok);
    const std::uint64_t besiegers = sim::place_army_for_tests(st, w.mr, "BBB", "a", kInfantry4);
    for (int d = 0; d < 400 && st.campaign.provinces.at("a").controller != "BBB"; ++d) s.advance(1);
    ASSERT_EQ(st.campaign.provinces.at("a").controller, "BBB");
    ASSERT_TRUE(sim::disband(st, besiegers).ok);
}
std::map<std::string, std::pair<std::string, std::string>> holders(const sim::GameState& st) {
    std::map<std::string, std::pair<std::string, std::string>> out;
    for (const auto& [id, p] : st.campaign.provinces) out[id] = {p.owner, p.controller};
    return out;
}

}  // namespace

// Tests A, C and F: AAA comes back to its captured capital with fewer men than the garrison: it
// frees it as any province of its own, no siege; owner AAA, controller AAA again, nothing else
// touched, no lifted siege, no occupation left.
TEST(Liberation, TheOwnerFreesItsCapitalWithoutASiege) {
    const World w;
    auto s = three_states();
    install(s, w);
    auto& st = s.state();
    bbb_takes_a(s, w);
    const int sieges = count(st, "siege_started"), lifted = count(st, "siege_lifted");
    ASSERT_LT(w.mr.unit("infantry")->men, sim::garrison_of(st, w.mr, "a"));
    const auto before = holders(st);
    sim::place_army_for_tests(st, w.mr, "AAA", "a", {"infantry"});
    s.advance(1);
    ASSERT_TRUE(st.occupations.count("a"));
    EXPECT_EQ(st.occupations.at("a").tag, "AAA");
    EXPECT_FALSE(st.occupations.at("a").fortified) << "a liberation is no siege";
    EXPECT_EQ(count(st, "siege_started"), sieges);
    EXPECT_TRUE(sim::check_invariants(st).empty());
    s.advance(w.mr.occupation_days);
    EXPECT_TRUE(st.campaign.provinces.at("a").controller.empty()) << "freed in the days of a liberation";
    EXPECT_EQ(st.campaign.provinces.at("a").owner, "AAA");
    EXPECT_EQ(count(st, "liberated", "AAA"), 1);
    EXPECT_FALSE(st.occupations.count("a"));
    EXPECT_FALSE(st.taken_from.count("a"));
    EXPECT_EQ(count(st, "siege_lifted"), lifted) << "no siege was lifted";
    EXPECT_EQ(count(st, "siege_won", "AAA"), 0);
    auto after = holders(st);
    after.erase("a");
    auto expected = before;
    expected.erase("a");
    EXPECT_EQ(after, expected) << "no other province changes";
    EXPECT_TRUE(sim::check_invariants(st).empty());
}

// Test B: the offensive siege of an enemy capital keeps its rules: no progress below the garrison,
// above it the daily progress of the rule.
TEST(Liberation, AnOffensiveSiegeIsUnchanged) {
    const World w;
    auto s = three_states();
    install(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    const std::uint64_t weak = sim::place_army_for_tests(st, w.mr, "AAA", "e", {"infantry"});
    s.advance(40);
    ASSERT_TRUE(st.occupations.count("e"));
    EXPECT_TRUE(st.occupations.at("e").fortified);
    EXPECT_EQ(st.occupations.at("e").progress, 0) << "fewer men than the garrison";
    EXPECT_TRUE(st.campaign.provinces.at("e").controller.empty());
    ASSERT_TRUE(sim::disband(st, weak).ok);
    const std::uint64_t strong = sim::place_army_for_tests(st, w.mr, "AAA", "e", kInfantry4);
    s.advance(2);
    // The pace of the siege (P1.3.2: in millionths, at the days of the walls' level).
    auto done = [&] { return static_cast<std::int64_t>(st.occupations.at("e").progress) * 1000 + st.occupations.at("e").progress_rest; };
    const std::int64_t at = done();
    s.advance(1);
    const sim::Army& a = st.armies.at(strong);
    EXPECT_EQ(done() - at, sim::siege_daily_millionths(w.mr, a.men(), sim::garrison_of(st, w.mr, "e"), a.supply_permille,
                                                       sim::siege_days_at_parity(w.mr, sim::fortification_level(st, w.mr, "e"))));
}

// Test D: AAA's ally DDD reaches the captured capital: no liberator, it besieges the occupier (the
// garrison counts), holds the capital itself when it falls (AAA still owns it), and gives it back at
// its peace with BBB. If AAA comes meanwhile, AAA's liberation takes the place of DDD's siege.
TEST(Liberation, AnAllyBesiegesTheOccupierAndHoldsUntilItsPeace) {
    const World w;
    auto s = three_states();
    install(s, w);
    auto& st = s.state();
    bbb_takes_a(s, w);
    ASSERT_TRUE(sim::declare_war(st, w.mr, "DDD", "BBB").ok);
    sim::place_army_for_tests(st, w.mr, "DDD", "a", kInfantry4);
    s.advance(1);
    ASSERT_TRUE(st.occupations.count("a"));
    EXPECT_EQ(st.occupations.at("a").tag, "DDD");
    EXPECT_TRUE(st.occupations.at("a").fortified) << "the ally besieges the occupier";
    for (int d = 0; d < 400 && st.campaign.provinces.at("a").controller != "DDD"; ++d) s.advance(1);
    EXPECT_EQ(st.campaign.provinces.at("a").controller, "DDD");
    EXPECT_EQ(st.campaign.provinces.at("a").owner, "AAA");
    EXPECT_EQ(st.taken_from.at("a"), "BBB");
    EXPECT_TRUE(sim::check_invariants(st).empty());
    ASSERT_TRUE(sim::make_peace(st, "DDD", "BBB").ok);
    EXPECT_TRUE(st.campaign.provinces.at("a").controller.empty()) << "back to AAA (P1.2.1)";
    EXPECT_TRUE(sim::check_invariants(st).empty());
}
TEST(Liberation, TheOwnersLiberationTakesThePlaceOfAnAllysSiege) {
    const World w;
    auto s = three_states();
    install(s, w);
    auto& st = s.state();
    bbb_takes_a(s, w);
    ASSERT_TRUE(sim::declare_war(st, w.mr, "DDD", "BBB").ok);
    sim::place_army_for_tests(st, w.mr, "DDD", "a", {"infantry"});
    s.advance(5);
    ASSERT_EQ(st.occupations.at("a").tag, "DDD");
    const int lifted = count(st, "siege_lifted");
    sim::place_army_for_tests(st, w.mr, "AAA", "a", {"infantry"});
    s.advance(1);
    EXPECT_EQ(st.occupations.at("a").tag, "AAA");
    EXPECT_FALSE(st.occupations.at("a").fortified);
    s.advance(w.mr.occupation_days);
    EXPECT_TRUE(st.campaign.provinces.at("a").controller.empty());
    EXPECT_EQ(count(st, "siege_lifted"), lifted) << "superseded, not lifted";
    EXPECT_TRUE(st.occupations.empty());
    EXPECT_TRUE(sim::check_invariants(st).empty());
}

// Tests E and G: a siege whose besiegers go is lifted, once; a siege at the peace ends with it,
// silently, and nothing is pending the days after.
TEST(Liberation, LiftedOnceEndedByPeaceSilently) {
    const World w;
    auto s = three_states();
    install(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "e", kInfantry4);
    s.advance(10);
    ASSERT_TRUE(st.occupations.count("e"));
    const int lifted = count(st, "siege_lifted");
    ASSERT_TRUE(sim::disband(st, army).ok);
    s.advance(1);
    EXPECT_EQ(count(st, "siege_lifted"), lifted + 1);
    s.advance(10);
    EXPECT_EQ(count(st, "siege_lifted"), lifted + 1) << "once";
    EXPECT_FALSE(st.occupations.count("e"));
    // Again, and a peace in the middle.
    sim::place_army_for_tests(st, w.mr, "AAA", "e", kInfantry4);
    s.advance(10);
    ASSERT_TRUE(st.occupations.at("e").fortified);
    ASSERT_TRUE(sim::make_peace(st, "AAA", "BBB").ok);
    EXPECT_TRUE(st.occupations.empty());
    s.advance(5);
    EXPECT_EQ(count(st, "siege_lifted"), lifted + 1) << "the peace lifts nothing";
    EXPECT_TRUE(st.occupations.empty());
    EXPECT_TRUE(st.campaign.provinces.at("e").controller.empty());
    EXPECT_TRUE(sim::check_invariants(st).empty());
}

// Test I: the same scenario twice, the same campaign.
TEST(Liberation, IsDeterministic) {
    const World w;
    auto run = [&] {
        auto s = three_states();
        install(s, w);
        bbb_takes_a(s, w);
        sim::place_army_for_tests(s.state(), w.mr, "AAA", "a", {"infantry"});
        s.advance(w.mr.occupation_days + 5);
        std::vector<std::string> log;
        for (const sim::LogEntry& e : s.state().log) log.push_back(std::to_string(e.day) + e.kind + e.subject);
        return std::pair{s.checksum(), log};
    };
    EXPECT_EQ(run(), run());
}

// --- in the 1444 world: saved during the liberation; a format 18 save -------------------------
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
    sim::raise_starting_armies(s.state(), er, mr);
}
// Milan's capital held by Venice (taken in a siege), Milan freeing it: ten days in.
sim::Simulation milan_freeing_its_capital(std::string& capital) {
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
    capital = st.campaign.nation("MIL")->capital;
    for (auto it = st.armies.begin(); it != st.armies.end();)  // Milan's standing army elsewhere
        it = it->second.province == capital ? st.armies.erase(it) : std::next(it);
    st.campaign.provinces.at(capital).controller = "VEN";
    st.taken_from[capital] = "MIL";
    sim::place_army_for_tests(st, mr, "MIL", capital, {"infantry"});
    s.advance(10);
    return s;
}

}  // namespace

// Test H: saved ten days into the liberation, loaded: freed on the same day, the same campaign.
TEST(Liberation, ALiberationSurvivesASave) {
    std::string capital;
    auto s = milan_freeing_its_capital(capital);
    auto& st = s.state();
    ASSERT_TRUE(st.occupations.count(capital));
    ASSERT_EQ(st.occupations.at(capital).tag, "MIL");
    ASSERT_FALSE(st.occupations.at(capital).fortified);
    const auto dir = test::temp_dir("liberation");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "freeing.json", error)) << error;
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "freeing.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    install_world(*back);
    EXPECT_EQ(back->checksum(), s.checksum());
    int freed = -1, freed_back = -1;
    for (int d = 0; d < 40; ++d) {
        s.advance(1);
        back->advance(1);
        if (freed < 0 && st.campaign.provinces.at(capital).controller.empty()) freed = d;
        if (freed_back < 0 && back->state().campaign.provinces.at(capital).controller.empty()) freed_back = d;
    }
    EXPECT_GE(freed, 0) << "freed within the days of a liberation";
    EXPECT_EQ(freed_back, freed);
    EXPECT_EQ(back->checksum(), s.checksum());
}

// A format 18 save with an owner besieging its own capital: loaded as the liberation it is.
TEST(Liberation, AFormat18SiegeOfOnesOwnCapitalIsMigrated) {
    std::string capital;
    auto s = milan_freeing_its_capital(capital);
    const auto dir = test::temp_dir("liberation");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "now.json", error)) << error;
    std::ifstream in(dir / "now.json");
    nlohmann::json root = nlohmann::json::parse(in);
    root["meta"]["format"] = 18;
    root["state"]["occupations"][capital]["fortified"] = true;  // as P1.1 to P1.2.3 kept it
    root["state"]["occupations"][capital]["progress"] = 37;
    std::ofstream(dir / "old.json") << root.dump();
    std::vector<std::string> warnings;
    auto old = sim::load_save(dir / "old.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(old.has_value()) << error;
    const sim::Occupation& o = old->state().occupations.at(capital);
    EXPECT_EQ(o.tag, "MIL");
    EXPECT_FALSE(o.fortified);
    EXPECT_EQ(o.progress, 0);
    EXPECT_EQ(o.days, s.state().occupations.at(capital).days) << "its days stay";
    EXPECT_TRUE(sim::check_invariants(old->state()).empty());
}
