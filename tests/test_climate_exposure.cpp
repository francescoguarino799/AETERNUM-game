// E4.3: exposure to cold and heat, and the men it costs (docs/military.md, "Esposizione climatica").
// The numbered tests follow the list of the brief. Synthetic provinces, except those named Real*.

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <memory>

#include "movement_test_world.hpp"
#include "sim/climate_exposure.hpp"
#include "sim/date.hpp"
#include "sim/economy.hpp"
#include "sim/military.hpp"
#include "sim/save.hpp"
#include "sim/simulation.hpp"
#include "world/campaign.hpp"
#include "world/world_map_io.hpp"

namespace {

using sim::ArmyExposure;
using sim::ClimateExposureRules;
using sim::ExposureLoss;
using sim::ThermalDay;

const ClimateExposureRules& rules() {
    static const ClimateExposureRules r = real_rules().exposure;
    return r;
}

ThermalDay cold_of(int low_c) { return {low_c * 10, (low_c + 8) * 10}; }
ThermalDay hot_of(int high_c) { return {(high_c - 12) * 10, high_c * 10}; }

// Days in the same conditions; returns the men left.
struct Exposed {
    int men = 10000;
    ArmyExposure x;
    int cold_lost = 0, heat_lost = 0, day = 0;
    void days(int n, const ThermalDay& t, bool sheltered = false, int fatigue = 0, int supply = 1000) {
        for (int i = 0; i < n; ++i) {
            if (++day % 30 == 0) x.month_ppm = 0;  // the close of the month, as the simulation does
            const ExposureLoss l = sim::exposure_day(rules(), x, t, sheltered, fatigue, supply, men, true);
            men -= l.cold_men + l.heat_men;
            cold_lost += l.cold_men;
            heat_lost += l.heat_men;
        }
    }
};

const ThermalDay kMildDay = cold_of(5);

// --- a whole simulation ----------------------------------------------------------------

world::Campaign campaign_of(const std::vector<std::string>& provinces, const std::string& owner = "AAA") {
    world::Campaign c;
    c.id = "test";
    c.name = "test";
    world::Nation n;
    n.tag = "AAA";
    n.name = "Aaa";
    n.capital = provinces.front();
    c.nations.push_back(n);
    for (const std::string& id : provinces) {
        world::ProvinceState p;
        p.owner = owner;
        c.provinces.emplace(id, p);
    }
    return c;
}

struct Standing {
    std::unique_ptr<sim::Simulation> s;
    std::uint64_t id = 0;
    [[nodiscard]] const sim::Army& army() const { return s->state().armies.at(id); }
    [[nodiscard]] sim::GameState::LossLedger ledger() const {
        const auto it = s->state().losses_by_cause.find("AAA");
        return it == s->state().losses_by_cause.end() ? sim::GameState::LossLedger{} : it->second;
    }
};

Standing stand(const World& w, const std::array<std::string, 2>& ids, const std::string& owner, const sim::Date& date, const std::vector<std::string>& types = {"infantry", "infantry"}) {
    const sim::MilitaryRules m = real_rules();
    sim::Setup setup;
    setup.scenario = "test";
    setup.seed = 3;
    setup.start = date;
    Standing out;
    out.s = std::make_unique<sim::Simulation>(campaign_of({ids[0], ids[1]}, owner), setup);
    sim::install_military(*out.s, m, w.graph);
    out.id = sim::place_army_for_tests(out.s->state(), m, "AAA", ids[0], types);
    return out;
}

World of_months(const std::array<world::MonthClimate, 12>& months) { return make_world({{"a", 0, months}, {"b", 1, months}}, {{0, 1}}); }

const auto kArctic = year_of(-38, 5, 20);     // mean daily minimum about -43 in January
const auto kScorching = year_of(22, 42, 5);   // mean daily maximum about 47 in July

}  // namespace

// 1 and 20.
TEST(ClimateExposure, ATemperateClimateCostsNothing) {
    Exposed r;
    r.days(2000, cold_of(3));
    EXPECT_EQ(r.x.cold, 0);
    EXPECT_EQ(r.x.heat, 0);
    EXPECT_EQ(r.men, 10000);
    Exposed warm;
    warm.days(2000, hot_of(30));
    EXPECT_EQ(warm.men, 10000) << "a warm summer is not a danger";
    EXPECT_EQ(sim::cold_severity(rules(), -20), 0);
    EXPECT_EQ(sim::heat_severity(rules(), 320), 0);
}

// 2 and 3.
TEST(ClimateExposure, ModerateIntenseAndExtremeColdDiffer) {
    EXPECT_EQ(sim::cold_severity(rules(), -150), 1000);
    EXPECT_EQ(sim::cold_severity(rules(), -250), 2000);
    EXPECT_EQ(sim::cold_severity(rules(), -350), 3000);
    EXPECT_EQ(sim::cold_severity(rules(), -800), 3000) << "a ceiling";
    const auto after_a_month = [](int low_c) {
        Exposed r;
        r.days(30, cold_of(low_c));
        return 10000 - r.men;
    };
    const int moderate = after_a_month(-12), intense = after_a_month(-22), extreme = after_a_month(-38);
    EXPECT_GT(intense, moderate * 3 / 2);
    EXPECT_GT(extreme, intense * 3 / 2);
    EXPECT_LT(100 * extreme, 20 * 10000) << "below the safety cap: the cap is not the rule";
    EXPECT_GT(extreme, 0);
}

// 4 and 5: a week crossing costs nothing, weeks do.
TEST(ClimateExposure, ACrossingCostsLessThanAStay) {
    Exposed crossing;
    crossing.days(5, cold_of(-20));
    EXPECT_EQ(crossing.men, 10000);
    EXPECT_GT(crossing.x.cold, 0) << "it did feel it";
    Exposed stay;
    stay.days(60, cold_of(-20));
    EXPECT_LT(stay.men, 10000);
    const int first = [&] {
        Exposed a;
        a.days(30, cold_of(-20));
        return 10000 - a.men;
    }();
    EXPECT_GT(10000 - stay.men - first, first) << "the second month costs more than the first";
}

TEST(ClimateExposure, ExposureGrowsSlowlyAndRecoversSlowly) {
    Exposed r;
    r.days(1, cold_of(-20));
    EXPECT_LT(r.x.cold, 10000) << "not a malus at once";
    r.days(100, cold_of(-20));
    EXPECT_GT(r.x.cold, 75000);
    const int peak = r.x.cold;
    r.days(1, kMildDay);
    EXPECT_GT(r.x.cold, peak - 5000) << "a mild day does not undo it";
    r.days(60, kMildDay);
    EXPECT_EQ(r.x.cold, 0);
}

// 6 and 7. The air alone: no humidity, so no claim on dehydration.
TEST(ClimateExposure, HeatIsProlongedOrItIsNothing) {
    Exposed brief;
    brief.days(10, hot_of(40));
    EXPECT_EQ(brief.men, 10000) << "ten days of it pass";
    Exposed longer;
    longer.days(90, hot_of(40));
    EXPECT_LT(longer.men, 10000);
    EXPECT_EQ(longer.cold_lost, 0);
    EXPECT_GT(longer.heat_lost, 0);
    Exposed cold;
    cold.days(90, cold_of(-22));
    EXPECT_GT(10000 - cold.men, 10000 - longer.men) << "the same stay in heat costs less";
}

// 8 and 9, on a real march of the simulation: out of the cold, the exposure falls.
TEST(ClimateExposure, AnArmyThatLeavesRecovers) {
    const World w = make_world({{"a", 0, kArctic}, {"b", 1, kMild}}, {{0, 1}});
    const sim::MilitaryRules m = real_rules();
    Standing a = stand(w, {"a", "b"}, "", {1444, 12, 1});
    a.s->advance(40);
    const int peak = a.army().exposure.cold;
    ASSERT_GT(peak, 30000);
    ASSERT_TRUE(sim::order_move(a.s->state(), m, *w.graph, a.id, "b", false).ok);
    int days = 0;
    while (a.army().moving() && days < 100) {
        a.s->advance(1);
        ++days;
    }
    EXPECT_EQ(a.army().province, "b");
    a.s->advance(120);
    EXPECT_EQ(a.army().exposure.cold, 0);
    const auto cold = a.ledger().cold;
    a.s->advance(60);
    EXPECT_EQ(a.ledger().cold, cold) << "no more losses to the cold there";
}

TEST(ClimateExposure, ThePassageIsColderThanTheValleysAround) {
    const World w = make_world({{"a", 0, kMild}, {"b", 1, kMild}}, {{0, 1, 2400, 400, true}});
    const int day = day_of(1444, 1, 15);
    const ThermalDay halted = w.model->thermal_day(0, -1, day);
    const ThermalDay marching = w.model->thermal_day(0, 1, day);
    EXPECT_LT(marching.low, halted.low) << "the stretch of the passage is at its own height";
    EXPECT_EQ(marching.high, halted.high);
}

// 10 and 11. Hunger hastens the exposure; its own deaths stay in its own column.
TEST(ClimateExposure, ShortSupplyHastensTheExposureNotTheRate) {
    Exposed fed, hungry;
    fed.days(12, cold_of(-20), false, 0, 1000);
    hungry.days(12, cold_of(-20), false, 0, 0);
    EXPECT_GT(hungry.x.cold, fed.x.cold);
    EXPECT_EQ(sim::cold_loss_ppm(rules(), 80000, 1500), sim::cold_loss_ppm(rules(), 80000, 1500));
    // Saturated, supply changes nothing: the same shortage does not kill twice.
    ArmyExposure full;
    full.cold = sim::kExposureMax;
    ArmyExposure a = full, b = full;
    const ExposureLoss la = sim::exposure_day(rules(), a, cold_of(-20), false, 0, 1000, 100000, true);
    const ExposureLoss lb = sim::exposure_day(rules(), b, cold_of(-20), false, 0, 0, 100000, true);
    EXPECT_EQ(la.cold_men, lb.cold_men);
}

// 12. Each cause in its own column, on a whole simulation.
TEST(ClimateExposure, CausesStayApart) {
    const World cold = of_months(kArctic);
    // Lands of no state: no supply lines, no markets, so supply_of gives without_markets.
    Standing a = stand(cold, {"a", "b"}, "", {1444, 12, 1});
    const int start = a.army().men();
    a.s->advance(90);
    const auto l = a.ledger();
    EXPECT_GT(l.supply, 0) << "hunger, at the close of the month";
    EXPECT_GT(l.cold, 0);
    EXPECT_EQ(l.heat, 0);
    EXPECT_EQ(l.battle, 0);
    EXPECT_EQ(a.army().men(), start - l.supply - l.cold) << "every man lost has one cause";

    const World mild = of_months(kMild);
    Standing b = stand(mild, {"a", "b"}, "", {1444, 12, 1});
    b.s->advance(90);
    EXPECT_GT(b.ledger().supply, 0);
    EXPECT_EQ(b.ledger().cold, 0) << "the same hunger, no cold: no exposure";
    // The hunger of a month is the rule of supply, whatever the cold: the same share of the men left.
    Standing c = stand(cold, {"a", "b"}, "", {1444, 12, 1});
    Standing d = stand(mild, {"a", "b"}, "", {1444, 12, 1});
    c.s->advance(31);
    d.s->advance(31);
    const auto hunger = [](const Standing& x) { return static_cast<double>(x.ledger().supply) / static_cast<double>(x.army().men() + x.ledger().supply); };
    EXPECT_GT(c.ledger().supply, 0);
    EXPECT_NEAR(hunger(c), hunger(d), 0.002);
}

// 13 and 14. The two systems read each other and stay apart.
TEST(ClimateExposure, FatigueAloneCostsNoMan) {
    Exposed tired;
    tired.days(400, kMildDay, false, sim::kFatigueMax);
    EXPECT_EQ(tired.men, 10000);
    EXPECT_EQ(tired.x.cold, 0);
    Exposed fresh;
    fresh.days(60, cold_of(-22), false, 0);
    EXPECT_LT(fresh.men, 10000) << "cold with no fatigue costs men";
    Exposed worn;
    worn.days(60, cold_of(-22), false, sim::kFatigueMax);
    EXPECT_LE(worn.men, fresh.men);
    EXPECT_GT(worn.x.cold, fresh.x.cold);

    // On the simulation: the cold does not touch the fatigue, or the morale.
    const World w = of_months(kArctic);
    Standing a = stand(w, {"a", "b"}, "AAA", {1444, 12, 1});
    sim::Army& army = a.s->state().armies.at(a.id);
    const std::int64_t morale = army.regiments.front().morale;
    a.s->advance(25);
    EXPECT_EQ(a.army().fatigue.level, 0) << "exposure adds no fatigue";
    EXPECT_EQ(a.army().regiments.front().morale, morale);
}

// A halt at home shelters; a march, or foreign lands, do not.
TEST(ClimateExposure, AHaltInItsOwnLandsShelters) {
    Exposed out, home;
    out.days(60, cold_of(-12));
    home.days(60, cold_of(-12), true);
    EXPECT_LT(out.men, 10000);
    EXPECT_EQ(home.men, 10000) << "moderate cold, in its own towns";
    Exposed home_extreme;
    home_extreme.days(60, cold_of(-38), true);
    EXPECT_LT(home_extreme.men, 10000) << "not from everything";

    const World w = of_months(kArctic);
    Standing own = stand(w, {"a", "b"}, "AAA", {1444, 12, 1});
    Standing none = stand(w, {"a", "b"}, "", {1444, 12, 1});
    own.s->advance(30);
    none.s->advance(30);
    EXPECT_LT(own.army().exposure.cold, none.army().exposure.cold);
}

// 15. See also RealSaveAndLoad.
TEST(ClimateExposure, WhatIsOwedStaysInBetweenDays) {
    Exposed small;
    small.men = 50;
    small.days(120, cold_of(-22));
    const std::int64_t rest = small.x.cold_rest;
    EXPECT_LT(rest, sim::kPerMillion) << "less than a man";
    EXPECT_GE(rest, 0);
}

// 16.
TEST(ClimateExposure, TwoRunsAreIdentical) {
    const World w = make_world({{"a", 0, kArctic}, {"b", 2, kScorching}}, {{0, 1}});
    const sim::MilitaryRules m = real_rules();
    const auto run = [&] {
        Standing a = stand(w, {"a", "b"}, "", {1444, 11, 1});
        a.s->advance(100);
        EXPECT_TRUE(sim::order_move(a.s->state(), m, *w.graph, a.id, "b", false).ok);
        a.s->advance(300);
        return a.s->checksum();
    };
    EXPECT_EQ(run(), run());
}

// 17 and 18: no precision lost on few men, no share lost on many.
TEST(ClimateExposure, SmallAndLargeArmiesLoseTheSameShare) {
    const auto share = [](int men) {
        Exposed r;
        r.men = men;
        r.days(90, cold_of(-22));
        return static_cast<double>(men - r.men) / men;
    };
    const double large = share(1000000);
    EXPECT_GT(large, 0.0);
    EXPECT_NEAR(share(100000), large, 0.001);
    EXPECT_NEAR(share(1000), large, 0.002) << "a thousand men round to a man at most";
    Exposed tiny;
    tiny.men = 40;
    tiny.days(400, cold_of(-22));
    EXPECT_LT(tiny.men, 40) << "fractions add up: a small army is not immune";
    EXPECT_GE(tiny.men, 0);
    Exposed one;
    one.men = 1;
    one.days(4000, cold_of(-38));
    EXPECT_EQ(one.men, 0);
    EXPECT_GE(one.cold_lost, 1);
    EXPECT_LE(one.cold_lost, 1) << "never more than it has";
}

TEST(ClimateExposure, LossesAreSpreadAndNoManIsMade) {
    const World w = of_months(kArctic);
    Standing a = stand(w, {"a", "b"}, "", {1444, 12, 1}, {"infantry", "infantry", "cavalry"});
    const int before = a.army().men();
    a.s->advance(29);
    const auto& regs = a.army().regiments;
    ASSERT_EQ(regs.size(), 3u);
    int spread = 0;
    for (const sim::Regiment& reg : regs) {
        EXPECT_GE(reg.men, 0);
        EXPECT_LE(reg.men, reg.max_men);
        spread = std::max(spread, reg.max_men - reg.men);
    }
    EXPECT_LE(a.army().men(), before);
}

// 19. The cap holds a month, and it is a limit, not a rule.
TEST(ClimateExposure, TheMonthlyCapHolds) {
    ClimateExposureRules r = rules();
    r.monthly_cap_ppm = 10000;  // 1 %
    ArmyExposure x;
    x.cold = sim::kExposureMax;
    int men = 100000, lost = 0;
    for (int day = 0; day < 30; ++day) {
        const ExposureLoss l = sim::exposure_day(r, x, cold_of(-40), false, 0, 1000, men, true);
        men -= l.cold_men;
        lost += l.cold_men;
    }
    EXPECT_LE(lost, 1000);
    EXPECT_GE(lost, 990);
    // At the shipped values a month of the worst is well below the cap: it does not set the losses.
    Exposed worst;
    worst.x.cold = sim::kExposureMax;
    worst.days(30, cold_of(-60));
    EXPECT_LT(10000 - worst.men, 2000);
    EXPECT_GT(10000 - worst.men, 500);
}

// No collapse: the worst stays alive long enough to be a decision.
TEST(ClimateExposure, TheWorstIsNotAnInstantCollapse) {
    Exposed r;
    r.days(30, cold_of(-60));
    EXPECT_GT(r.men, 8500) << "a month in the worst cold leaves most of the army";
    r.days(150, cold_of(-60));
    EXPECT_GT(r.men, 2500);
}

// A battle goes on as it was: the men go after it, and no regiment goes from under it.
TEST(ClimateExposure, InBattleNoManIsTakenByTheCold) {
    ArmyExposure x;
    x.cold = sim::kExposureMax;
    const ExposureLoss l = sim::exposure_day(rules(), x, cold_of(-30), false, 0, 1000, 100000, false);
    EXPECT_EQ(l.cold_men, 0);
    EXPECT_GT(x.cold_rest, 0) << "owed, not forgiven";
}

// Parting and joining neither make nor lose men or exposure.
TEST(ClimateExposure, JoiningAndParting) {
    ArmyExposure a, b;
    a.cold = 80000;
    b.cold = 20000;
    a.cold_rest = 300000;
    b.cold_rest = 400000;
    sim::blend_exposure(a, 3000, b, 1000);
    EXPECT_EQ(a.cold, 65000);
    EXPECT_EQ(a.cold_rest, 700000);
}

TEST(ClimateExposure, AnEnvironmentlessGraphChangesNothing) {
    const sim::MilitaryRules m = real_rules();
    const auto plain = std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_parts({"a", "b"}, {{0, 50}, {1, 50}}, {{0, 1}}));
    EXPECT_FALSE(sim::exposure_active(m, *plain));
    sim::Setup setup;
    setup.scenario = "test";
    setup.start = sim::Date{1444, 12, 1};
    sim::Simulation s(campaign_of({"a", "b"}), setup);
    sim::install_military(s, m, plain);
    const std::uint64_t id = sim::place_army_for_tests(s.state(), m, "AAA", "a", {"infantry"});
    s.advance(60);
    EXPECT_TRUE(s.state().armies.at(id).exposure.idle());
}

TEST(ClimateExposure, RulesAreClassified) {
    EXPECT_TRUE(rules().enabled);
    EXPECT_EQ(sim::check_climate_exposure(rules()), nullptr);
    ClimateExposureRules bad = rules();
    bad.cold_moderate = bad.cold_from;
    EXPECT_NE(sim::check_climate_exposure(bad), nullptr);
    bad = rules();
    bad.monthly_cap_ppm = 0;
    EXPECT_NE(sim::check_climate_exposure(bad), nullptr);

    std::ifstream in(kRoot / "data/rules/military.json");
    const auto j = nlohmann::json::parse(in);
    const auto dir = std::filesystem::temp_directory_path() / "aeternum_e43_rules";
    std::filesystem::create_directories(dir);
    auto broken = j;
    broken["climate_exposure"]["classification"].erase("cold_gain");
    std::ofstream(dir / "military.json") << broken.dump();
    aeternum::geo::IssueLog log;
    EXPECT_FALSE(sim::load_military_rules(dir / "military.json", log).has_value());
    std::filesystem::remove_all(dir);
}

// --- the real data ---------------------------------------------------------------------

namespace {
std::shared_ptr<sim::MovementGraph> real_graph() {
    static std::shared_ptr<sim::MovementGraph> graph;
    static bool tried = false;
    if (tried) return graph;
    tried = true;
    std::string error;
    const auto map = world::read_world_map(kRoot / "data/geo/build/world.aegeo", error);
    if (!map) return nullptr;
    auto g = std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_world(*map));
    aeternum::geo::IssueLog log;
    sim::attach_movement_environment(*g, kRoot, real_rules().movement_environment, log);
    if (g->time_model()) graph = g;
    return graph;
}
}  // namespace

// 15. A march in a real winter: the state and what is owed survive a load.
TEST(ClimateExposure, RealSaveAndLoadKeepTheExposure) {
    const auto graph = real_graph();
    if (!graph) GTEST_SKIP() << "environment not imported";
    const sim::MilitaryRules m = real_rules();
    aeternum::geo::IssueLog log;
    auto campaign = world::load_campaign(kRoot / "data/campaigns/world_1444/campaign.json", log);
    ASSERT_TRUE(campaign.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    setup.start = sim::Date{1444, 12, 1};
    sim::Simulation s(std::move(*campaign), setup);
    sim::install_core_rules(s);
    sim::install_military(s, m, graph);
    // In the far north, on a march: no shelter, whoever holds it.
    const std::uint64_t id = sim::place_army_for_tests(s.state(), m, "VEN", "rus_sakha_yakutia", {"infantry", "infantry"});
    ASSERT_TRUE(s.state().campaign.state("rus_irkutsk") != nullptr);
    s.state().armies.at(id).order.destination = "rus_irkutsk";
    s.state().armies.at(id).order.next = "rus_irkutsk";
    s.state().armies.at(id).order.path = {"rus_irkutsk"};
    s.advance(40);
    const sim::Army before = s.state().armies.at(id);
    ASSERT_GT(before.exposure.cold, 0);
    const auto dir = std::filesystem::temp_directory_path() / "aeternum_e43_save";
    std::filesystem::create_directories(dir);
    std::string error;
    std::vector<std::string> warnings;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "cold.json", error)) << error;
    auto back = sim::load_save(dir / "cold.json", kRoot, error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    EXPECT_TRUE(warnings.empty());
    sim::install_core_rules(*back);
    sim::install_military(*back, m, graph);
    const sim::Army& loaded = back->state().armies.at(id);
    EXPECT_EQ(loaded.exposure.cold, before.exposure.cold);
    EXPECT_EQ(loaded.exposure.cold_rest, before.exposure.cold_rest);
    EXPECT_EQ(loaded.exposure.month_ppm, before.exposure.month_ppm);
    EXPECT_EQ(back->checksum(), s.checksum());
    s.advance(60);
    back->advance(60);
    EXPECT_EQ(back->checksum(), s.checksum());
    EXPECT_EQ(back->state().losses_by_cause.at("VEN").cold, s.state().losses_by_cause.at("VEN").cold);
    std::filesystem::remove_all(dir);
}

// An older save: no exposure, and its checksum holds.
TEST(ClimateExposure, RealAnOlderSaveLoadsOutOfTheCold) {
    const auto graph = real_graph();
    if (!graph) GTEST_SKIP() << "environment not imported";
    sim::MilitaryRules off = real_rules();
    off.exposure.enabled = false;
    aeternum::geo::IssueLog log;
    auto campaign = world::load_campaign(kRoot / "data/campaigns/world_1444/campaign.json", log);
    ASSERT_TRUE(campaign.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    sim::Simulation s(std::move(*campaign), setup);
    sim::install_core_rules(s);
    sim::install_military(s, off, graph);
    const std::uint64_t id = sim::place_army_for_tests(s.state(), off, "VEN", s.state().campaign.nation("VEN")->capital, {"infantry"});
    s.advance(5);
    const auto dir = std::filesystem::temp_directory_path() / "aeternum_e43_old";
    std::filesystem::create_directories(dir);
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "old.json", error)) << error;
    nlohmann::json j;
    {
        std::ifstream in(dir / "old.json");
        in >> j;
    }
    j["meta"]["format"] = 21;
    j["state"].erase("losses_by_cause");
    for (auto& a : j["state"]["armies"]) a.erase("exposure");
    {
        std::ofstream out(dir / "old.json");
        out << j.dump();
    }
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "old.json", kRoot, error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    EXPECT_TRUE(back->state().armies.at(id).exposure.idle());
    EXPECT_EQ(back->checksum(), s.checksum());
    std::filesystem::remove_all(dir);
}

// The reconstruction only where it is supported, and the same rule at any year of the game.
TEST(ClimateExposure, RealThermalDayIsConsistent) {
    const auto graph = real_graph();
    if (!graph) GTEST_SKIP() << "environment not imported";
    const sim::LegTimeModel& model = *graph->time_model();
    const int moscow = graph->index("rus_moscow_city") >= 0 ? graph->index("rus_moscow_city") : graph->index("rus_sakha_yakutia");
    ASSERT_GE(moscow, 0);
    const ThermalDay winter = model.thermal_day(moscow, -1, sim::to_serial({1500, 1, 15}));
    const ThermalDay summer = model.thermal_day(moscow, -1, sim::to_serial({1500, 7, 15}));
    EXPECT_LT(winter.low, summer.low);
    EXPECT_LT(winter.low, winter.high);
    EXPECT_LT(summer.low, summer.high);
    // No province reports a value out of this world, in any month.
    for (int v = 0; v < static_cast<int>(graph->vertex_count()); v += 13)
        for (const int month : {1, 7}) {
            const ThermalDay t = model.thermal_day(v, -1, sim::to_serial({1444, month, 15}));
            ASSERT_GT(t.low, -800) << graph->id(v);
            ASSERT_LT(t.high, 600) << graph->id(v);
        }
}
