// The first gameplay loop, phase 2.5: a campaign started for a chosen state, a
// clock that only runs when resumed, monthly accounts the player is told about,
// a decision with requirements, costs and effects, other states that act by
// their own rules, and a saved game that continues exactly where it stopped.
// Everything goes through the same functions the game calls.

#include <gtest/gtest.h>

#include <algorithm>

#include "sim/ai.hpp"
#include "sim/clock.hpp"
#include "sim/economy.hpp"
#include "sim/journal.hpp"
#include "sim/save.hpp"
#include "test_support.hpp"

using namespace aeternum;
namespace fs = std::filesystem;

namespace {

sim::EconomyRules rules() {
    geo::IssueLog log;
    auto r = sim::load_economy_rules(test::source_dir() / "data/rules/economy.json", log);
    EXPECT_TRUE(r.has_value());
    return r ? *r : sim::EconomyRules{};
}

// The game's own setup of a new campaign (Application::load_campaign_data):
// scenario, core rules, documented events, economy, economic AI.
sim::Simulation new_game(const std::string& player, const sim::EconomyRules& r) {
    geo::IssueLog log;
    auto c = world::load_campaign(test::source_dir() / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = player;
    sim::Simulation s(std::move(*c), setup);
    sim::install_core_rules(s);
    sim::schedule_documented_events(s);
    sim::install_economy(s, r, nullptr);
    sim::install_economic_ai(s, r);
    return s;
}

// Two states with land: AAA (the player, three provinces) and BBB (one).
sim::Simulation tiny(const std::string& player) {
    world::Campaign c;
    c.start_date = "1444-01-01";
    world::Nation a;
    a.tag = "AAA";
    a.name = "Alfa";
    a.capital = "a1";
    world::Nation b;
    b.tag = "BBB";
    b.name = "Beta";
    c.nations = {a, b};
    for (const char* id : {"a1", "a2", "a3"}) c.provinces[id].owner = "AAA";
    c.provinces["b1"].owner = "BBB";
    sim::Setup setup;
    setup.scenario = "test";
    setup.player = player;
    return sim::Simulation(std::move(c), setup);
}

int count_kind(const std::vector<sim::Notice>& notices, const std::string& kind) {
    return static_cast<int>(std::count_if(notices.begin(), notices.end(), [&](const sim::Notice& n) { return n.kind == kind; }));
}

}  // namespace

TEST(Gameplay, NewCampaignStartsOnTheScenarioDateForTheChosenState) {
    const auto r = rules();
    auto s = new_game("VEN", r);
    const auto& st = s.state();
    EXPECT_EQ(sim::format_iso(st.date()), "1444-01-01");
    EXPECT_EQ(st.player, "VEN");
    ASSERT_NE(st.campaign.nation("VEN"), nullptr);
    ASSERT_TRUE(st.countries.count("VEN"));
    EXPECT_GT(st.countries.at("VEN").treasury, 0) << "a starting treasury from the rules";
    EXPECT_GT(sim::provinces_held(st, "VEN"), 0);
    const auto systems = s.system_names();
    EXPECT_NE(std::find(systems.begin(), systems.end(), "economy"), systems.end());
    EXPECT_NE(std::find(systems.begin(), systems.end(), "ai_economy"), systems.end());
    EXPECT_TRUE(sim::notices(st).empty()) << "nothing has happened yet";
}

TEST(Gameplay, PausedClockMovesNothingAndResumedClockMovesTheCalendar) {
    const auto r = rules();
    auto s = new_game("VEN", r);
    geo::IssueLog log;
    auto config = sim::load_time_config(test::source_dir() / "data/rules/time.json", log);
    ASSERT_TRUE(config.has_value());
    sim::SimulationClock clock(*config);
    clock.reset();
    ASSERT_TRUE(clock.paused()) << "a new campaign starts paused";
    const std::uint64_t before = s.checksum();
    for (int frame = 0; frame < 120; ++frame) s.run(clock.due(1.0 / 60.0));
    EXPECT_EQ(s.checksum(), before) << "two seconds of pause change nothing";
    EXPECT_EQ(sim::format_iso(s.state().date()), "1444-01-01");
    clock.set_paused(false);
    int days = 0;
    for (int frame = 0; frame < 600; ++frame) days += s.run(clock.due(1.0 / 60.0)).days;
    EXPECT_GT(days, 0);
    EXPECT_EQ(s.state().today, s.state().start_day + days) << "the calendar moved exactly by the days run";
    const int at_pause = s.state().today;
    clock.set_paused(true);
    for (int frame = 0; frame < 60; ++frame) s.run(clock.due(1.0 / 60.0));
    EXPECT_EQ(s.state().today, at_pause);
}

TEST(Gameplay, MonthlyAccountsMoveTheTreasuryAndReachOnlyThePlayer) {
    const auto r = rules();
    auto s = tiny("AAA");
    sim::install_economy(s, r, nullptr);
    const sim::Money t0 = s.state().countries.at("AAA").treasury;
    const sim::Ledger expected = sim::forecast(s.state(), r, "AAA");
    s.advance(31);  // 1 February: January closes
    EXPECT_EQ(s.state().countries.at("AAA").treasury, t0 + expected.balance());
    const auto told = sim::notices(s.state());
    ASSERT_EQ(count_kind(told, "accounts"), 1) << "one closing a month, for the player only";
    EXPECT_TRUE(told.front().own);
    EXPECT_FALSE(told.front().warning) << "a positive balance is information, not a warning";
    EXPECT_NE(told.front().text.find(sim::format_money(s.state().countries.at("AAA").treasury)), std::string::npos)
        << "the message gives the treasury after the accounts";
    // A month with a deficit: a warning, and the forced loan that covers it.
    s.state().countries["AAA"].treasury = -1 * sim::kDucat;
    for (int p = 0; p < 3; ++p) s.state().provinces["a" + std::to_string(p + 1)].development = 1;
    s.state().countries["AAA"].loans = {500000 * sim::kDucat};  // interest larger than the income
    const std::size_t mark = s.state().log.size();
    s.advance(29);  // 1 March (1444 is a leap year)
    const auto march = sim::notices(s.state(), mark);
    EXPECT_EQ(count_kind(march, "deficit"), 1);
    EXPECT_EQ(count_kind(march, "forced_loan"), 1);
    EXPECT_TRUE(std::all_of(march.begin(), march.end(), [](const sim::Notice& n) { return n.own && n.warning; }));
}

TEST(Gameplay, DecisionNeedsItsRequirementsThenAppliesCostAndEffect) {
    const auto r = rules();
    auto s = tiny("AAA");
    sim::install_economy(s, r, nullptr);
    auto& st = s.state();
    st.countries["AAA"].treasury = 0;
    const std::uint64_t before = s.checksum();
    const auto refused = sim::invest_in_province(st, r, "AAA", "a2");
    EXPECT_FALSE(refused.ok);
    EXPECT_FALSE(refused.reason.empty()) << "the interface can say why";
    EXPECT_EQ(s.checksum(), before) << "a refused decision changes nothing";
    EXPECT_FALSE(sim::can_invest(st, r, "AAA", "b1").ok) << "not in another state's province";

    st.countries["AAA"].treasury = 1000 * sim::kDucat;
    const sim::Money cost = sim::investment_cost(st, r, "a2");
    const int development = st.provinces["a2"].development;
    const sim::Money income = sim::forecast(st, r, "AAA").income();
    ASSERT_TRUE(sim::can_invest(st, r, "AAA", "a2").ok);
    ASSERT_TRUE(sim::invest_in_province(st, r, "AAA", "a2").ok);
    EXPECT_EQ(st.countries["AAA"].treasury, 1000 * sim::kDucat - cost) << "the cost leaves the treasury";
    EXPECT_EQ(st.provinces["a2"].development, development + 1) << "the effect is applied";
    EXPECT_GT(sim::forecast(st, r, "AAA").income(), income) << "and pays back every month";
    const auto told = sim::recent_notices(st, 1);
    ASSERT_EQ(told.size(), 1u);
    EXPECT_EQ(told.front().kind, "invest") << "the decision is in the player's journal";
}

TEST(Gameplay, OtherStatesActByTheirOwnRulesDeterministically) {
    const auto r = rules();
    auto run = [&] {
        auto s = tiny("AAA");
        sim::install_economy(s, r, nullptr);
        sim::install_economic_ai(s, r);
        s.state().countries["BBB"].treasury = 2000 * sim::kDucat;  // enough to invest above the reserve
        s.state().countries["AAA"].treasury = 2000 * sim::kDucat;
        const int bbb = sim::total_development(s.state(), "BBB"), aaa = sim::total_development(s.state(), "AAA");
        s.advance(365);
        EXPECT_GT(sim::total_development(s.state(), "BBB"), bbb) << "the AI invested its surplus";
        EXPECT_EQ(sim::total_development(s.state(), "AAA"), aaa) << "the player's state is left to the player";
        return s.checksum();
    };
    EXPECT_EQ(run(), run()) << "the same campaign takes the same decisions";
}

TEST(Gameplay, StateStaysConsistentOverManyMonths) {
    const auto r = rules();
    auto s = tiny("AAA");
    sim::install_economy(s, r, nullptr);
    sim::install_economic_ai(s, r);
    for (int month = 0; month < 36; ++month) {
        const sim::Money before = s.state().countries.at("AAA").treasury;
        const std::size_t loans = s.state().countries.at("AAA").loans.size();
        const int today = s.state().today;
        const sim::Date d = s.state().date();
        const int days = sim::to_serial(d.month == 12 ? sim::Date{d.year + 1, 1, 1} : sim::Date{d.year, d.month + 1, 1}) - today;
        s.advance(days);
        const auto& c = s.state().countries.at("AAA");
        ASSERT_EQ(c.loans.size(), loans) << "no forced loan in this campaign";
        EXPECT_EQ(c.treasury, before + c.last_month.balance()) << "month " << month << ": only the accounts moved the treasury";
        for (const auto& [tag, country] : s.state().countries) {
            EXPECT_GE(country.stability, r.stability_min);
            EXPECT_LE(country.stability, r.stability_max);
        }
        for (const auto& [id, p] : s.state().provinces) EXPECT_LE(p.development, r.development_max) << id;
    }
    EXPECT_EQ(count_kind(sim::notices(s.state()), "accounts") + count_kind(sim::notices(s.state()), "deficit"), 36)
        << "one notice per month closed";
}

TEST(Gameplay, SavedGameContinuesExactlyWithItsEconomyAndJournal) {
    const auto r = rules();
    auto s = new_game("VEN", r);
    s.advance(95);  // three months of accounts, AI decisions, documented events
    s.state().countries["VEN"].treasury += 2000 * sim::kDucat;
    const world::Nation* ven = s.state().campaign.nation("VEN");
    ASSERT_NE(ven, nullptr);
    ASSERT_TRUE(sim::invest_in_province(s.state(), r, "VEN", ven->capital).ok);
    const auto dir = test::temp_dir("gameplay_save");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "partita.json", error)) << error;

    std::vector<std::string> warnings;
    auto back = sim::load_save(dir / "partita.json", test::source_dir(), error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    // The game reinstalls the same rules on a loaded save (Application::load_game).
    sim::install_core_rules(*back);
    sim::install_economy(*back, r, nullptr);
    sim::install_economic_ai(*back, r);
    EXPECT_EQ(back->checksum(), s.checksum()) << "economy, decisions and calendar restored";
    EXPECT_EQ(back->state().countries.at("VEN").treasury, s.state().countries.at("VEN").treasury);
    const auto journal = sim::notices(s.state()), restored = sim::notices(back->state());
    ASSERT_EQ(restored.size(), journal.size());
    EXPECT_EQ(restored.back().text, journal.back().text) << "the journal is part of the save";
    s.advance(400);
    back->advance(400);
    EXPECT_EQ(back->checksum(), s.checksum()) << "and the future is the same";
}
