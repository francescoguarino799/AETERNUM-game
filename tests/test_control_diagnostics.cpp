// Why a province is held by someone other than its owner (docs/military.md, "Pace e occupazioni";
// docs/audit/MILITARY_ENVIRONMENT_CONSOLIDATION.md): the classes of the report, and the full cycle
// from the war to the peace, with the states the code really has.

#include <gtest/gtest.h>

#include <memory>

#include "sim/military.hpp"
#include "sim/military_report.hpp"
#include "sim/simulation.hpp"
#include "world/campaign.hpp"

namespace sim = aeternum::sim;
namespace world = aeternum::world;

namespace {

world::Nation nation(const std::string& tag) {
    world::Nation n;
    n.tag = tag;
    n.name = tag;
    return n;
}

// A holds a; B holds b; C owns c. A line of provinces, so a march meets them in order.
struct Three {
    std::unique_ptr<sim::Simulation> s;
    sim::MilitaryRules rules;
    std::shared_ptr<sim::MovementGraph> graph;
    sim::GameState& state() { return s->state(); }
    world::ProvinceState& province(const std::string& id) { return s->state().campaign.provinces.at(id); }
};

Three three_states() {
    Three t;
    aeternum::geo::IssueLog log;
    t.rules = *sim::load_military_rules(std::filesystem::path(AETERNUM_SOURCE_DIR) / "data/rules/military.json", log);
    world::Campaign c;
    c.id = "test";
    c.name = "test";
    for (const char* tag : {"AAA", "BBB", "CCC"}) c.nations.push_back(nation(tag));
    c.nations[0].capital = "a";
    c.nations[1].capital = "b";
    c.nations[2].capital = "c0";
    for (const auto& [id, owner] : std::vector<std::pair<std::string, std::string>>{{"a", "AAA"}, {"b", "BBB"}, {"c", "CCC"}, {"c0", "CCC"}}) {
        world::ProvinceState p;
        p.owner = owner;
        c.provinces.emplace(id, p);
    }
    sim::Setup setup;
    setup.scenario = "test";
    setup.start = sim::Date{1444, 6, 1};
    t.s = std::make_unique<sim::Simulation>(std::move(c), setup);
    t.graph = std::make_shared<sim::MovementGraph>(sim::MovementGraph::from_parts({"a", "b", "c", "c0"}, {{0, 50}, {0.3, 50}, {0.6, 50}, {0.9, 50}}, {{0, 1}, {1, 2}, {2, 3}}));
    sim::install_military(*t.s, t.rules, t.graph);
    return t;
}

void add_relation(Three& t, const char* type, const char* a, const char* b) { t.state().campaign.relations.push_back({type, a, b, "1444-01-01", "test", "", ""}); }

sim::ControlClass classed(Three& t, const std::string& id, bool data = false) { return sim::classify_control(t.state(), id, t.province(id), data); }

}  // namespace

TEST(ControlClasses, EachCaseHasItsClass) {
    Three t = three_states();
    EXPECT_EQ(classed(t, "c"), sim::ControlClass::None);

    // At war with the owner: a legitimate occupation.
    t.province("c").controller = "AAA";
    add_relation(t, "war", "AAA", "CCC");
    EXPECT_EQ(classed(t, "c"), sim::ControlClass::WarWithOwner);
    t.state().campaign.relations.clear();

    // A control of the scenario's data: nobody took it in play.
    EXPECT_EQ(classed(t, "c", true), sim::ControlClass::ScenarioControl);
    // The same, not in the data and with no record of whom from: not explained, and not corrected either.
    EXPECT_EQ(classed(t, "c", false), sim::ControlClass::Unclassified);

    add_relation(t, "civil_war", "AAA", "CCC");
    EXPECT_EQ(classed(t, "c"), sim::ControlClass::CivilWar);
    t.state().campaign.relations.clear();

    // Taken from a third holder (P1.2.1), and that war goes on.
    t.state().taken_from["c"] = "BBB";
    add_relation(t, "war", "AAA", "BBB");
    EXPECT_EQ(classed(t, "c"), sim::ControlClass::ThirdPartyInWar);
    // That war is over and the control stayed: what the peace should have ended.
    t.state().campaign.relations.clear();
    EXPECT_EQ(classed(t, "c"), sim::ControlClass::StaleAfterPeace);

    t.province("c").controller = "XXX";
    EXPECT_EQ(classed(t, "c"), sim::ControlClass::Incoherent);
}

// The full cycle on a third party: war, advance, occupation, peace, and the province goes back.
TEST(ControlClasses, TheCycleOfAThirdPartyEndsWithItsWar) {
    Three t = three_states();
    add_relation(t, "war", "AAA", "BBB");
    // B holds C's province, as a scenario may say: A is at war with the holder, not with the owner.
    t.province("c").controller = "BBB";
    const std::uint64_t army = sim::place_army_for_tests(t.state(), t.rules, "AAA", "c", {"infantry", "infantry"});
    ASSERT_NE(army, 0u);
    t.s->advance(t.rules.occupation_days + 2);
    ASSERT_EQ(t.province("c").controller, "AAA") << "occupied after its days";
    EXPECT_EQ(t.province("c").owner, "CCC") << "ownership never changes";
    ASSERT_EQ(t.state().taken_from.at("c"), "BBB");
    EXPECT_EQ(classed(t, "c"), sim::ControlClass::ThirdPartyInWar);

    ASSERT_TRUE(sim::make_peace(t.state(), "AAA", "BBB", false).ok);
    EXPECT_EQ(t.province("c").controller, "") << "the peace ends what only that war justified";
    EXPECT_EQ(t.state().taken_from.count("c"), 0u);
    EXPECT_EQ(classed(t, "c"), sim::ControlClass::None);
    t.s->advance(5);
    EXPECT_EQ(t.province("c").controller, "");
}

// While a war with the owner goes on, the peace with the holder does not give it back; the second peace does.
TEST(ControlClasses, TwoWarsEndOneAtATime) {
    Three t = three_states();
    add_relation(t, "war", "AAA", "BBB");
    add_relation(t, "war", "AAA", "CCC");
    t.province("c").controller = "AAA";
    t.state().taken_from["c"] = "BBB";
    ASSERT_TRUE(sim::make_peace(t.state(), "AAA", "BBB", false).ok);
    EXPECT_EQ(t.province("c").controller, "AAA");
    EXPECT_EQ(classed(t, "c"), sim::ControlClass::WarWithOwner);
    ASSERT_TRUE(sim::make_peace(t.state(), "AAA", "CCC", false).ok);
    EXPECT_EQ(t.province("c").controller, "");
    EXPECT_EQ(t.state().taken_from.count("c"), 0u);
}

// The report tells them apart: a legitimate third party is no incoherence, a stale control is.
TEST(ControlClasses, TheReportCountsOnlyWhatTheRulesCannotExplain) {
    Three t = three_states();
    add_relation(t, "war", "AAA", "BBB");
    // Before the control: what the report finds at its start it takes for the scenario's data.
    sim::MilitaryReport report(*t.s, t.rules, nullptr, t.graph.get());
    t.province("c").controller = "AAA";
    t.state().taken_from["c"] = "BBB";
    t.s->advance(1);
    report.observe(*t.s);
    // The war ends by hand, as no rule of the game can: the control is left with nothing to justify it.
    t.state().campaign.relations.clear();
    t.s->advance(1);
    report.observe(*t.s);
    report.finish(*t.s);
    EXPECT_EQ(report.total().third_party_control_days, 1) << "the day its war still went on";
    EXPECT_EQ(report.total().incoherent_controller, 1) << "the diagnostic sees the day after, and corrects nothing";
    EXPECT_EQ(t.province("c").controller, "AAA");
}

// A peace elsewhere leaves it alone.
TEST(ControlClasses, APeaceOfOthersChangesNothing) {
    Three t = three_states();
    add_relation(t, "war", "AAA", "BBB");
    add_relation(t, "war", "BBB", "CCC");
    t.province("c").controller = "AAA";
    t.state().taken_from["c"] = "BBB";
    ASSERT_TRUE(sim::make_peace(t.state(), "BBB", "CCC", false).ok);
    EXPECT_EQ(t.province("c").controller, "AAA");
    EXPECT_EQ(classed(t, "c"), sim::ControlClass::ThirdPartyInWar);
}
