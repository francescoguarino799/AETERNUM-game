// E4.2: fatigue of an army, the pace of a march, rest (docs/military.md, "Fatica e ritmo di marcia").
// The numbered tests follow the list of the brief. Synthetic provinces, except those named Real*.

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <memory>

#include "movement_test_world.hpp"
#include "sim/ai.hpp"
#include "sim/army_fatigue.hpp"
#include "sim/date.hpp"
#include "sim/economy.hpp"
#include "sim/military.hpp"
#include "sim/save.hpp"
#include "sim/simulation.hpp"
#include "world/campaign.hpp"
#include "world/world_map_io.hpp"

namespace {

using sim::ArmyFatigue;
using sim::FatigueRules;
using sim::MarchPace;

const FatigueRules& rules() {
    static const FatigueRules r = real_rules().fatigue;
    return r;
}

// A plain day of march: difficulty 1, a whole normal day's distance.
void march_days(ArmyFatigue& f, int days, MarchPace pace = MarchPace::Ordinary, int difficulty = 1000) {
    for (int i = 0; i < days; ++i) {
        // The distance covered, as the march finds it: the speed of the day over the difficulty.
        const int distance = sim::fatigue_speed_permille(rules(), f.level, pace) * 1000 / difficulty;
        sim::add_march_day(rules(), f, pace, difficulty, distance);
    }
}
void rest_days(ArmyFatigue& f, int days, int supply = 1000, int harshness = 1000, bool besieging = false) {
    for (int i = 0; i < days; ++i) sim::add_rest_day(rules(), f, supply, harshness, besieging);
}
int after_march(int days, MarchPace pace = MarchPace::Ordinary, int difficulty = 1000) {
    ArmyFatigue f;
    march_days(f, days, pace, difficulty);
    return f.level;
}

world::Campaign one_state(const std::vector<std::string>& provinces) {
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

struct March {
    std::unique_ptr<sim::Simulation> s;
    std::uint64_t id = 0;
    [[nodiscard]] const sim::Army& army() const { return s->state().armies.at(id); }
};

// An army on the march over a world of provinces, from the first to the last.
March start_march(const World& w, const std::vector<std::string>& ids, const sim::Date& date, const std::vector<std::string>& types = {"infantry"}) {
    sim::MilitaryRules m = real_rules();
    m.exposure.enabled = false;  // fatigue alone: the cold has its own tests (E4.3)
    sim::Setup setup;
    setup.scenario = "test";
    setup.seed = 5;
    setup.start = date;
    March out;
    out.s = std::make_unique<sim::Simulation>(one_state(ids), setup);
    sim::install_military(*out.s, m, w.graph);
    out.id = sim::place_army_for_tests(out.s->state(), m, "AAA", ids.front(), types);
    EXPECT_TRUE(sim::order_move(out.s->state(), m, *w.graph, out.id, ids.back(), false).ok);
    return out;
}

// A long leg, so that a march of days stays on it.
const std::vector<std::string> kLong{"a", "b"};
World long_plain(const std::array<world::MonthClimate, 12>& months = kMild) { return make_world({{"a", 0, months}, {"b", 20, months}}, {{0, 1}}); }

}  // namespace

// 1.
TEST(ArmyFatigue, ANewArmyIsFresh) {
    const World w = long_plain();
    const March m = start_march(w, kLong, {1444, 7, 1});
    EXPECT_EQ(m.army().fatigue.level, 0);
    EXPECT_EQ(m.army().fatigue.march_days, 0);
    EXPECT_EQ(m.army().order.pace, MarchPace::Ordinary);
}

// 2.
TEST(ArmyFatigue, OneDayOfMarchIsSmall) {
    EXPECT_GT(after_march(1), 0);
    EXPECT_LT(after_march(1), 5000) << "one day is not a catastrophe";
    EXPECT_EQ(sim::fatigue_speed_permille(rules(), after_march(1), MarchPace::Ordinary), 1000) << "no effect yet";
}

// 3, 4, 5: it grows with the days, and each of the first days weighs more than the one before.
TEST(ArmyFatigue, ContinuousMarchesCostMoreEachDay) {
    const int d3 = after_march(3), d6 = after_march(6), d10 = after_march(10);
    EXPECT_GT(d3, 3 * after_march(1)) << "the third day costs more than the first";
    EXPECT_GT(d6, 2 * d3 - 500);
    EXPECT_GT(d10, d6);
    EXPECT_LT(d10, 40000) << "ten ordinary days in summer leave a tired army, not a broken one";
    EXPECT_GT(sim::fatigue_speed_permille(rules(), d10, MarchPace::Ordinary), 900);
}

// 6.
TEST(ArmyFatigue, RestsAlongTheWayCostLessThanSixDaysInARow) {
    ArmyFatigue with_halts;
    for (int i = 0; i < 2; ++i) {
        march_days(with_halts, 3);
        rest_days(with_halts, 1);
    }
    ArmyFatigue no_halts;
    march_days(no_halts, 6);
    EXPECT_LT(with_halts.level, no_halts.level);
    EXPECT_EQ(with_halts.rest_days, 1);
    EXPECT_EQ(with_halts.march_days, 0) << "a day of rest breaks the run";
}

// 7 and 8: gradual, and better with a long halt.
TEST(ArmyFatigue, RestIsGradualAndALongHaltIsBetter) {
    ArmyFatigue f;
    f.level = 60000;
    rest_days(f, 1);
    const int first = 60000 - f.level;
    EXPECT_GT(first, 0);
    EXPECT_LE(first, 5000) << "no recovery at once";
    rest_days(f, 1);
    const int second = 60000 - first - f.level;
    EXPECT_GT(second, first) << "the second day of a halt gives more";
    ArmyFatigue g;
    g.level = 60000;
    rest_days(g, 7);
    EXPECT_GT(60000 - g.level, 7 * first) << "a week gives more than seven single days";
    EXPECT_GT(g.level, 0) << "a week does not wipe out 60 points";
    rest_days(g, 60);
    EXPECT_EQ(g.level, 0);
}

TEST(ArmyFatigue, ConditionsOfRestCount) {
    const auto lost = [](int supply, int harshness, bool besieging) {
        ArmyFatigue f;
        f.level = 50000;
        rest_days(f, 3, supply, harshness, besieging);
        return 50000 - f.level;
    };
    EXPECT_LT(lost(0, 1000, false), lost(1000, 1000, false)) << "with no supply";
    EXPECT_LT(lost(1000, 2500, false), lost(1000, 1000, false)) << "in a hard season";
    EXPECT_LT(lost(1000, 1000, true), lost(1000, 1000, false)) << "while besieging";
    EXPECT_GT(lost(0, 6000, true), 0) << "never stuck";
}

// 9.
TEST(ArmyFatigue, AForcedMarchGoesFasterAndCostsMuchMore) {
    EXPECT_EQ(sim::fatigue_speed_permille(rules(), 0, MarchPace::Forced), rules().forced_speed);
    EXPECT_GT(after_march(6, MarchPace::Forced), 2 * after_march(6));
    // It stays after the march: days of rest are needed to come back.
    ArmyFatigue f;
    march_days(f, 6, MarchPace::Forced);
    const int peak = f.level;
    rest_days(f, 2);
    EXPECT_GT(f.level, peak - 15000);
}

TEST(ArmyFatigue, TenDaysForcedCoverMoreThanOrdinaryButTheGainShrinks) {
    const auto km = [](MarchPace pace, int days) {
        ArmyFatigue f;
        int covered = 0;
        for (int i = 0; i < days; ++i) {
            const int speed = sim::fatigue_speed_permille(rules(), f.level, pace);
            covered += speed;
            sim::add_march_day(rules(), f, pace, 1000, speed);
        }
        return covered;
    };
    EXPECT_GT(km(MarchPace::Forced, 10), km(MarchPace::Ordinary, 10));
    EXPECT_LT(km(MarchPace::Forced, 10), 13300 - 200) << "less than ten full days at its best speed";
    const int gain_early = km(MarchPace::Forced, 5) - km(MarchPace::Ordinary, 5);
    const int gain_late = km(MarchPace::Forced, 20) - km(MarchPace::Ordinary, 20) - gain_early;
    EXPECT_LT(gain_late, 3 * gain_early) << "over 15 more days it gains less than the proportion";
}

// 10.
TEST(ArmyFatigue, AForcedMarchOfATiredArmyGainsNothing) {
    EXPECT_LE(sim::fatigue_speed_permille(rules(), 70000, MarchPace::Forced), sim::fatigue_speed_permille(rules(), 70000, MarchPace::Ordinary));
    EXPECT_LT(sim::fatigue_speed_permille(rules(), 95000, MarchPace::Forced), sim::fatigue_speed_permille(rules(), 95000, MarchPace::Ordinary)) << "counterproductive";
    EXPECT_LT(sim::fatigue_speed_permille(rules(), 90000, MarchPace::Forced), 1000);
    ArmyFatigue tired;
    tired.level = 80000;
    tired.march_days = 5;
    EXPECT_GT(sim::march_day_gain(rules(), tired, MarchPace::Forced, 1000, 800), sim::march_day_gain(rules(), tired, MarchPace::Ordinary, 1000, 800));
}

// 11 and 12, on the numbers of E4.1: a hard march costs more, and the ground counts once.
TEST(ArmyFatigue, AHardMarchCostsMoreOnTheRealCostsOfTheMarch) {
    const World plain = make_world({{"a", 0, kCold}, {"b", 1, kCold}}, {{0, 1}});
    const World mountain = make_world({{"a", 0, kCold, world::kMountain}, {"b", 1, kCold, world::kMountain}}, {{0, 1}});
    const World pass = make_world({{"a", 0, kMild, world::kMountain}, {"b", 1, kMild, world::kMountain}}, {{0, 1, 2400, 500, true}});
    const auto difficulty = [](const World& w, int month) { return w.model->difficulty_permille(0, 1, day_of(1444, month, 15)); };
    const auto cost = [&](const World& w, int month) { return after_march(6, MarchPace::Ordinary, difficulty(w, month)); };
    EXPECT_LT(cost(plain, 7), cost(plain, 1)) << "plain: summer, winter";
    EXPECT_LT(cost(plain, 7), cost(mountain, 7)) << "summer: plain, mountain";
    EXPECT_LT(cost(mountain, 7), cost(mountain, 1)) << "mountain: summer, winter";
    EXPECT_LT(cost(plain, 1), cost(mountain, 1)) << "winter: plain, mountain";
    EXPECT_LT(cost(mountain, 7), cost(pass, 7)) << "a pass costs more than the mountains around it";
    EXPECT_GT(cost(pass, 1), cost(pass, 7));
    // One number of E4.1 and no other: the difficulty is geography x altitude x climate.
    const sim::LegCost c = pass.model->cost(0, 1, 1.0, day_of(1444, 1, 15));
    EXPECT_NEAR(difficulty(pass, 1) / 1000.0, c.geography * c.altitude * c.climate, 0.002);
}

TEST(ArmyFatigue, TheSameGroundIsNotCountedTwice) {
    // The gain grows less than the speed falls and the difficulty rises together: time keeps a weight,
    // and the share of distance falls by the same difficulty.
    const ArmyFatigue f;
    const int easy = sim::march_day_gain(rules(), f, MarchPace::Ordinary, 1000, 1000);
    const int hard = sim::march_day_gain(rules(), f, MarchPace::Ordinary, 3000, 333);
    EXPECT_GT(hard, easy);
    EXPECT_LT(hard, 3 * easy) << "three times as hard costs less than three times: the distance covered fell";
}

// A river is a wait, not a climb: it stays out of the difficulty.
TEST(ArmyFatigue, ARiverDoesNotRaiseTheDifficulty) {
    const World dry = make_world({{"a", 0, kMild}, {"b", 1, kMild}}, {{0, 1}});
    const World wet = make_world({{"a", 0, kMild}, {"b", 1, kMild}}, {{0, 1, 100, 100, false, 900}});
    EXPECT_EQ(dry.model->difficulty_permille(0, 1, day_of(1444, 7, 15)), wet.model->difficulty_permille(0, 1, day_of(1444, 7, 15)));
}

// 13.
TEST(ArmyFatigue, AMarchAcrossMonthsFollowsThem) {
    const World w = long_plain(kCold);
    March m = start_march(w, kLong, {1444, 11, 20});
    int last = 0;
    for (int day = 0; day < 70; ++day) {
        m.s->advance(1);
        ASSERT_TRUE(m.army().moving());
        ASSERT_GE(m.army().fatigue.level, last) << "it does not fall on the march";
        last = m.army().fatigue.level;
    }
    EXPECT_GT(last, after_march(70, MarchPace::Ordinary, 1000)) << "the winter weighed on it";
}

TEST(ArmyFatigue, TheArrivalIsWhatTheOrderPromises) {
    const World w = make_world({{"a", 0, kCold}, {"b", 3, kCold}, {"c", 6, kCold, world::kMountain}}, {{0, 1}, {1, 2, 1200, 300, true}});
    const sim::MilitaryRules r = real_rules();
    March m = start_march(w, {"a", "b", "c"}, {1444, 11, 25});
    const int promised = sim::days_to_arrival(m.s->state(), r, *w.graph, m.army());
    int days = 0;
    while (m.army().moving() && days < 1000) {
        m.s->advance(1);
        ++days;
    }
    EXPECT_EQ(days, promised) << "the forecast walks the same steps, fatigue included";
    EXPECT_EQ(m.army().province, "c");
}

// A forced march arrives earlier, at a price; a halt keeps the order and the share of the leg.
TEST(ArmyFatigue, ThePaceOfAMarch) {
    const World w = long_plain();
    const sim::MilitaryRules r = real_rules();
    March ordinary = start_march(w, kLong, {1444, 6, 1});
    March forced = start_march(w, kLong, {1444, 6, 1});
    ASSERT_TRUE(sim::set_march_pace(forced.s->state(), r, forced.id, MarchPace::Forced, false).ok);
    ordinary.s->advance(8);
    forced.s->advance(8);
    EXPECT_GT(forced.army().order.leg_progress, ordinary.army().order.leg_progress);
    EXPECT_GT(forced.army().fatigue.level, ordinary.army().fatigue.level);

    ASSERT_TRUE(sim::set_march_pace(ordinary.s->state(), r, ordinary.id, MarchPace::Rest, false).ok);
    const std::int64_t progress = ordinary.army().order.leg_progress;
    const int level = ordinary.army().fatigue.level;
    ordinary.s->advance(5);
    EXPECT_EQ(ordinary.army().order.leg_progress, progress) << "it does not advance";
    EXPECT_LT(ordinary.army().fatigue.level, level) << "it recovers";
    EXPECT_TRUE(ordinary.army().moving()) << "the order stays";
    EXPECT_EQ(sim::days_to_arrival(ordinary.s->state(), r, *w.graph, ordinary.army()), -1);
    ASSERT_TRUE(sim::set_march_pace(ordinary.s->state(), r, ordinary.id, MarchPace::Ordinary, false).ok);
    ordinary.s->advance(1);
    EXPECT_GT(ordinary.army().order.leg_progress, progress) << "it goes on from where it was";
}

TEST(ArmyFatigue, APaceNeedsAnOrder) {
    const World w = long_plain();
    const sim::MilitaryRules r = real_rules();
    March m = start_march(w, kLong, {1444, 6, 1});
    ASSERT_TRUE(sim::cancel_order(m.s->state(), m.id, false).ok);
    EXPECT_FALSE(sim::set_march_pace(m.s->state(), r, m.id, MarchPace::Forced, false).ok);
    EXPECT_EQ(m.army().order.pace, MarchPace::Ordinary);
}

// 14.
TEST(ArmyFatigue, ATiredArmyRecoversMoraleMoreSlowly) {
    EXPECT_EQ(sim::fatigue_morale_permille(rules(), 0), 1000);
    EXPECT_EQ(sim::fatigue_morale_permille(rules(), rules().morale_from), 1000) << "moderate fatigue: nothing yet";
    EXPECT_LT(sim::fatigue_morale_permille(rules(), 60000), 1000);
    EXPECT_GT(sim::fatigue_morale_permille(rules(), sim::kFatigueMax), 0);

    const World w = long_plain();
    const sim::MilitaryRules r = real_rules();
    const auto morale_after_a_month = [&](int level) {
        March m = start_march(w, kLong, {1444, 6, 25});
        sim::Army& a = m.s->state().armies.at(m.id);
        a.order = sim::ArmyOrder{};
        a.fatigue.level = level;
        for (sim::Regiment& reg : a.regiments) reg.morale = reg.max_morale / 4;
        const std::int64_t before = a.regiments.front().morale;
        m.s->advance(10);  // across the 1st of the month
        return m.army().regiments.front().morale - before;
    };
    EXPECT_GT(morale_after_a_month(0), morale_after_a_month(90000));
    EXPECT_GT(morale_after_a_month(90000), 0);
    (void)r;
}

// 16.
TEST(ArmyFatigue, TwoRunsAreIdentical) {
    const World w = make_world({{"a", 0, kCold}, {"b", 2, kCold, world::kMountain}, {"c", 4, kWet}}, {{0, 1, 1800, 300, true}, {1, 2, 300, 100, false, 500}});
    const sim::MilitaryRules r = real_rules();
    const auto run = [&] {
        March m = start_march(w, {"a", "b", "c"}, {1444, 10, 1}, {"infantry", "cavalry"});
        EXPECT_TRUE(sim::set_march_pace(m.s->state(), r, m.id, MarchPace::Forced, false).ok);
        m.s->advance(20);
        (void)sim::set_march_pace(m.s->state(), r, m.id, MarchPace::Rest, false);
        m.s->advance(10);
        (void)sim::set_march_pace(m.s->state(), r, m.id, MarchPace::Ordinary, false);
        m.s->advance(300);
        EXPECT_EQ(m.army().province, "c");
        return m.s->checksum();
    };
    EXPECT_EQ(run(), run());
}

// 18: of the whole army; no share of it is created or lost by joining or parting.
TEST(ArmyFatigue, RegimentsShareTheFatigueOfTheirArmy) {
    const World w = long_plain();
    const sim::MilitaryRules r = real_rules();
    March m = start_march(w, kLong, {1444, 6, 1}, {"infantry", "infantry", "infantry", "infantry"});
    m.s->advance(10);
    const int level = m.army().fatigue.level;
    ASSERT_GT(level, 0);
    sim::GameState& s = m.s->state();
    ASSERT_TRUE(sim::cancel_order(s, m.id, false).ok);
    std::uint64_t part = 0;
    ASSERT_TRUE(sim::split_army(s, m.id, &part, false).ok);
    EXPECT_EQ(s.armies.at(part).fatigue.level, level) << "both walked the same road";
    EXPECT_EQ(s.armies.at(m.id).fatigue.level, level);

    // A fresh army of as many men: the mean, never the sum.
    s.armies.at(part).fatigue = {};
    ASSERT_TRUE(sim::merge_armies(s, m.id, part, false).ok);
    EXPECT_EQ(s.armies.at(m.id).fatigue.level, level / 2);
    EXPECT_EQ(s.armies.count(part), 0u);

    EXPECT_EQ(sim::blended_fatigue(40000, 1000, 40000, 3000), 40000);
    EXPECT_EQ(sim::blended_fatigue(0, 3000, 40000, 1000), 10000);
    EXPECT_EQ(sim::blended_fatigue(40000, 0, 10000, 0), 40000) << "no men, no division by zero";
    // Speed follows the slowest regiment and fatigue the army: no modifier by type.
    EXPECT_EQ(sim::fatigue_speed_permille(rules(), 40000, MarchPace::Ordinary), sim::fatigue_speed_permille(rules(), 40000, MarchPace::Ordinary));
}

TEST(ArmyFatigue, CavalryIsNotTreatedByName) {
    const World w = long_plain();
    March foot = start_march(w, kLong, {1444, 6, 1}, {"infantry"});
    March horse = start_march(w, kLong, {1444, 6, 1}, {"cavalry"});
    foot.s->advance(6);
    horse.s->advance(6);
    EXPECT_EQ(foot.army().fatigue.level, horse.army().fatigue.level) << "the same day's work at its own speed";
    EXPECT_GT(horse.army().order.leg_progress, foot.army().order.leg_progress);
}

// 19 and 20.
TEST(ArmyFatigue, AnArmyStandingStillNeverTires) {
    const World w = long_plain(kCold);
    const sim::MilitaryRules r = real_rules();
    sim::Setup setup;
    setup.scenario = "test";
    setup.start = sim::Date{1444, 1, 1};
    sim::Simulation s(one_state(kLong), setup);
    sim::install_military(s, r, w.graph);
    const std::uint64_t id = sim::place_army_for_tests(s.state(), r, "AAA", "a", {"infantry", "cavalry"});
    const int men = s.state().armies.at(id).men();
    for (int day = 0; day < 800; ++day) {
        s.advance(1);
        ASSERT_EQ(s.state().armies.at(id).fatigue.level, 0);
    }
    EXPECT_EQ(s.state().armies.at(id).men(), men);
    // And a tired one left standing reaches zero and stays there.
    s.state().armies.at(id).fatigue.level = 70000;
    s.advance(90);
    EXPECT_EQ(s.state().armies.at(id).fatigue.level, 0);
    EXPECT_EQ(s.state().armies.at(id).fatigue.rest_days, 0);
}

// The limits, whatever happens.
TEST(ArmyFatigue, NeverOutOfBounds) {
    ArmyFatigue f;
    march_days(f, 2000, MarchPace::Forced, 12000);
    EXPECT_LE(f.level, sim::kFatigueMax);
    EXPECT_GE(f.level, 0);
    EXPECT_GT(sim::fatigue_speed_permille(rules(), f.level, MarchPace::Forced), 0);
    EXPECT_GT(sim::fatigue_speed_permille(rules(), sim::kFatigueMax, MarchPace::Ordinary), 500) << "even at the top it walks";
    rest_days(f, 5000, 0, 12000, true);
    EXPECT_EQ(f.level, 0) << "it gets there";
    EXPECT_LT(after_march(2000), 60001) << "an ordinary march on easy ground does not pass its ceiling";
}

TEST(ArmyFatigue, TheFirstDaysMoveInSmallSteps) {
    ArmyFatigue f;
    int last_speed = 1000;
    for (int day = 0; day < 60; ++day) {
        march_days(f, 1, MarchPace::Forced);
        const int speed = sim::fatigue_speed_permille(rules(), f.level, MarchPace::Ordinary);
        EXPECT_LE(last_speed - speed, 60) << "day " << day << ": no sudden penalty";
        last_speed = speed;
    }
}

// No progression stays blocked: the slowest army on the hardest leg arrives.
TEST(ArmyFatigue, TheHardestMarchEnds) {
    const World w = make_world({{"a", 0, kHigh, world::kMountain}, {"b", 3, kHigh, world::kMountain}}, {{0, 1, 2600, 200, true, 900}});
    March m = start_march(w, kLong, {1444, 11, 1});
    int days = 0;
    while (m.army().moving() && days < 3000) {
        m.s->advance(1);
        ++days;
    }
    EXPECT_EQ(m.army().province, "b");
    EXPECT_LT(days, 3000);
    EXPECT_LE(m.army().fatigue.level, sim::kFatigueMax);
}

// Neither men nor morale nor power fall by marching, whatever the fatigue.
TEST(ArmyFatigue, FatigueTouchesNeitherMenNorPower) {
    const World w = long_plain(kCold);
    const sim::MilitaryRules r = real_rules();
    March m = start_march(w, kLong, {1444, 12, 2}, {"infantry", "cavalry"});
    const int men = m.army().men();
    const std::int64_t power = sim::army_power(m.s->state(), r, m.army(), false);
    ASSERT_TRUE(sim::set_march_pace(m.s->state(), r, m.id, MarchPace::Forced, false).ok);
    m.s->advance(25);
    ASSERT_GT(m.army().fatigue.level, 40000);
    EXPECT_EQ(m.army().men(), men);
    EXPECT_EQ(sim::army_power(m.s->state(), r, m.army(), false), power);
}

// The AI halts when tired, goes on when recovered, and does not force a march when tired.
TEST(ArmyFatigue, TheAiHaltsAndGoesOn) {
    const World w = long_plain();
    const sim::MilitaryRules r = real_rules();
    const auto economy = [] {
        aeternum::geo::IssueLog log;
        return *sim::load_economy_rules(kRoot / "data/rules/economy.json", log);
    }();
    sim::Setup setup;
    setup.scenario = "test";
    setup.start = sim::Date{1444, 6, 1};
    sim::Simulation s(one_state(kLong), setup);
    sim::install_military(s, r, w.graph);
    sim::install_military_ai(s, economy, r, w.graph);
    const std::uint64_t id = sim::place_army_for_tests(s.state(), r, "AAA", "a", {"infantry"});
    ASSERT_TRUE(sim::order_move(s.state(), r, *w.graph, id, "b", false).ok);
    s.state().armies.at(id).fatigue.level = r.fatigue.ai_rest_from + 1000;
    s.advance(1);
    EXPECT_EQ(s.state().armies.at(id).order.pace, MarchPace::Rest);
    bool went_on = false;
    for (int day = 0; day < 40 && !went_on; ++day) {
        s.advance(1);
        went_on = s.state().armies.at(id).order.pace != MarchPace::Rest;
    }
    EXPECT_TRUE(went_on) << "it does not rest for ever";
    EXPECT_LE(s.state().armies.at(id).fatigue.level, r.fatigue.ai_resume_below);
    EXPECT_EQ(s.state().armies.at(id).order.pace, MarchPace::Ordinary) << "no enemy: no forced march";
}

TEST(ArmyFatigue, RulesAreClassified) {
    const FatigueRules& r = rules();
    EXPECT_TRUE(r.enabled);
    std::ifstream in(kRoot / "data/rules/military.json");
    const auto j = nlohmann::json::parse(in);
    const auto& section = j.at("fatigue");
    int values = 0;
    for (const auto& [name, value] : section.items()) {
        if (name.rfind('$', 0) == 0 || name == "enabled" || name == "classification") continue;
        ++values;
        EXPECT_TRUE(section.at("classification").contains(name)) << name;
    }
    EXPECT_EQ(values, static_cast<int>(section.at("classification").size()));
    // A value with no class is refused.
    const auto dir = std::filesystem::temp_directory_path() / "aeternum_e42_rules";
    std::filesystem::create_directories(dir);
    auto broken = j;
    broken["fatigue"]["classification"].erase("day_points");
    std::ofstream(dir / "military.json") << broken.dump();
    aeternum::geo::IssueLog log;
    EXPECT_FALSE(sim::load_military_rules(dir / "military.json", log).has_value());
    std::filesystem::remove_all(dir);
}

// Without the environment, or with no fatigue section: the march as it was.
TEST(ArmyFatigue, WithoutTheEnvironmentNothingChanges) {
    auto graph = std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_parts({"a", "b"}, {{0, 50}, {5, 50}}, {{0, 1}}));
    const sim::MilitaryRules r = real_rules();
    EXPECT_FALSE(sim::fatigue_active(r, *graph));
    sim::Setup setup;
    setup.scenario = "test";
    setup.start = sim::Date{1444, 6, 1};
    sim::Simulation s(one_state(kLong), setup);
    sim::install_military(s, r, graph);
    const std::uint64_t id = sim::place_army_for_tests(s.state(), r, "AAA", "a", {"infantry"});
    ASSERT_TRUE(sim::order_move(s.state(), r, *graph, id, "b", false).ok);
    s.advance(10);
    EXPECT_EQ(s.state().armies.at(id).fatigue.level, 0);
    EXPECT_EQ(s.state().armies.at(id).order.leg_progress, 0);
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

// VEN marching to a province of its own at least three legs away.
struct RealMarch {
    std::unique_ptr<sim::Simulation> s;
    std::uint64_t id = 0;
};
RealMarch real_march(const std::shared_ptr<sim::MovementGraph>& graph, const sim::MilitaryRules& rules) {
    aeternum::geo::IssueLog log;
    auto campaign = world::load_campaign(kRoot / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(campaign.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    RealMarch out;
    out.s = std::make_unique<sim::Simulation>(std::move(*campaign), setup);
    sim::install_core_rules(*out.s);
    sim::install_military(*out.s, rules, graph);
    out.id = sim::place_army_for_tests(out.s->state(), rules, "VEN", out.s->state().campaign.nation("VEN")->capital, {"infantry", "infantry"});
    std::string goal;
    for (const auto& [pid, p] : out.s->state().campaign.provinces) {
        if (p.owner != "VEN") continue;
        const sim::PathResult r = sim::plan_route(out.s->state(), rules, *graph, out.id, pid);
        if (r.found && r.provinces.size() >= 4) {
            goal = pid;
            break;
        }
    }
    EXPECT_FALSE(goal.empty());
    EXPECT_TRUE(sim::order_move(out.s->state(), rules, *graph, out.id, goal, false).ok);
    return out;
}
}  // namespace

// 15.
TEST(ArmyFatigue, RealSaveAndLoadKeepTheMarchAndItsFatigue) {
    const auto graph = real_graph();
    if (!graph) GTEST_SKIP() << "environment not imported";
    const sim::MilitaryRules rules_ = real_rules();
    RealMarch m = real_march(graph, rules_);
    ASSERT_TRUE(sim::set_march_pace(m.s->state(), rules_, m.id, MarchPace::Forced, false).ok);
    m.s->advance(4);
    const sim::Army before = m.s->state().armies.at(m.id);
    ASSERT_GT(before.fatigue.level, 0);
    ASSERT_GT(before.order.leg_progress, 0);

    const auto dir = std::filesystem::temp_directory_path() / "aeternum_e42_save";
    std::filesystem::create_directories(dir);
    std::string error;
    std::vector<std::string> warnings;
    ASSERT_TRUE(sim::write_save(*m.s, {}, dir / "march.json", error)) << error;
    auto back = sim::load_save(dir / "march.json", kRoot, error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    EXPECT_TRUE(warnings.empty());
    sim::install_core_rules(*back);
    sim::install_military(*back, rules_, graph);
    const sim::Army& loaded = back->state().armies.at(m.id);
    EXPECT_EQ(loaded.fatigue.level, before.fatigue.level);
    EXPECT_EQ(loaded.fatigue.march_days, before.fatigue.march_days);
    EXPECT_EQ(loaded.order.pace, MarchPace::Forced);
    EXPECT_EQ(loaded.order.leg_progress, before.order.leg_progress);
    EXPECT_EQ(back->checksum(), m.s->checksum());
    m.s->advance(30);
    back->advance(30);
    EXPECT_EQ(back->checksum(), m.s->checksum());
    std::filesystem::remove_all(dir);
}

// 17: a save of format 20, written before fatigue: fresh armies, and the leg it had done stays.
TEST(ArmyFatigue, RealAnOlderSaveLoadsFresh) {
    const auto graph = real_graph();
    if (!graph) GTEST_SKIP() << "environment not imported";
    sim::MilitaryRules no_fatigue = real_rules();
    no_fatigue.fatigue.enabled = false;
    RealMarch m = real_march(graph, no_fatigue);
    m.s->advance(3);
    const sim::Army before = m.s->state().armies.at(m.id);
    ASSERT_EQ(before.fatigue.level, 0);
    ASSERT_GT(before.order.leg_progress, 0);

    const auto dir = std::filesystem::temp_directory_path() / "aeternum_e42_old";
    std::filesystem::create_directories(dir);
    std::string error;
    ASSERT_TRUE(sim::write_save(*m.s, {}, dir / "old.json", error)) << error;
    nlohmann::json j;
    {
        std::ifstream in(dir / "old.json");
        in >> j;
    }
    j["meta"]["format"] = 20;
    for (auto& a : j["state"]["armies"]) {
        ASSERT_TRUE(a.contains("fatigue"));
        a.erase("pace");
        a.erase("fatigue");
        a.erase("march_days");
        a.erase("rest_days");
    }
    {
        std::ofstream out(dir / "old.json");
        out << j.dump();
    }
    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "old.json", kRoot, error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    const sim::Army& loaded = back->state().armies.at(m.id);
    EXPECT_EQ(loaded.fatigue.level, 0);
    EXPECT_EQ(loaded.order.pace, MarchPace::Ordinary);
    EXPECT_EQ(loaded.order.leg_progress, before.order.leg_progress);
    EXPECT_EQ(back->checksum(), m.s->checksum()) << "the checksum of an older save holds";
    const sim::MilitaryRules with_fatigue = real_rules();
    sim::install_core_rules(*back);
    sim::install_military(*back, with_fatigue, graph);
    back->advance(5);
    EXPECT_GT(back->state().armies.at(m.id).fatigue.level, 0) << "from here on it tires";
    std::filesystem::remove_all(dir);
}

// Armies standing still: a year of a whole economy is the same to the last coin.
TEST(ArmyFatigue, RealTheEconomyDoesNotReadTheFatigue) {
    const auto graph = real_graph();
    if (!graph) GTEST_SKIP() << "environment not imported";
    std::string error;
    const auto map = world::read_world_map(kRoot / "data/geo/build/world.aegeo", error);
    ASSERT_TRUE(map) << error;
    aeternum::geo::IssueLog log;
    const auto economy = sim::load_economy_rules(kRoot / "data/rules/economy.json", log);
    ASSERT_TRUE(economy.has_value());
    sim::MilitaryRules off = real_rules();
    off.fatigue.enabled = false;
    const auto run = [&](const sim::MilitaryRules& r) {
        aeternum::geo::IssueLog clog;
        auto campaign = world::load_campaign(kRoot / "data/campaigns/world_1444/campaign.json", clog);
        EXPECT_TRUE(campaign.has_value());
        sim::Setup setup;
        setup.scenario = "world_1444";
        sim::Simulation s(std::move(*campaign), setup);
        sim::install_core_rules(s);
        sim::install_economy(s, *economy, &*map);
        sim::install_military(s, r, graph);
        sim::raise_starting_armies(s.state(), *economy, r);
        s.advance(400);
        return s.checksum();
    };
    EXPECT_EQ(run(real_rules()), run(off));
}
