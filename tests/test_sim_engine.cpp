// Phase 3.1 (docs/simulation.md): the clock that turns real time into days, the
// calendar edge cases, periodic systems in any step size, the event queue and
// the initial state of the campaign. No window is opened.

#include <gtest/gtest.h>

#include <algorithm>
#include <set>

#include "sim/clock.hpp"
#include "sim/simulation.hpp"
#include "test_support.hpp"

using namespace aeternum;

namespace {

world::Campaign two_states() {
    world::Campaign c;
    c.id = "test";
    c.start_date = "1444-01-01";
    world::Nation a;
    a.tag = "AAA";
    a.name = "Alfa";
    c.nations.push_back(a);
    world::Nation b;
    b.tag = "BBB";
    b.name = "Beta";
    b.head.name = "Doge Bruno";
    b.head.reign_end = "1444-03-10";
    c.nations.push_back(b);
    c.provinces["p1"].owner = "AAA";
    c.provinces["p2"].owner = "BBB";
    return c;
}

sim::Simulation make() {
    sim::Setup setup;
    setup.scenario = "test";
    setup.seed = 3;
    return sim::Simulation(two_states(), setup);
}

sim::TimeConfig clock_config() {
    sim::TimeConfig c = sim::default_time_config();
    c.max_days_per_frame = 10;
    c.max_frame_seconds = 0.25;
    return c;
}

}  // namespace

// --- calendar -------------------------------------------------------------------------------

TEST(SimCalendar, DaysMonthsYearsAndLeapYears) {
    EXPECT_EQ(sim::add_days({1444, 1, 31}, 1), (sim::Date{1444, 2, 1}));
    EXPECT_EQ(sim::add_days({1444, 2, 28}, 1), (sim::Date{1444, 2, 29}));
    EXPECT_EQ(sim::add_days({1444, 2, 29}, 1), (sim::Date{1444, 3, 1}));
    EXPECT_EQ(sim::add_days({1445, 2, 28}, 1), (sim::Date{1445, 3, 1})) << "1445 is not a leap year";
    EXPECT_EQ(sim::add_days({1700, 2, 28}, 1), (sim::Date{1700, 3, 1})) << "1700: a century, not leap";
    EXPECT_EQ(sim::add_days({1600, 2, 28}, 1), (sim::Date{1600, 2, 29})) << "1600: divisible by 400";
    EXPECT_EQ(sim::add_days({1444, 12, 31}, 1), (sim::Date{1445, 1, 1}));
    EXPECT_FALSE(sim::valid({1445, 2, 29}));
    EXPECT_FALSE(sim::valid({1444, 13, 1}));
    EXPECT_FALSE(sim::valid({1444, 4, 31}));
    EXPECT_FALSE(sim::valid({1444, 0, 10}));
}

TEST(SimCalendar, ComparisonAndDistance) {
    EXPECT_TRUE(sim::Date({1444, 12, 31}) < sim::Date({1445, 1, 1}));
    EXPECT_TRUE(sim::Date({1444, 3, 1}) > sim::Date({1444, 2, 29}));
    EXPECT_TRUE(sim::Date({1453, 5, 29}) == sim::Date({1453, 5, 29}));
    EXPECT_EQ(sim::days_between({1444, 1, 1}, {1444, 12, 31}), 365);
    EXPECT_EQ(sim::days_between({1444, 1, 1}, {1821, 12, 31}), 138061);
    EXPECT_EQ(sim::days_between({1445, 1, 1}, {1444, 1, 1}), -366);
}

// --- clock: real time -> days ---------------------------------------------------------------

TEST(SimClock, RunsOnlyWhenResumed) {
    sim::SimulationClock clock(clock_config());
    EXPECT_TRUE(clock.paused()) << "a campaign starts paused";
    EXPECT_EQ(clock.due(5.0), 0);
    clock.set_paused(false);
    clock.set_speed(3);  // 8 days per second
    int days = 0;
    for (int f = 0; f < 60; ++f) days += clock.due(1.0 / 60.0);
    EXPECT_NEAR(days, 8, 1);
    clock.set_paused(true);
    EXPECT_EQ(clock.due(1.0), 0) << "no day passes while paused";
    EXPECT_EQ(clock.backlog(), 0) << "and resuming does not jump";
    clock.set_speed(99);
    EXPECT_EQ(clock.speed(), clock.speed_count());
    clock.set_speed(-3);
    EXPECT_EQ(clock.speed(), 1);
}

TEST(SimClock, FrameRateDoesNotChangeTheDays) {
    for (const int fps : {24, 30, 60, 144, 300}) {
        sim::SimulationClock clock(clock_config());
        clock.set_paused(false);
        clock.set_speed(3);
        int days = 0;
        for (int f = 0; f < fps * 10; ++f) days += clock.due(1.0 / fps);
        EXPECT_NEAR(days + clock.backlog(), 80, 1) << fps << " fps: 10 s at 8 days per second";
    }
}

TEST(SimClock, SlowFramesKeepTheirDaysForLater) {
    sim::SimulationClock clock(clock_config());
    clock.set_paused(false);
    clock.set_speed(5);  // 50 days per second
    EXPECT_EQ(clock.due(0.25), 10) << "12.5 days are due, 10 run now";
    EXPECT_EQ(clock.backlog(), 2) << "the rest waits, it is not dropped";
    EXPECT_EQ(clock.due(0.001), 2) << "and runs in the next frame";
    EXPECT_EQ(clock.due(0.25), 10);
    const int pending = clock.backlog();
    EXPECT_GT(pending, 0);
    clock.set_speed(1);
    EXPECT_EQ(clock.backlog(), pending) << "changing speed keeps what is pending";
}

TEST(SimClock, LongRenderingStallIsNotAJump) {
    sim::SimulationClock clock(clock_config());
    clock.set_paused(false);
    clock.set_speed(5);
    // The window was dragged for half a minute: it counts as a quarter of a second.
    int total = clock.due(30.0);
    EXPECT_LE(total, 10);
    EXPECT_LE(clock.backlog(), 20) << "bounded backlog: no 1500-day catch-up";
    for (int f = 0; f < 10; ++f) total += clock.due(0.0001);
    EXPECT_LE(total, 13) << "about 0.25 s of campaign time, never more";
}

TEST(SimClock, ConfigurationComesFromTheDataFile) {
    geo::IssueLog log;
    const auto c = sim::load_time_config(test::source_dir() / "data/rules/time.json", log);
    ASSERT_TRUE(c.has_value());
    EXPECT_EQ(c->speeds.size(), 5u);
    EXPECT_EQ(c->end_date, (sim::Date{1821, 12, 31}));
    sim::SimulationClock clock(*c);
    EXPECT_EQ(clock.speed(), c->default_speed);
    const auto dir = test::temp_dir("time_config");
    test::write_file(dir / "bad.json", R"({"speeds": [], "default_speed": 1, "max_days_per_frame": 10, "max_frame_seconds": 0.25, "end_date": "1821"})");
    geo::IssueLog bad;
    EXPECT_FALSE(sim::load_time_config(dir / "bad.json", bad).has_value());
    EXPECT_TRUE(bad.has_errors());
}

// --- systems --------------------------------------------------------------------------------

TEST(SimSystems, PeriodicSystemsRunOncePerPeriodInAnyStep) {
    auto count = [](int step) {
        auto s = make();
        int monthly = 0, yearly = 0, daily = 0;
        s.add_system("d", sim::Phase::Daily, [&](sim::GameState&, sim::Rng&) { ++daily; });
        s.add_system("m", sim::Phase::Monthly, [&](sim::GameState&, sim::Rng&) { ++monthly; });
        s.add_system("y", sim::Phase::Yearly, [&](sim::GameState&, sim::Rng&) { ++yearly; });
        int months = 0;
        for (int done = 0; done < 3653; done += step) months += s.run(std::min(step, 3653 - done)).months;
        EXPECT_EQ(months, monthly) << "the report counts what the systems saw";
        return std::tuple{daily, monthly, yearly};
    };
    const auto one = count(1), ten = count(10), all = count(3653);
    EXPECT_EQ(one, ten);
    EXPECT_EQ(one, all) << "a ten-year jump runs every month and every year exactly once";
    EXPECT_EQ(std::get<0>(one), 3653);
    EXPECT_EQ(std::get<1>(one), 120);
    EXPECT_EQ(std::get<2>(one), 10);
}

// --- events ---------------------------------------------------------------------------------

TEST(SimEvents, RunOnTheirDayOnceAndCanBeCancelled) {
    auto s = make();
    int runs = 0;
    s.on_event("t", [&](sim::GameState&, const sim::ScheduledEvent&) { ++runs; });
    const int d = s.state().today;
    const auto a = s.schedule(d + 10, "t", "", "a");
    const auto b = s.schedule(d + 20, "t", "", "b");
    EXPECT_NE(a, b);
    s.advance(9);
    EXPECT_EQ(runs, 0) << "not one day early";
    EXPECT_EQ(s.event_status(a), sim::EventStatus::Pending);
    EXPECT_EQ(s.upcoming(d + 10).size(), 1u);
    EXPECT_TRUE(s.cancel(b));
    EXPECT_FALSE(s.cancel(b)) << "already cancelled";
    s.advance(1);
    EXPECT_EQ(runs, 1);
    EXPECT_EQ(s.event_status(a), sim::EventStatus::Done);
    EXPECT_FALSE(s.cancel(a)) << "what ran cannot be cancelled";
    s.advance(100);
    EXPECT_EQ(runs, 1) << "once, and the cancelled one never";
    EXPECT_EQ(s.event_status(b), sim::EventStatus::Cancelled);
    EXPECT_EQ(s.event_status(999), sim::EventStatus::Unknown);
}

TEST(SimEvents, SameDayFollowsPriorityThenOrder) {
    auto s = make();
    std::vector<std::string> seen;
    s.on_event("t", [&](sim::GameState&, const sim::ScheduledEvent& e) { seen.push_back(e.text); });
    const int d = s.state().today + 1;
    s.schedule(sim::EventSpec{d, "t", "", "low", "", 0, ""});
    s.schedule(sim::EventSpec{d, "t", "", "high", "", 5, ""});
    s.schedule(sim::EventSpec{d, "t", "", "low2", "", 0, ""});
    s.advance(1);
    EXPECT_EQ(seen, (std::vector<std::string>{"high", "low", "low2"}));
}

TEST(SimEvents, KeyedEventsAreNeverDuplicated) {
    auto s = make();
    int runs = 0;
    s.on_event("t", [&](sim::GameState&, const sim::ScheduledEvent&) { ++runs; });
    const int d = s.state().today + 5;
    const auto id = s.schedule(sim::EventSpec{d, "t", "AAA", "x", "", 0, "unique:AAA"});
    EXPECT_EQ(s.schedule(sim::EventSpec{d + 3, "t", "AAA", "x", "", 0, "unique:AAA"}), id) << "pending: the same event";
    EXPECT_EQ(s.state().schedule.size(), 1u);
    s.advance(10);
    EXPECT_EQ(runs, 1);
    EXPECT_EQ(s.schedule(sim::EventSpec{d + 30, "t", "AAA", "x", "", 0, "unique:AAA"}), 0u) << "already ran: refused";
    s.advance(60);
    EXPECT_EQ(runs, 1);
}

TEST(SimEvents, AcceleratedRunsExecuteEveryDueEventOnItsDay) {
    auto s = make();
    std::vector<int> days;
    s.on_event("t", [&](sim::GameState& st, const sim::ScheduledEvent& e) {
        EXPECT_EQ(st.today, e.day) << "on its own day, even inside a long jump";
        days.push_back(e.day);
    });
    const int d = s.state().today;
    for (int k = 500; k >= 5; k -= 5) s.schedule(d + k, "t", "", "");
    const sim::AdvanceReport r = s.run(1000);
    EXPECT_EQ(r.events, 100);
    EXPECT_EQ(days.size(), 100u);
    EXPECT_TRUE(std::is_sorted(days.begin(), days.end()));
    EXPECT_EQ(r.days, 1000);
}

TEST(SimEvents, ReportTellsTheInterfaceWhatChanged) {
    auto s = make();
    sim::install_core_rules(s);
    sim::schedule_documented_events(s);
    const auto quiet = s.run(30);
    EXPECT_FALSE(quiet.changes.heads);
    EXPECT_EQ(quiet.months, 0);
    const auto reign = s.run(70);  // 10 March 1444: the documented reign ends
    EXPECT_TRUE(reign.changes.heads);
    EXPECT_EQ(reign.months, 3) << "1 February, 1 March, 1 April";
    EXPECT_FALSE(reign.finished);
}

// --- the state of the campaign ----------------------------------------------------------------

TEST(SimState, StartsFromTheScenarioAndLeavesItUntouched) {
    geo::IssueLog log;
    const auto file = test::source_dir() / "data/campaigns/world_1444/campaign.json";
    auto original = world::load_campaign(file, log);
    ASSERT_TRUE(original.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.seed = 777;
    setup.end = sim::Date{1821, 12, 31};
    sim::Simulation s(world::Campaign(*original), setup);
    sim::install_core_rules(s);
    sim::schedule_documented_events(s);
    EXPECT_EQ(s.state().seed, 777u) << "the seed is recorded in the state";
    EXPECT_EQ(sim::format_iso(s.state().date()), original->start_date) << "start date from the scenario";
    EXPECT_EQ(s.state().end_day, sim::to_serial({1821, 12, 31}));
    std::set<std::string> tags;
    for (const auto& n : s.state().campaign.nations) EXPECT_TRUE(tags.insert(n.tag).second) << "duplicate nation " << n.tag;
    EXPECT_EQ(s.state().campaign.provinces.size(), original->provinces.size());
    s.advance(365 * 20);
    auto again = world::load_campaign(file, log);
    ASSERT_TRUE(again.has_value());
    ASSERT_EQ(s.state().campaign.nations.size(), again->nations.size());
    for (std::size_t i = 0; i < again->nations.size(); ++i) {
        EXPECT_EQ(s.state().campaign.nations[i].name, again->nations[i].name);
        EXPECT_EQ(s.state().campaign.nations[i].color, again->nations[i].color);
        EXPECT_EQ(s.state().campaign.nations[i].capital, again->nations[i].capital);
        EXPECT_EQ(again->nations[i].head.name, original->nations[i].head.name) << "the scenario file is never written";
    }
}
