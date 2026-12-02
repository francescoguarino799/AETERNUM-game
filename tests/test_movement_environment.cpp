// E4.1: geography and season in the time of a march (docs/military.md, "Ambiente e movimento").
// Synthetic provinces with known months, except the tests named Real*.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>

#include "movement_test_world.hpp"
#include "sim/date.hpp"
#include "sim/economy.hpp"
#include "sim/military.hpp"
#include "sim/movement_environment.hpp"
#include "sim/save.hpp"
#include "world/campaign.hpp"
#include "sim/simulation.hpp"
#include "world/campaign.hpp"
#include "world/world_map_io.hpp"

namespace sim = aeternum::sim;
namespace world = aeternum::world;

#ifndef AETERNUM_SOURCE_DIR
#define AETERNUM_SOURCE_DIR "."
#endif

namespace {

// The components of the leg between the first two places, for a base of ten days.
sim::LegCost leg(const World& w, int month, int day = 15) { return w.model->cost(0, 1, 10.0, day_of(1444, month, day)); }

constexpr double kOneDegreeKm = 71.5;  // of longitude at 50 N, about

}  // namespace

// 1. A plain in summer: no cost beyond the base.
TEST(MovementEnvironment, PlainInSummerCostsItsBase) {
    const World w = make_world({{"a", 0, kCold}, {"b", 1, kCold}}, {{0, 1}});
    const sim::LegCost c = leg(w, 7);
    EXPECT_DOUBLE_EQ(c.geography, 1.0);
    EXPECT_DOUBLE_EQ(c.altitude, 1.0);
    EXPECT_NEAR(c.climate, 1.0, 0.05);
    EXPECT_DOUBLE_EQ(c.crossing_days, 0.0);
    EXPECT_NEAR(c.total_days, 10.0, 0.5);
}

// 2. The same plain in winter: slower, not closed.
TEST(MovementEnvironment, ThePlainInWinterIsSlower) {
    const World w = make_world({{"a", 0, kCold}, {"b", 1, kCold}}, {{0, 1}});
    const sim::LegCost winter = leg(w, 1), summer = leg(w, 7);
    EXPECT_GT(winter.climate, summer.climate + 0.3);
    EXPECT_LT(winter.climate, 3.0) << "a snowy plain slows an army, it does not stop it";
    EXPECT_DOUBLE_EQ(winter.geography, summer.geography) << "the season stays out of the geography";
}

// 3 and 4. A mountain costs more than a plain in any season, and winter weighs more on it.
TEST(MovementEnvironment, MountainsCostMoreAndWinterWeighsMoreOnThem) {
    const World plain = make_world({{"a", 0, kCold}, {"b", 1, kCold}}, {{0, 1}});
    const World high = make_world({{"a", 0, kCold, world::kMountain}, {"b", 1, kCold, world::kMountain}}, {{0, 1}});
    EXPECT_DOUBLE_EQ(leg(high, 7).geography, real_rules().movement_environment.terrain_factor[3]);
    EXPECT_GT(leg(high, 7).total_days, leg(plain, 7).total_days * 1.4);
    EXPECT_GT(leg(high, 1).total_days, leg(high, 7).total_days * 1.2);
    EXPECT_GT(leg(high, 1).climate, leg(plain, 1).climate) << "the same snow is harder in the mountains";
}

// Plain and mountain of one province read their own months and their own weights.
TEST(MovementEnvironment, PlainAndMountainOfAProvinceStayApart) {
    sim::MovementEnvironment::Inputs in;
    std::vector<std::string> ids{"mixed", "other"};
    for (const std::string& id : ids) {
        world::ProvinceEnvironment e;
        e.id = id;
        e.terrain.status = world::DataStatus::Measured;
        e.terrain.share[world::kPlain] = 500;
        e.terrain.share[world::kMountain] = 500;
        in.environment.provinces.push_back(e);
        world::ProvinceExtra x;
        x.id = id;
        x.climate.status = world::DataStatus::Measured;
        x.climate.groups[0].share = 1000;
        x.climate.groups[0].months = kMild;
        x.climate.groups[1].share = 500;
        x.climate.groups[1].months = kMild;
        x.climate.groups[4].share = 500;
        x.climate.groups[4].months = kHigh;
        in.climate.provinces.push_back(x);
    }
    auto graph = sim::MovementGraph::from_parts(ids, {{0, 50}, {1, 50}}, {{0, 1}});
    in.seasonal = world::SeasonalParams{};
    std::string error;
    const auto model = sim::MovementEnvironment::build(graph, std::move(in), real_rules().movement_environment, error);
    ASSERT_TRUE(model) << error;
    const double geography = model->cost(0, 1, 10, day_of(1444, 1, 15)).geography;
    // The route keeps to the low ground: half the area, but less than half the march, in the mountains.
    EXPECT_GT(geography, 1.0);
    EXPECT_LT(geography, (1.0 + real_rules().movement_environment.terrain_factor[3]) / 2);
    // Its winter comes from the mountain cells alone: the plain here never freezes.
    const World mild = make_world({{"a", 0, kMild}, {"b", 1, kMild}}, {{0, 1}});
    EXPECT_GT(model->cost(0, 1, 10, day_of(1444, 1, 15)).climate, leg(mild, 1).climate + 0.15);
}

// 5. A pass: dear, far dearer under snow, never closed, and the valleys around it stay as they are.
TEST(MovementEnvironment, AnAlpinePassIsDearInWinterButNeverClosed) {
    const std::vector<Place> places{{"south", 0, kMild}, {"north", 1, kMild}};
    const World pass = make_world(places, {{0, 1, 2200, 400, true}});
    const World flat = make_world(places, {{0, 1}});
    EXPECT_GT(leg(pass, 7).altitude, 1.3) << "climb and range, in any season";
    EXPECT_DOUBLE_EQ(leg(flat, 7).altitude, 1.0);
    EXPECT_GT(leg(pass, 1).climate, leg(flat, 1).climate + 0.5) << "winter holds the passage while the valleys below are open";
    EXPECT_GT(leg(pass, 1).total_days, leg(pass, 8).total_days * 1.3);
    EXPECT_LT(leg(pass, 1).total_days / 10.0, 12.01) << "a ceiling: dear, never closed";
    const int days = pass.graph->leg_days_from(0, 1, 20.0, day_of(1444, 1, 15));
    EXPECT_GT(days, 0);
    EXPECT_LT(days, 1000);
}

TEST(MovementEnvironment, ClimbingCountsOnTheWayUpOnly) {
    // The passage stands at the median of the far side and above the near one.
    sim::MovementEnvironment::Inputs in;
    const World w = make_world({{"a", 0, kMild}, {"b", 1, kMild}}, {{0, 1, 900, 100}});
    EXPECT_GT(w.model->cost(0, 1, 10, day_of(1444, 7, 15)).altitude, 1.0);
}

// 6 and 7. A wide river costs more than a narrow one; ice helps only where the cold lasts.
TEST(MovementEnvironment, AWideRiverCostsMoreThanANarrowOne) {
    const std::vector<Place> places{{"a", 0, kMild}, {"b", 1, kMild}};
    const World none = make_world(places, {{0, 1}});
    const World narrow = make_world(places, {{0, 1, 100, 100, false, 50}});
    const World wide = make_world(places, {{0, 1, 100, 100, false, 900}});
    EXPECT_DOUBLE_EQ(leg(none, 7).crossing_days, 0.0);
    EXPECT_GT(leg(narrow, 7).crossing_days, 0.0);
    EXPECT_GT(leg(wide, 7).crossing_days, leg(narrow, 7).crossing_days * 3);
    EXPECT_DOUBLE_EQ(leg(wide, 7).geography, 1.0) << "a river counts in the crossing alone";
}

TEST(MovementEnvironment, ARiverFreezesOnlyWhereTheColdLasts) {
    const World icy = make_world({{"a", 0, kCold}, {"b", 1, kCold}}, {{0, 1, 100, 100, false, 900}});
    const World brief = make_world({{"a", 0, kBrief}, {"b", 1, kBrief}}, {{0, 1, 100, 100, false, 900}});
    const World one_bank = make_world({{"a", 0, kCold}, {"b", 1, kMild}}, {{0, 1, 100, 100, false, 900}});
    EXPECT_LT(leg(icy, 2).crossing_days, leg(icy, 8).crossing_days) << "a long frost: potential ice";
    EXPECT_GE(leg(icy, 2).crossing_days, 3.0 * 0.5) << "the relief has a limit: nothing guarantees the ice";
    EXPECT_GE(leg(brief, 1).crossing_days, leg(brief, 8).crossing_days) << "a month below zero is cold, not ice";
    EXPECT_GE(leg(one_bank, 2).crossing_days, 3.0) << "both banks must hold it";
}

// 8. A marsh is slow by its nature, in every month.
TEST(MovementEnvironment, AMarshIsSlowInEveryMonth) {
    const World marsh = make_world({{"a", 0, kMild, world::kPlain, 800}, {"b", 1, kMild, world::kPlain, 800}}, {{0, 1}});
    EXPECT_DOUBLE_EQ(leg(marsh, 7).geography, 1.0 + 0.8 * (2.0 - 1.0));
    EXPECT_GT(leg(marsh, 7).total_days, 17.0);
}

// 9. Rain lasting for months on a plain gives mud; a dry plain none; a mountain less.
TEST(MovementEnvironment, PersistentRainGivesMudByTerrain) {
    const auto dry = year_of(8, 24, 5);
    const World wet = make_world({{"a", 0, kWet}, {"b", 1, kWet}}, {{0, 1}});
    const World arid = make_world({{"a", 0, dry}, {"b", 1, dry}}, {{0, 1}});
    const World wet_mountain = make_world({{"a", 0, kWet, world::kMountain}, {"b", 1, kWet, world::kMountain}}, {{0, 1}});
    EXPECT_GT(leg(wet, 11).climate, leg(arid, 11).climate + 0.1);
    EXPECT_NEAR(leg(arid, 11).climate, 1.0, 0.01);
    EXPECT_LT(leg(wet_mountain, 11).climate, leg(wet, 11).climate) << "terrain_wetness of the seasonal model";
    EXPECT_LE(leg(wet, 11).climate, 1.0 + 0.5 + 1e-9) << "the weight of an exploratory index is the ceiling of its effect";
}

// A later month changes nothing but the climate and the crossing.
TEST(MovementEnvironment, ComponentsAreIndependent) {
    const World w = make_world({{"a", 0, kCold}, {"b", 1, kCold}}, {{0, 1, 2200, 400, true, 900}});
    for (const int month : {1, 4, 7, 10}) {
        const sim::LegCost c = leg(w, month);
        EXPECT_DOUBLE_EQ(c.geography, leg(w, 7).geography);
        EXPECT_DOUBLE_EQ(c.altitude, leg(w, 7).altitude);
        EXPECT_GE(c.climate, 1.0);
        EXPECT_NEAR(c.total_days, 10.0 * c.geography * c.altitude * c.climate + c.crossing_days, 1e-9);
    }
    // Turning one off leaves the others as they were: nothing is applied twice.
    auto rules = real_rules().movement_environment;
    rules.terrain_factor = {1, 1, 1, 1};
    rules.river_classes.clear();
    const World bare = make_world({{"a", 0, kCold}, {"b", 1, kCold}}, {{0, 1, 2200, 400, true, 900}}, rules);
    EXPECT_DOUBLE_EQ(leg(bare, 1).altitude, leg(w, 1).altitude);
    EXPECT_DOUBLE_EQ(leg(bare, 1).climate, leg(w, 1).climate);
    EXPECT_DOUBLE_EQ(leg(bare, 1).crossing_days, 0.0);
}

// 10. The change of month: no jump, and a march under way follows it with no new order.
TEST(MovementEnvironment, NoJumpAtTheChangeOfMonth) {
    const World w = make_world({{"a", 0, kCold}, {"b", 1, kCold}}, {{0, 1, 2200, 400, true, 900}});
    double worst = 0;
    double last = w.model->cost(0, 1, 10, day_of(1444, 1, 1)).total_days;
    for (int d = day_of(1444, 1, 2); d < day_of(1446, 1, 1); ++d) {
        const double now = w.model->cost(0, 1, 10, d).total_days;
        worst = std::max(worst, std::fabs(now - last) / last);
        last = now;
    }
    EXPECT_LT(worst, 0.03) << "the largest change from one day to the next, over two years";
}

sim::Setup test_setup() {
    sim::Setup s;
    s.scenario = "test";
    return s;
}

world::Campaign plain_campaign(const std::vector<std::string>& provinces) {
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
        p.owner = "AAA";
        c.provinces.emplace(id, p);
    }
    return c;
}

TEST(MovementEnvironment, AMarchUnderWayFollowsTheSeason) {
    const std::vector<Place> places{{"a", 0, kCold}, {"b", 5, kCold}};
    const World w = make_world(places, {{0, 1}});
    const sim::MilitaryRules rules = real_rules();
    const auto march_from = [&](const sim::Date& start) {
        sim::Setup setup = test_setup();
        setup.start = start;
        sim::Simulation s(plain_campaign({"a", "b"}), setup);
        sim::install_military(s, rules, w.graph);
        const std::uint64_t id = sim::place_army_for_tests(s.state(), rules, "AAA", "a", {"infantry"});
        EXPECT_TRUE(sim::order_move(s.state(), rules, *w.graph, id, "b", false).ok);
        const int promised = sim::days_to_arrival(s.state(), rules, *w.graph, s.state().armies.at(id));
        int days = 0;
        while (s.state().armies.at(id).province == "a" && days < 500) {
            s.advance(1);
            ++days;
            const sim::Army& a = s.state().armies.at(id);
            EXPECT_TRUE(a.province == "a" || a.province == "b") << "no army teleports";
            if (a.province == "a") EXPECT_LE(a.order.leg_progress, sim::kLegWhole);
        }
        EXPECT_EQ(s.state().armies.size(), 1u) << "no army is duplicated";
        EXPECT_EQ(days, promised) << "what the order promises is what the march does";
        return days;
    };
    const int summer = march_from({1444, 7, 1});
    const int late_autumn = march_from({1444, 11, 25});
    const int winter = march_from({1445, 1, 15});
    EXPECT_GT(late_autumn, summer) << "leaving at the end of November it meets the winter";
    EXPECT_GE(winter, late_autumn) << "a leg begun before the snow is shorter than one begun in it";
    EXPECT_LT(winter, 500) << "no march is blocked for ever";
}

// 11. A longer way round wins when the short one is under snow; in summer the short one wins.
TEST(MovementEnvironment, ALongerWayRoundBeatsAPassUnderSnow) {
    const std::vector<Place> places{{"s", 0, kMild}, {"g", 2, kMild}, {"x", 1, kMild}};
    auto rules = real_rules().movement_environment;
    rules.terrain_factor = {1, 1, 1, 1};
    // A direct leg over the pass; a way round by two plain legs through x, a third longer.
    const World w = make_world({{"s", 0, kMild}, {"g", 1, kMild}, {"x", 0.7, kMild}}, {{0, 1, 2600, 200, true}, {0, 2}, {2, 1}}, rules);
    const auto route = [&](int month) { return w.graph->find_path("s", "g", 20.0, {}, sim::PathAlgorithm::AStar, day_of(1444, month, 1)); };
    const sim::PathResult summer = w.graph->find_path("s", "g", 20.0, {});
    EXPECT_EQ(summer.provinces, (std::vector<std::string>{"s", "g"})) << "with no date: the shortest";
    const sim::PathResult winter = route(1);
    ASSERT_TRUE(winter.found);
    EXPECT_EQ(winter.provinces, (std::vector<std::string>{"s", "x", "g"}));
    const sim::PathResult dijkstra = w.graph->find_path("s", "g", 20.0, {}, sim::PathAlgorithm::Dijkstra, day_of(1444, 1, 1));
    EXPECT_EQ(dijkstra.days, winter.days) << "the heuristic stays admissible";
    EXPECT_EQ(dijkstra.provinces, winter.provinces);
}

TEST(MovementEnvironment, SearchesAgreeOnAGridInEverySeason) {
    std::vector<Place> places;
    std::vector<Border> borders;
    constexpr int kSide = 6;
    for (int y = 0; y < kSide; ++y)
        for (int x = 0; x < kSide; ++x) {
            Place p;
            p.id = "p" + std::to_string(x) + "_" + std::to_string(y);
            p.lon = x * 0.5 + y * 0.001;
            p.months = (x + y) % 3 == 0 ? kCold : kMild;
            p.terrain = (x * y) % 4 == 1 ? world::kMountain : world::kPlain;
            places.push_back(p);
            const auto me = static_cast<std::uint16_t>(y * kSide + x);
            if (x + 1 < kSide) borders.push_back({me, static_cast<std::uint16_t>(me + 1), 300, 100, x == 2});
            if (y + 1 < kSide) borders.push_back({me, static_cast<std::uint16_t>(me + kSide), 100, 100, false, y == 3 ? 400 : 0});
        }
    const World w = make_world(places, borders);
    for (const int month : {1, 4, 7, 10}) {
        const int day = day_of(1444, month, 1);
        const sim::PathResult a = w.graph->find_path("p0_0", "p5_5", 20.0, {}, sim::PathAlgorithm::AStar, day);
        const sim::PathResult d = w.graph->find_path("p0_0", "p5_5", 20.0, {}, sim::PathAlgorithm::Dijkstra, day);
        ASSERT_TRUE(a.found);
        EXPECT_EQ(a.days, d.days) << "month " << month;
        const sim::PathResult again = w.graph->find_path("p0_0", "p5_5", 20.0, {}, sim::PathAlgorithm::AStar, day);
        EXPECT_EQ(a.provinces, again.provinces);
        int sum = 0;
        for (std::size_t i = 0; i + 1 < a.provinces.size(); ++i) {
            const int from = w.graph->index(a.provinces[i]), to = w.graph->index(a.provinces[i + 1]);
            ASSERT_GE(w.graph->link_km(from, to), 0.0) << "only real links";
            sum += w.graph->leg_days_from(from, to, 20.0, day + sum);
        }
        EXPECT_EQ(sum, a.days) << "the price of a search is the sum of its legs";
    }
}

// march_days is a faster sum of the same steps, not another rule.
TEST(MovementEnvironment, TheFastSumIsTheDailySum) {
    const World w = make_world({{"a", 0, kCold}, {"b", 3, kHigh, world::kMountain}}, {{0, 1, 1800, 300, true, 400}});
    const sim::LegTimeModel& model = *w.model;
    for (int first = day_of(1444, 1, 1); first < day_of(1446, 1, 1); first += 13) {
        const int fast = model.march_days(0, 1, 11.2, first, 12345);
        EXPECT_EQ(fast, model.sim::LegTimeModel::march_days(0, 1, 11.2, first, 12345));
    }
}

// The base of the graph has no season: the reach of supply and the choice of a retreat do not move.
TEST(MovementEnvironment, TheBaseCostStaysWithoutSeason) {
    const World w = make_world({{"a", 0, kCold, world::kMountain}, {"b", 1, kCold, world::kMountain}}, {{0, 1, 2200, 400, true, 900}});
    const auto plain = sim::MovementGraph::from_parts({"a", "b"}, {{0, 50}, {1, 50}}, {{0, 1}});
    EXPECT_EQ(w.graph->leg_days(0, 1, 20.0), plain.leg_days(0, 1, 20.0));
    EXPECT_LT(w.graph->leg_days(0, 1, 20.0), w.graph->leg_days_from(0, 1, 20.0, day_of(1444, 1, 15)));
}

// Without the model, whole days as ever: n equal steps cover an n-day leg, never n - 1.
TEST(MovementEnvironment, WithoutTheModelALegTakesItsDays) {
    const auto g = sim::MovementGraph::from_parts({"a", "b"}, {{0, 50}, {kOneDegreeKm / 71.5, 50}}, {{0, 1}});
    EXPECT_EQ(g.leg_days_from(0, 1, 20.0, day_of(1444, 1, 1)), g.leg_days(0, 1, 20.0));
    EXPECT_EQ(g.time_model(), nullptr);
}

// 13. Twice the same campaign, the same result; and no effect on money.
TEST(MovementEnvironment, TwoRunsAreIdentical) {
    const std::vector<Place> places{{"a", 0, kCold}, {"b", 1, kCold, world::kMountain}, {"c", 2, kWet}};
    const std::vector<Border> borders{{0, 1, 1800, 300, true}, {1, 2, 300, 100, false, 500}};
    const World w = make_world(places, borders);
    const sim::MilitaryRules rules = real_rules();
    const auto run = [&] {
        sim::Setup setup = test_setup();
        setup.seed = 77;
        setup.start = {1444, 10, 1};
        sim::Simulation s(plain_campaign({"a", "b", "c"}), setup);
        sim::install_military(s, rules, w.graph);
        const std::uint64_t id = sim::place_army_for_tests(s.state(), rules, "AAA", "a", {"infantry", "cavalry"});
        EXPECT_TRUE(sim::order_move(s.state(), rules, *w.graph, id, "c", false).ok);
        s.advance(200);
        EXPECT_EQ(s.state().armies.at(id).province, "c") << "it gets there: no march stays blocked";
        return s.checksum();
    };
    EXPECT_EQ(run(), run());
}

// A battle is fought the same on any graph: the environment moves armies, it does not fight.
TEST(MovementEnvironment, BattlesAreNotTouched) {
    const std::vector<Place> places{{"a", 0, kCold, world::kMountain}, {"b", 1, kCold, world::kMountain}};
    const World w = make_world(places, {{0, 1, 2200, 400, true, 900}});
    const auto plain = std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_parts({"a", "b"}, {{0, 50}, {1, 50}}, {{0, 1}}));
    const sim::MilitaryRules rules = real_rules();
    struct Result {
        int men_aaa = 0, men_bbb = 0, battles = 0;
        std::int64_t power = 0;
        std::string aaa_at, bbb_at;
    };
    const auto fight = [&](const std::shared_ptr<sim::MovementGraph>& graph) {
        world::Campaign c = plain_campaign({"a", "b"});
        world::Nation other;
        other.tag = "BBB";
        other.name = "Bbb";
        other.capital = "b";
        c.nations.push_back(other);
        c.provinces.at("b").owner = "BBB";
        world::Relation war;
        war.type = "war";
        war.a = "AAA";
        war.b = "BBB";
        c.relations.push_back(war);
        sim::Setup setup = test_setup();
        setup.seed = 9;
        setup.start = sim::Date{1445, 1, 10};
        sim::Simulation s(std::move(c), setup);
        sim::install_military(s, rules, graph);
        const std::uint64_t x = sim::place_army_for_tests(s.state(), rules, "AAA", "a", {"infantry", "infantry", "infantry"});
        const std::uint64_t y = sim::place_army_for_tests(s.state(), rules, "BBB", "a", {"infantry", "cavalry"});
        Result out;
        out.power = sim::army_power(s.state(), rules, s.state().armies.at(x), false);
        // Until the battle ends, before the beaten side's march can differ.
        for (int day = 0; day < 60; ++day) {
            s.advance(1);
            bool fighting = false;
            for (const auto& [id, a] : s.state().armies) fighting = fighting || a.battle != 0;
            if (day > 0 && !fighting) break;
        }
        for (const auto& [id, a] : s.state().armies) {
            (a.owner == "AAA" ? out.men_aaa : out.men_bbb) += a.men();
            (a.owner == "AAA" ? out.aaa_at : out.bbb_at) = a.province;
        }
        (void)y;
        return out;
    };
    const Result on = fight(w.graph), off = fight(plain);
    EXPECT_EQ(on.power, off.power);
    EXPECT_EQ(on.men_aaa, off.men_aaa);
    EXPECT_EQ(on.men_bbb, off.men_bbb);
    EXPECT_EQ(on.aaa_at, off.aaa_at);
    EXPECT_LT(on.men_aaa + on.men_bbb, 5000) << "a battle was fought";
}

// The rules: the shipped file is consistent; a factor below 1 or an unclassified value is refused.
TEST(MovementEnvironment, TheRulesAreClassifiedAndChecked) {
    const sim::MovementEnvironmentRules rules = real_rules().movement_environment;
    EXPECT_TRUE(rules.enabled);
    EXPECT_TRUE(sim::check_movement_environment(rules).empty());
    auto bad = rules;
    bad.terrain_factor[1] = 0.9;
    EXPECT_FALSE(sim::check_movement_environment(bad).empty());
    bad = rules;
    bad.max_climate_factor = 0.5;
    EXPECT_FALSE(sim::check_movement_environment(bad).empty());
    bad = rules;
    bad.ice_full_cm = bad.ice_from_cm;
    EXPECT_FALSE(sim::check_movement_environment(bad).empty());
}

TEST(MovementEnvironment, DataForAnotherMapAreRefused) {
    const auto graph = sim::MovementGraph::from_parts({"a", "b"}, {{0, 50}, {1, 50}}, {{0, 1}});
    sim::MovementEnvironment::Inputs in;
    std::string error;
    EXPECT_EQ(sim::MovementEnvironment::build(graph, std::move(in), real_rules().movement_environment, error), nullptr);
    EXPECT_FALSE(error.empty());
}

// --- the real data, when imported -----------------------------------------------------------

namespace {
std::shared_ptr<const sim::MovementGraph> real_graph() {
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
const sim::MovementEnvironment& real_model(const sim::MovementGraph& g) { return *static_cast<const sim::MovementEnvironment*>(g.time_model()); }
}  // namespace

#define NEED_REAL_DATA()                                                                  \
    const auto graph = real_graph();                                                      \
    if (!graph) GTEST_SKIP() << "environment not imported";                               \
    const sim::MovementEnvironment& model = real_model(*graph)

// 12. A save in the middle of a march loads to the same state, and the march ends the same day.
TEST(MovementEnvironment, RealASavedMarchResumesWhereItWas) {
    NEED_REAL_DATA();
    (void)model;
    const sim::MilitaryRules rules = real_rules();
    aeternum::geo::IssueLog log;
    auto campaign = world::load_campaign(kRoot / "data/campaigns/world_1444/campaign.json", log);
    ASSERT_TRUE(campaign.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    setup.start = sim::Date{1444, 11, 25};
    sim::Simulation s(std::move(*campaign), setup);
    sim::install_core_rules(s);
    sim::install_military(s, rules, graph);
    const std::uint64_t id = sim::place_army_for_tests(s.state(), rules, "VEN", s.state().campaign.nation("VEN")->capital, {"infantry"});
    std::string goal;
    for (const auto& [pid, p] : s.state().campaign.provinces) {
        if (p.owner != "VEN") continue;
        const sim::PathResult r = sim::plan_route(s.state(), rules, *graph, id, pid);
        if (r.found && r.provinces.size() >= 4) {
            goal = pid;
            break;
        }
    }
    ASSERT_FALSE(goal.empty());
    ASSERT_TRUE(sim::order_move(s.state(), rules, *graph, id, goal, false).ok);
    s.advance(3);
    const sim::ArmyOrder before = s.state().armies.at(id).order;
    ASSERT_FALSE(before.destination.empty());
    ASSERT_GT(before.leg_progress, 0);
    ASSERT_LT(before.leg_progress, sim::kLegWhole);

    const auto dir = std::filesystem::temp_directory_path() / "aeternum_e41";
    std::filesystem::create_directories(dir);
    std::string error;
    std::vector<std::string> warnings;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "march.json", error)) << error;
    auto loaded = sim::load_save(dir / "march.json", kRoot, error, warnings);
    ASSERT_TRUE(loaded.has_value()) << error;
    sim::install_core_rules(*loaded);
    sim::install_military(*loaded, rules, graph);
    EXPECT_EQ(loaded->state().armies.at(id).order.leg_progress, before.leg_progress);
    EXPECT_EQ(loaded->state().armies.at(id).order.days_marched, before.days_marched);
    EXPECT_EQ(loaded->checksum(), s.checksum());
    s.advance(120);
    loaded->advance(120);
    EXPECT_EQ(s.state().armies.at(id).province, loaded->state().armies.at(id).province);
    EXPECT_EQ(s.state().armies.at(id).order.leg_progress, loaded->state().armies.at(id).order.leg_progress);
    EXPECT_EQ(loaded->checksum(), s.checksum());
    std::filesystem::remove_all(dir);
}

// Armies that stand still: a year of a whole economy is the same to the last coin, with and without the environment.
TEST(MovementEnvironment, RealTheEconomyDoesNotReadTheEnvironment) {
    NEED_REAL_DATA();
    (void)model;
    std::string error;
    const auto map = world::read_world_map(kRoot / "data/geo/build/world.aegeo", error);
    ASSERT_TRUE(map) << error;
    aeternum::geo::IssueLog log;
    const auto economy = sim::load_economy_rules(kRoot / "data/rules/economy.json", log);
    sim::MilitaryRules rules = real_rules();
    rules.exposure.enabled = false;  // the march alone: exposure costs men, and their reinforcement costs money (E4.3)
    rules.campaign.enabled = false;  // likewise: the costs of a campaign are the one way the climate reaches the accounts (E4.4)
    ASSERT_TRUE(economy.has_value());
    const auto plain = std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_world(*map));
    const auto run = [&](std::shared_ptr<const sim::MovementGraph> g) {
        aeternum::geo::IssueLog clog;
        auto campaign = world::load_campaign(kRoot / "data/campaigns/world_1444/campaign.json", clog);
        EXPECT_TRUE(campaign.has_value());
        sim::Setup setup;
        setup.scenario = "world_1444";
        sim::Simulation s(std::move(*campaign), setup);
        sim::install_core_rules(s);
        sim::install_economy(s, *economy, &*map);
        sim::install_military(s, rules, g);
        sim::raise_starting_armies(s.state(), *economy, rules);
        s.advance(400);
        return s.checksum();
    };
    EXPECT_EQ(run(graph), run(plain));
}

// The reach of supply and the choice of a retreat keep to distance on the real map too.
TEST(MovementEnvironment, RealBaseCostIsTheOldCost) {
    NEED_REAL_DATA();
    (void)model;
    std::string error;
    const auto map = world::read_world_map(kRoot / "data/geo/build/world.aegeo", error);
    ASSERT_TRUE(map) << error;
    const sim::MovementGraph plain = sim::MovementGraph::from_world(*map);
    for (int v = 0; v < static_cast<int>(graph->vertex_count()); ++v)
        for (const int w : graph->neighbours(v)) ASSERT_EQ(graph->leg_days(v, w, 20.0), plain.leg_days(v, w, 20.0));
}

TEST(MovementEnvironment, RealEveryLinkKeepsItsBoundsInEveryMonth) {
    NEED_REAL_DATA();
    const auto rules = real_rules().movement_environment;
    for (int v = 0; v < static_cast<int>(graph->vertex_count()); ++v)
        for (const int w : graph->neighbours(v))
            for (const int month : {1, 4, 7, 10}) {
                const sim::LegCost c = model.cost(v, w, 10, day_of(1444, month, 15));
                ASSERT_GE(c.geography, 1.0) << graph->id(v);
                ASSERT_GE(c.altitude, 1.0) << graph->id(v);
                ASSERT_GE(c.climate, 1.0) << graph->id(v);
                ASSERT_GE(c.crossing_days, 0.0) << graph->id(v);
                ASSERT_GE(c.total_days, 10.0) << "never shorter than the base";
                ASSERT_LE(c.total_days, 10.0 * rules.max_total_factor + 10.0) << "never closed: " << graph->id(v) << " " << graph->id(w);
            }
}

TEST(MovementEnvironment, RealSearchesAgreeAndTheyAreReproducible) {
    NEED_REAL_DATA();
    (void)model;
    const int n = static_cast<int>(graph->vertex_count());
    for (int i = 0; i < 30; ++i) {
        const int s = i * 97 % n, t = (i * 1009 + 13) % n;
        if (s == t) continue;
        const int day = day_of(1444, 1 + i % 12, 1);
        const sim::PathResult a = graph->find_path(graph->id(s), graph->id(t), 20.0, {}, sim::PathAlgorithm::AStar, day);
        const sim::PathResult b = graph->find_path(graph->id(s), graph->id(t), 20.0, {}, sim::PathAlgorithm::AStar, day);
        EXPECT_EQ(a.provinces, b.provinces);
        EXPECT_EQ(a.days, b.days);
        if (!a.found) continue;
        const sim::PathResult d = graph->find_path(graph->id(s), graph->id(t), 20.0, {}, sim::PathAlgorithm::Dijkstra, day);
        EXPECT_EQ(a.days, d.days) << graph->id(s) << " -> " << graph->id(t);
        int sum = 0;
        for (std::size_t k = 0; k + 1 < a.provinces.size(); ++k) sum += graph->leg_days_from(graph->index(a.provinces[k]), graph->index(a.provinces[k + 1]), 20.0, day + sum);
        EXPECT_EQ(sum, a.days) << "the price of a search is the sum of its legs";
        const sim::PathResult base = graph->find_path(graph->id(s), graph->id(t), 20.0, {});
        EXPECT_GE(a.days, base.days) << "never faster than distance alone";
    }
}

TEST(MovementEnvironment, RealHistoryFollowsTheConstrainedMode) {
    NEED_REAL_DATA();
    if (!model.has_history()) GTEST_SKIP() << "climate history not imported";
    std::string error;
    const auto history = world::read_climate_history(kRoot / "data/geo/build/climate_history.aehist", error);
    ASSERT_TRUE(history) << error;
    const int london = graph->index("GBR.6.34_1");
    int checked = 0;
    for (int v = 0; v < static_cast<int>(graph->vertex_count()) && checked < 40; v += 71) {
        const auto neighbours = graph->neighbours(v);
        if (neighbours.empty()) continue;
        const int w = neighbours.front();
        for (const int year : {1444, 1700, 1900}) {
            const sim::LegCost c = model.cost(v, w, 10, day_of(year, 7, 15));
            bool supported = false;
            for (const int p : {v, w})
                for (const int month : {6, 7, 8})
                    if (const world::HistoryMonth* m = history->at(static_cast<std::size_t>(p), year, month))
                        supported = supported || history->temperature_support(*m) == world::HistorySupport::RelativelyHigh || history->rain_support(*m) == world::HistorySupport::RelativelyHigh;
            if (c.anomaly) EXPECT_TRUE(supported) << "only months of relatively high support bring an anomaly";
            ++checked;
        }
    }
    (void)london;
    EXPECT_GT(checked, 0);
    // Outside the reconstruction, the reference: the same as the climate of a year before it.
    const int v = 100, w = graph->neighbours(v).front();
    EXPECT_FALSE(model.cost(v, w, 10, day_of(1400, 7, 15)).anomaly);
}
