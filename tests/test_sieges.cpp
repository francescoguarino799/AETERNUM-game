// The foundations of war, P1.1 (docs/military.md): the standing armies of the 1444 scenario,
// sieges of the capitals and their states, occupation kept apart from ownership, the armies'
// supply and the attrition of those short of it, and all of it across a saved game.

#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>
#include <map>
#include <numbers>
#include <set>

#include <nlohmann/json.hpp>

#include "geo/geometry.hpp"
#include "sim/ai.hpp"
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

// --- a line of six provinces: AAA a b x, BBB c d e (capitals a and e) ---------------------
std::shared_ptr<sim::MovementGraph> line_graph() {
    return std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_parts(
        {"a", "b", "c", "d", "e", "x"}, {{0, 0}, {0.5, 0}, {1.0, 0}, {1.5, 0}, {2.0, 0}, {1.0, 0.4}}, {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {1, 5}, {5, 3}}));
}
sim::Simulation line_sim() {
    world::Campaign c;
    c.start_date = "1444-01-01";
    world::Nation a;
    a.tag = "AAA";
    a.name = "Alfa";
    a.capital = "a";
    world::Nation b;
    b.tag = "BBB";
    b.name = "Beta";
    b.capital = "e";
    world::Nation k;
    k.tag = "KKK";
    k.name = "Kappa";
    c.nations = {a, b, k};
    for (const char* id : {"a", "b", "x"}) c.provinces[id].owner = "AAA";
    for (const char* id : {"c", "d", "e"}) c.provinces[id].owner = "BBB";
    sim::Setup setup;
    setup.scenario = "test";
    setup.player = "AAA";
    return sim::Simulation(std::move(c), setup);
}
struct Line {
    sim::EconomyRules er = economy_rules();
    sim::MilitaryRules mr = [this] {
        auto r = military_rules(er);
        for (sim::UnitType& u : r.units) u.km_per_day = kDegreeKm;  // one link a day
        r.km_per_day = kDegreeKm;
        return r;
    }();
    std::shared_ptr<sim::MovementGraph> graph = line_graph();
};
void install(sim::Simulation& s, const Line& w) {
    sim::install_economy(s, w.er, nullptr);
    sim::install_military(s, w.mr, w.graph);
    for (auto& [tag, c] : s.state().countries) c.treasury = 1000 * sim::kDucat;
}

bool logged(const sim::GameState& s, const std::string& kind, const std::string& subject = "") {
    return std::any_of(s.log.begin(), s.log.end(), [&](const sim::LogEntry& e) { return e.kind == kind && (subject.empty() || e.subject == subject); });
}
int men_of(const sim::GameState& s, std::uint64_t army) { return s.armies.count(army) ? s.armies.at(army).men() : 0; }

// --- the 1444 world, with the economy and the armies as the game installs them (no AI) -------
const world::WorldMap& world_map() {
    static const world::WorldMap map = [] {
        std::string error;
        auto m = world::read_world_map(test::source_dir() / "data/geo/build/world.aegeo", error);
        EXPECT_TRUE(m.has_value()) << error;
        return m ? std::move(*m) : world::WorldMap{};
    }();
    return map;
}
std::shared_ptr<const sim::MovementGraph> world_graph() {
    static const auto g = std::make_shared<const sim::MovementGraph>(sim::MovementGraph::from_world(world_map()));
    return g;
}
void install_world(sim::Simulation& s, bool raise = true) {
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
    sim::install_military(s, mr, world_graph());
    if (raise) sim::raise_starting_armies(s.state(), er, mr);
}
sim::Simulation world_1444() {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    sim::Simulation s(std::move(*c), setup);
    sim::schedule_documented_events(s);
    install_world(s);
    return s;
}

}  // namespace

// Every state with land and the money for it starts with one army of valid regiments at its home
// province; the same scenario gives the same armies; raising again adds nothing.
TEST(StartingArmies, RealValidProportionedAndReproducible) {
    auto a = world_1444(), b = world_1444();
    const sim::GameState& st = a.state();
    const auto er = economy_rules();
    const auto mr = military_rules(er);
    ASSERT_TRUE(st.starting_armies_raised);
    ASSERT_EQ(st.armies.size(), b.state().armies.size());
    EXPECT_GT(st.armies.size(), 50u);
    std::map<std::string, int> per_state;
    for (const auto& [id, army] : st.armies) {
        const sim::Army& twin = b.state().armies.at(id);
        EXPECT_EQ(twin.owner, army.owner);
        EXPECT_EQ(twin.province, army.province);
        EXPECT_EQ(twin.regiments.size(), army.regiments.size());
        ++per_state[army.owner];
        // In its own, controlled province: its home.
        const world::ProvinceState* p = st.campaign.state(army.province);
        ASSERT_NE(p, nullptr);
        EXPECT_EQ(p->owner, army.owner);
        EXPECT_EQ(sim::home_province(st, army.owner), army.province);
        for (const sim::Regiment& r : army.regiments) {
            EXPECT_EQ(r.men, r.max_men) << "full strength";
            EXPECT_GT(r.men, 0);
            EXPECT_TRUE(r.type == "infantry" || r.type == "cavalry") << r.type;
        }
        // Never more than the share of its limit.
        const int limit = sim::regiment_limit(st, er, army.owner);
        EXPECT_LE(static_cast<int>(army.regiments.size()), static_cast<int>((static_cast<std::int64_t>(limit) * mr.starting.share_of_limit + 500) / 1000));
    }
    for (const auto& [tag, n] : per_state) EXPECT_EQ(n, 1) << tag << ": one army each";
    // Proportioned: a great power has more than a city state, a one-province state at most one regiment.
    const auto regiments = [&](const std::string& tag) { return sim::regiments_of(st, tag); };
    EXPECT_GT(regiments("OTT"), regiments("VEN"));
    for (const auto& [tag, c] : st.countries)
        if (sim::provinces_held(st, tag) == 1) EXPECT_LE(regiments(tag), 1) << tag;
    // No state without land has an army; the invariants hold.
    for (const auto& [tag, n] : per_state) EXPECT_GT(sim::provinces_held(st, tag), 0) << tag;
    EXPECT_TRUE(sim::check_invariants(st).empty());
    EXPECT_EQ(a.checksum(), b.checksum());
    // Once per campaign.
    const std::size_t armies = st.armies.size();
    EXPECT_EQ(sim::raise_starting_armies(a.state(), er, mr), 0);
    EXPECT_EQ(a.state().armies.size(), armies);
}

// Saved and loaded: no army is raised again, none duplicated; a save from before format 17 keeps
// its own armies (none are raised into it).
TEST(StartingArmies, NotRaisedAgainAfterALoadNorIntoOldSaves) {
    auto s = world_1444();
    s.advance(40);
    const auto dir = test::temp_dir("starting_armies");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "s.json", error)) << error;
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "s.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    install_world(*back);  // raises if it had to
    EXPECT_EQ(back->state().armies.size(), s.state().armies.size());
    EXPECT_EQ(back->checksum(), s.checksum());
    // Format 16: no flag, no supply, no siege fields.
    std::ifstream in(dir / "s.json");
    nlohmann::json root = nlohmann::json::parse(in);
    root["meta"]["format"] = 16;
    root["state"].erase("starting_armies_raised");
    for (auto& a : root["state"]["armies"]) a.erase("supply");
    root["state"]["armies"] = nlohmann::json::array();  // a campaign whose armies are its own: here none
    std::ofstream(dir / "old.json") << root.dump();
    auto old = sim::load_save(dir / "old.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(old.has_value()) << error;
    EXPECT_TRUE(old->state().starting_armies_raised);
    install_world(*old);
    EXPECT_TRUE(old->state().armies.empty()) << "no army appears in an old save";
}

// A capital is taken only by a siege: it starts, advances with the besiegers' strength, and gives
// control (never ownership) when it is done; the other provinces of the state stay its own.
TEST(Sieges, StartAdvanceAndTakeACapitalWithoutAnnexingTheState) {
    const Line w;
    auto s = line_sim();
    install(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    const int garrison = sim::garrison_of(st, w.mr, "e");
    ASSERT_EQ(garrison, st.provinces.at("e").development * w.mr.sieges.garrison_men_per_development);
    const std::uint64_t besiegers = sim::place_army_for_tests(st, w.mr, "AAA", "e", {"infantry", "infantry", "infantry"});
    ASSERT_GE(men_of(st, besiegers), garrison);
    s.advance(1);
    ASSERT_TRUE(st.occupations.count("e"));
    EXPECT_TRUE(st.occupations.at("e").fortified);
    EXPECT_TRUE(logged(st, "siege_started", "AAA"));
    EXPECT_TRUE(logged(st, "siege_against", "BBB"));
    int last = st.occupations.at("e").progress;
    EXPECT_GT(last, 0);
    s.advance(w.mr.occupation_days);
    EXPECT_TRUE(st.campaign.provinces.at("e").controller.empty()) << "a capital is not taken in the days of an open province";
    EXPECT_GT(st.occupations.at("e").progress, last) << "it advances every day";
    // Until it is done.
    int days = 0;
    while (st.campaign.provinces.at("e").controller.empty() && days < 400) {
        s.advance(1);
        ++days;
    }
    EXPECT_EQ(st.campaign.provinces.at("e").controller, "AAA");
    EXPECT_EQ(st.campaign.provinces.at("e").owner, "BBB") << "occupied, still owned";
    EXPECT_FALSE(st.occupations.count("e"));
    EXPECT_TRUE(logged(st, "siege_won", "AAA"));
    EXPECT_TRUE(logged(st, "capital_occupied", "BBB"));
    // No annexation: BBB keeps its provinces and its capital; it cannot recruit there, it can elsewhere.
    for (const char* id : {"c", "d", "e"}) EXPECT_EQ(st.campaign.provinces.at(id).owner, "BBB") << id;
    EXPECT_EQ(st.campaign.nation("BBB")->capital, "e");
    EXPECT_FALSE(sim::can_recruit(st, w.er, w.mr, "BBB", "e", "infantry").ok);
    EXPECT_TRUE(sim::can_recruit(st, w.er, w.mr, "BBB", "c", "infantry").ok);
    EXPECT_NE(sim::home_province(st, "BBB"), "e") << "its forces gather elsewhere now";
    EXPECT_TRUE(sim::check_invariants(st).empty());
}

// Fewer besiegers than the garrison: the siege stands still; a friendly province or a state not at
// war is never besieged; an open province is still taken in its days.
TEST(Sieges, TooFewBesiegersFriendsAndPeaceMakeNoProgress) {
    const Line w;
    auto s = line_sim();
    install(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    ASSERT_LT(w.mr.unit("infantry")->men, sim::garrison_of(st, w.mr, "e"));
    sim::place_army_for_tests(st, w.mr, "AAA", "e", {"infantry"});
    sim::place_army_for_tests(st, w.mr, "AAA", "a", {"infantry", "infantry", "infantry"});  // its own capital
    sim::place_army_for_tests(st, w.mr, "KKK", "c", {"infantry", "infantry"});            // a state not at war
    s.advance(200);
    ASSERT_TRUE(st.occupations.count("e"));
    EXPECT_EQ(st.occupations.at("e").progress, 0) << "1000 men against the garrison: nothing";
    EXPECT_TRUE(st.campaign.provinces.at("e").controller.empty());
    EXPECT_FALSE(st.occupations.count("a")) << "one's own capital is not besieged";
    EXPECT_FALSE(st.occupations.count("c")) << "no siege without a war";
    EXPECT_TRUE(st.campaign.provinces.at("c").controller.empty());
    EXPECT_EQ(sim::siege_daily_progress(w.mr, 999, 1000, 1000), 0);
    EXPECT_GT(sim::siege_daily_progress(w.mr, 1000, 1000, 1000), 0);
    EXPECT_EQ(sim::siege_daily_progress(w.mr, 10'000, 1000, 1000), sim::siege_daily_progress(w.mr, 2000, 1000, 1000)) << "the ratio is capped";
    EXPECT_LT(sim::siege_daily_progress(w.mr, 2000, 1000, 0), sim::siege_daily_progress(w.mr, 2000, 1000, 1000)) << "starving besiegers are slower";
}

// A battle at the walls pauses the siege; when the besiegers go it is lifted; a peace lifts it and
// gives back what was taken.
TEST(Sieges, BattlePausesRetreatLiftsPeaceEnds) {
    const Line w;
    auto s = line_sim();
    install(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    const std::uint64_t besiegers = sim::place_army_for_tests(st, w.mr, "AAA", "e", {"infantry", "infantry", "infantry", "infantry"});
    s.advance(20);
    ASSERT_TRUE(st.occupations.count("e"));
    const int before = st.occupations.at("e").progress;
    ASSERT_GT(before, 0);
    // A relief army: the battle pauses the siege for as long as it lasts.
    sim::place_army_for_tests(st, w.mr, "BBB", "e", {"infantry"});
    s.advance(1);
    ASSERT_FALSE(st.battles.empty());
    const int at_battle = st.occupations.count("e") ? st.occupations.at("e").progress : -1;
    EXPECT_EQ(at_battle, before) << "no progress the day the battle starts";
    while (!st.battles.empty()) {
        ASSERT_TRUE(st.occupations.count("e")) << "the siege stays while the besiegers fight";
        EXPECT_EQ(st.occupations.at("e").progress, before);
        s.advance(1);
    }
    // The besiegers won (four to one): the siege goes on.
    ASSERT_TRUE(st.armies.count(besiegers));
    s.advance(1);
    EXPECT_GT(st.occupations.at("e").progress, before);
    // They leave: lifted.
    ASSERT_TRUE(sim::disband(st, besiegers).ok);
    s.advance(1);
    EXPECT_FALSE(st.occupations.count("e"));
    EXPECT_TRUE(logged(st, "siege_lifted", "AAA"));
    // A new siege, then a peace: lifted, and an occupied province given back.
    sim::place_army_for_tests(st, w.mr, "AAA", "e", {"infantry", "infantry"});
    sim::place_army_for_tests(st, w.mr, "AAA", "d", {"infantry"});
    s.advance(w.mr.occupation_days + 1);
    ASSERT_EQ(st.campaign.provinces.at("d").controller, "AAA");
    ASSERT_TRUE(st.occupations.count("e"));
    ASSERT_TRUE(sim::make_peace(st, "AAA", "BBB").ok);
    s.advance(1);
    EXPECT_FALSE(st.occupations.count("e"));
    EXPECT_TRUE(st.campaign.provinces.at("d").controller.empty());
    EXPECT_TRUE(sim::check_invariants(st).empty());
}

// Supply: full in one's own or allied lands; abroad, what can be requisitioned (here, with no goods,
// the rule's share); attrition takes the share missing, once a month, whatever the calendar's steps.
TEST(Supply, FriendlyLandsFeedForeignLandsWear) {
    Line w;
    w.mr.sieges.garrison_men_per_development = 1'000'000;  // the walls of e hold: it stays enemy land
    auto run = [&](int step) {
        auto s = line_sim();
        install(s, w);
        auto& st = s.state();
        EXPECT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
        const std::uint64_t home = sim::place_army_for_tests(st, w.mr, "AAA", "b", {"infantry", "infantry"});
        const std::uint64_t abroad = sim::place_army_for_tests(st, w.mr, "AAA", "e", {"infantry", "infantry"});
        for (int d = 0; d < 62; d += step) s.advance(step);
        return std::tuple{s.state().armies.at(home), s.state().armies.at(abroad), s.checksum()};
    };
    const auto [home, abroad, sum1] = run(1);
    const auto [home7, abroad7, sum7] = run(31);
    EXPECT_EQ(home.supply_permille, 1000);
    EXPECT_EQ(home.men(), 2000) << "no loss with full supply";
    EXPECT_EQ(abroad.supply_permille, w.mr.supply.without_markets_permille);
    // Two closes of the month: 2000 -> 1950 -> 1902 (2.5% each, rounded down per regiment).
    const std::int64_t share = w.mr.supply.attrition_monthly * (1000 - abroad.supply_permille) / 1000;
    int expected = 1000;
    for (int m = 0; m < 2; ++m) expected -= static_cast<int>(static_cast<std::int64_t>(expected) * share / 1000);
    EXPECT_EQ(abroad.men(), 2 * expected);
    // The same with steps of a day or of a month: losses are not counted twice.
    EXPECT_EQ(abroad7.men(), abroad.men());
    EXPECT_EQ(home7.men(), home.men());
    EXPECT_EQ(sum7, sum1);
    for (const sim::Regiment& r : abroad.regiments) EXPECT_GE(r.men, 0);
}

// With no supply at all and the harshest rule an army wastes away: men never below zero, empty
// regiments and armies go, the commander is freed, no reference is left behind.
TEST(Supply, AnArmyCanWasteAwayCleanly) {
    Line w;
    w.mr.supply.without_markets_permille = 0;
    w.mr.supply.attrition_monthly = 1000;
    w.mr.sieges.garrison_men_per_development = 1'000'000;
    auto s = line_sim();
    install(s, w);
    auto& st = s.state();
    ASSERT_TRUE(sim::declare_war(st, w.mr, "AAA", "BBB").ok);
    const std::uint64_t army = sim::place_army_for_tests(st, w.mr, "AAA", "e", {"infantry"});
    std::uint64_t commander = 0;
    ASSERT_TRUE(sim::hire_commander(st, w.er, w.mr, "AAA", &commander).ok);
    ASSERT_TRUE(sim::assign_commander(st, commander, army).ok);
    s.advance(32);
    EXPECT_FALSE(st.armies.count(army)) << "wasted away";
    EXPECT_EQ(st.commanders.at(commander).army, 0u) << "its commander is free";
    EXPECT_TRUE(logged(st, "army_destroyed", "AAA"));
    EXPECT_TRUE(logged(st, "attrition", "AAA"));
    EXPECT_TRUE(sim::check_invariants(st).empty());
}

// In the 1444 world: an army in enemy lands is supplied by what the province could requisition for
// it (the goods' army demand); the bigger the army in a poor place, the worse. Reinforcements still
// come only at home, where there is no attrition.
TEST(Supply, AbroadItIsWhatTheProvinceCanGive) {
    auto s = world_1444();
    auto& st = s.state();
    const auto er = economy_rules();
    const auto mr = military_rules(er);
    // Venice at war with Milan, a large army in a Milanese province that is not the capital.
    ASSERT_TRUE(sim::declare_war(st, mr, "VEN", "MIL").ok);
    std::string province;
    for (const auto& [id, p] : st.campaign.provinces)
        if (p.owner == "MIL" && id != st.campaign.nation("MIL")->capital) {
            province = id;
            break;
        }
    ASSERT_FALSE(province.empty());
    // The day before the close of the month, so that it is still enemy land at the close (an open
    // province once occupied would feed it as its own).
    s.advance(30);
    const std::uint64_t big = sim::place_army_for_tests(st, mr, "VEN", province, std::vector<std::string>(20, "infantry"));
    const auto months = st.months_run;
    while (st.months_run == months) s.advance(1);
    ASSERT_TRUE(st.campaign.state(province)->controller.empty());
    ASSERT_TRUE(st.armies.count(big));
    const sim::Army& a = st.armies.at(big);
    // The supply is grain only (P1.2.6: the weapons the armies ask for are an economic demand, in
    // crates, not part of the supply in tonnes).
    const sim::GoodFlow& grain = st.province_goods.at(a.province).goods.at("grain");
    const sim::Quantity wanted = grain.troops, got = grain.requisitioned;
    ASSERT_GT(wanted, 0) << "the army asked the province for grain";
    ASSERT_GT(st.province_goods.at(a.province).goods.at("weapons").troops, 0) << "and weapons, which do not count";
    // P1.2.7: what the province gave, plus what the other provinces of its market within reach gave.
    const sim::Quantity regional = st.supply_diagnostics.at("regional:grain");
    EXPECT_EQ(a.supply_permille, static_cast<int>(std::min<sim::Quantity>(1000, (got + regional) * 1000 / wanted)));
    EXPECT_GE(a.supply_permille, static_cast<int>(got * 1000 / wanted)) << "the market adds, never takes";
    EXPECT_LT(a.supply_permille, 1000) << "20 regiments cannot live off one province and its neighbours";
    EXPECT_LT(a.men(), 20 * 1000) << "and they waste away";
    // Venice's own starting army at home: supplied, untouched.
    for (const auto& [id, army] : st.armies)
        if (army.owner == "VEN" && id != big) {
            EXPECT_EQ(army.supply_permille, 1000);
            for (const sim::Regiment& r : army.regiments) EXPECT_EQ(r.men, r.max_men);
        }
}

// A siege and the armies' supply survive a save: the same campaign after loading.
TEST(Sieges, SiegeAndSupplySurviveASave) {
    auto s = world_1444();
    auto& st = s.state();
    const auto er = economy_rules();
    const auto mr = military_rules(er);
    ASSERT_TRUE(sim::declare_war(st, mr, "VEN", "MIL").ok);
    const std::string capital = st.campaign.nation("MIL")->capital;
    sim::place_army_for_tests(st, mr, "VEN", capital, std::vector<std::string>(6, "infantry"));
    for (int m = 0; m < 2; ++m) {
        const auto months = st.months_run;
        while (st.months_run == months) s.advance(1);
    }
    s.advance(5);
    ASSERT_TRUE(st.occupations.count(capital));
    ASSERT_TRUE(st.occupations.at(capital).fortified);
    ASSERT_GT(st.occupations.at(capital).progress, 0);
    const auto dir = test::temp_dir("siege_save");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "siege.json", error)) << error;
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "siege.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    install_world(*back);
    EXPECT_EQ(back->checksum(), s.checksum());
    EXPECT_EQ(back->state().occupations.at(capital).progress, st.occupations.at(capital).progress);
    EXPECT_TRUE(back->state().occupations.at(capital).fortified);
    for (const auto& [id, a] : st.armies) EXPECT_EQ(back->state().armies.at(id).supply_permille, a.supply_permille) << id;
    for (int d = 0; d < 60; ++d) {
        s.advance(1);
        back->advance(1);
    }
    EXPECT_EQ(back->checksum(), s.checksum());
    EXPECT_EQ(back->state().occupations.count(capital), st.occupations.count(capital));
    EXPECT_EQ(back->state().campaign.provinces.at(capital).controller, st.campaign.provinces.at(capital).controller);
}

// A year of the 1444 world with the starting armies, the 15 wars of the dataset and both AIs: the
// same campaign twice, and no invariant broken on the way.
TEST(Sieges, AYearOfWarIsDeterministicAndValid) {
    auto run = [] {
        auto s = world_1444();
        const auto er = economy_rules();
        const auto mr = military_rules(er);
        sim::install_economic_ai(s, er);
        sim::install_military_ai(s, er, mr, world_graph());
        sim::InvariantMonitor monitor(s.state());
        for (int d = 0; d < 365; ++d) {
            s.advance(1);
            for (const std::string& v : monitor.observe(s.state())) ADD_FAILURE() << v;
        }
        EXPECT_GT(monitor.months_checked(), 10);
        return s.checksum();
    };
    EXPECT_EQ(run(), run());
}
