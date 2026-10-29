// Campaign simulation, phase 3.1 (docs/simulation.md): calendar, order of the
// updates, scheduled events, controlled randomness, determinism, end date and
// the first rule fed by the scenario data.

#include <gtest/gtest.h>

#include "sim/simulation.hpp"
#include "test_support.hpp"

using namespace aeternum;

namespace {

world::Campaign tiny() {
    world::Campaign c;
    c.id = "test";
    c.start_date = "1444-01-01";
    world::Nation a;
    a.tag = "AAA";
    a.name = "Alfa";
    a.head.name = "Re Alfonso";
    a.head.reign_end = "1445";
    c.nations.push_back(a);
    world::Nation b;
    b.tag = "BBB";
    b.name = "Beta";
    b.head.name = "Doge Bruno";
    b.head.reign_end = "1444-03-10";
    b.head.heir_name = "Bernardo";
    c.nations.push_back(b);
    c.provinces["p1"].owner = "AAA";
    c.provinces["p2"].owner = "BBB";
    return c;
}

sim::Simulation make(std::uint64_t seed = 7) {
    sim::Setup setup;
    setup.scenario = "test";
    setup.seed = seed;
    return sim::Simulation(tiny(), setup);
}

}  // namespace

TEST(Simulation, CalendarIsExact) {
    EXPECT_TRUE(sim::is_leap_year(1444));
    EXPECT_FALSE(sim::is_leap_year(1700));
    EXPECT_TRUE(sim::is_leap_year(1600));
    for (int s = sim::to_serial({1444, 1, 1}); s <= sim::to_serial({1821, 12, 31}); s += 37) EXPECT_EQ(sim::to_serial(sim::from_serial(s)), s);
    EXPECT_EQ(sim::add_days({1444, 2, 28}, 1), (sim::Date{1444, 2, 29}));
    EXPECT_EQ(sim::add_days({1444, 12, 31}, 1), (sim::Date{1445, 1, 1}));
    EXPECT_EQ(sim::to_serial({1445, 1, 1}) - sim::to_serial({1444, 1, 1}), 366);
    EXPECT_EQ(sim::format_it({1444, 11, 11}), "11 novembre 1444");
    EXPECT_EQ(sim::format_iso({1444, 1, 5}), "1444-01-05");
    EXPECT_EQ(sim::parse_date("1453-05-29"), (sim::Date{1453, 5, 29}));
    EXPECT_FALSE(sim::parse_date("1453").has_value()) << "a year is not a day";
    EXPECT_FALSE(sim::parse_date("1453-02-30").has_value());
}

TEST(Simulation, UpdatesRunInOrderDailyMonthlyYearly) {
    auto s = make();
    std::vector<std::string> trace;
    int daily = 0, monthly = 0, yearly = 0;
    s.add_system("yearly", sim::Phase::Yearly, [&](sim::GameState&, sim::Rng&) { ++yearly; trace.push_back("Y"); });
    s.add_system("daily", sim::Phase::Daily, [&](sim::GameState&, sim::Rng&) { ++daily; trace.push_back("D"); });
    s.add_system("monthly", sim::Phase::Monthly, [&](sim::GameState&, sim::Rng&) { ++monthly; trace.push_back("M"); });
    EXPECT_EQ(s.system_names(), (std::vector<std::string>{"daily", "monthly", "yearly"}));
    s.on_event("probe", [&](sim::GameState&, const sim::ScheduledEvent&) { trace.push_back("E"); });
    s.schedule(s.state().today + 31, "probe", "", "");  // 1 February
    EXPECT_EQ(s.advance(366), 366) << "1444 is a leap year: back to 1 January 1445";
    EXPECT_EQ(s.state().date(), (sim::Date{1445, 1, 1}));
    EXPECT_EQ(daily, 366);
    EXPECT_EQ(monthly, 12) << "on the first day of February ... December and January 1445";
    EXPECT_EQ(yearly, 1);
    // On 1 February: the event first, then daily, then monthly.
    const auto e = std::find(trace.begin(), trace.end(), "E");
    ASSERT_NE(e, trace.end());
    EXPECT_EQ(*(e + 1), "D");
    EXPECT_EQ(*(e + 2), "M");
    EXPECT_EQ(trace.back(), "Y");
}

TEST(Simulation, ScheduledEventsKeepTheirOrder) {
    auto s = make();
    std::vector<std::string> seen;
    s.on_event("e", [&](sim::GameState& st, const sim::ScheduledEvent& ev) {
        seen.push_back(ev.text);
        if (ev.text == "b") st.log.push_back({st.today, "x", "", "b ran"});
    });
    const int d = s.state().today;
    s.schedule(d + 2, "e", "", "c");
    s.schedule(d + 1, "e", "", "a");
    s.schedule(d + 2, "e", "", "d");
    s.schedule(d + 1, "e", "", "b");
    s.schedule(d + 1, "nobody", "AAA", "orphan");
    s.advance(3);
    EXPECT_EQ(seen, (std::vector<std::string>{"a", "b", "c", "d"})) << "by date, then in the order scheduled";
    bool unhandled = false;
    for (const auto& l : s.state().log) unhandled = unhandled || l.kind == "unhandled";
    EXPECT_TRUE(unhandled) << "an event without a rule is reported, not silently dropped";
    EXPECT_TRUE(s.state().schedule.empty());
}

TEST(Simulation, RandomnessIsSeededAndPerStream) {
    sim::Rng a(42), b(42), c(43);
    for (int i = 0; i < 100; ++i) {
        const auto x = a.next();
        EXPECT_EQ(x, b.next());
        (void)c.next();
    }
    EXPECT_NE(sim::Rng(42).next(), sim::Rng(43).next());
    // Streams depend on (seed, key, day), not on what other systems drew.
    EXPECT_EQ(sim::Rng::stream(1, "economy", 100).next(), sim::Rng::stream(1, "economy", 100).next());
    EXPECT_NE(sim::Rng::stream(1, "economy", 100).next(), sim::Rng::stream(1, "economy", 101).next());
    EXPECT_NE(sim::Rng::stream(1, "economy", 100).next(), sim::Rng::stream(1, "war", 100).next());
    sim::Rng r(9);
    int hits[3] = {0, 0, 0};
    for (int i = 0; i < 30000; ++i) {
        const int v = r.range(0, 2);
        ASSERT_GE(v, 0);
        ASSERT_LE(v, 2);
        ++hits[v];
    }
    for (const int h : hits) EXPECT_NEAR(h, 10000, 500);
    for (int i = 0; i < 1000; ++i) {
        const double u = r.uniform();
        EXPECT_GE(u, 0.0);
        EXPECT_LT(u, 1.0);
    }
}

// The same seed and the same days give the same world, however the days are split.
TEST(Simulation, DeterministicWhateverTheStepping) {
    auto with_noise = [](sim::Simulation& s) {
        s.add_system("noise", sim::Phase::Monthly, [](sim::GameState& st, sim::Rng& rng) {
            if (rng.chance(0.5)) st.log.push_back({st.today, "noise", "", std::to_string(rng.range(0, 1000))});
        });
        sim::install_core_rules(s);
        sim::schedule_documented_events(s);
    };
    auto one = make(11), many = make(11), other = make(12);
    with_noise(one);
    with_noise(many);
    with_noise(other);
    one.advance(800);
    for (int i = 0; i < 80; ++i) many.advance(10);
    other.advance(800);
    EXPECT_EQ(one.checksum(), many.checksum()) << "frame size does not change the result";
    EXPECT_EQ(one.state().log.size(), many.state().log.size());
    EXPECT_NE(one.checksum(), other.checksum()) << "the seed matters";
}

TEST(Simulation, StopsAtTheEndDate) {
    sim::Setup setup;
    setup.seed = 1;
    setup.end = sim::Date{1444, 1, 11};
    sim::Simulation s(tiny(), setup);
    EXPECT_EQ(s.advance(100), 10);
    EXPECT_TRUE(s.finished());
    EXPECT_EQ(s.advance(5), 0) << "no day after the end";
    EXPECT_EQ(s.state().date(), (sim::Date{1444, 1, 11}));
}

// The first rule fed by the scenario: documented reigns end at the documented time.
TEST(Simulation, DocumentedReignsEndWithoutInventedDays) {
    auto s = make();
    sim::install_core_rules(s);
    const sim::DataEvents ev = sim::schedule_documented_events(s);
    EXPECT_EQ(ev.scheduled, 2);
    EXPECT_EQ(ev.imprecise, 1) << "'1445' is a year, applied on 1 January 1446";
    s.advance(sim::to_serial({1444, 3, 10}) - s.state().today);
    EXPECT_TRUE(s.state().campaign.nation("BBB")->head.empty()) << "exact date: that day";
    EXPECT_FALSE(s.state().campaign.nation("AAA")->head.empty());
    s.advance(sim::to_serial({1445, 12, 31}) - s.state().today);
    EXPECT_FALSE(s.state().campaign.nation("AAA")->head.empty()) << "still possibly reigning on 31 December 1445";
    s.advance(1);
    EXPECT_TRUE(s.state().campaign.nation("AAA")->head.empty());
    ASSERT_GE(s.state().log.size(), 2u);
    EXPECT_NE(s.state().log[0].text.find("Bernardo"), std::string::npos) << "a documented heir is named, not enthroned";
    EXPECT_EQ(s.state().campaign.nation("BBB")->head.heir_name, "Bernardo");
    EXPECT_EQ(s.state().campaign.provinces.at("p1").owner, "AAA") << "nothing else changed";
}

TEST(Simulation, RealCampaignRunsForYears) {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    ASSERT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    sim::Simulation s(std::move(*c), setup);
    sim::install_core_rules(s);
    const auto ev = sim::schedule_documented_events(s);
    EXPECT_GT(ev.scheduled, 50) << "the dataset documents reign ends";
    EXPECT_EQ(s.advance(365 * 10), 365 * 10);
    EXPECT_EQ(s.state().date().year, 1453);
    std::size_t ended = 0;
    for (const auto& l : s.state().log) ended += l.kind == "reign_end" ? 1u : 0u;
    EXPECT_GT(ended, 10u);
    const world::Nation* venice = s.state().campaign.nation("VEN");
    ASSERT_NE(venice, nullptr);
    EXPECT_EQ(venice->head.name, "Francesco Foscari") << "doge until 1457";
}

