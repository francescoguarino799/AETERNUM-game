// ED-3.8: the memory and the strategy of the states (sim/strategy.hpp), and the continuity of the campaign with them.
//
// Tests named "Forced..." set a scene by hand (a fact published, a plan imposed, a revolt started): they check a rule,
// never the autonomy of the world. The organic behaviour is measured in the campaigns of the report
// (docs/reports/ED_3_8_INTEGRATION_REPORT.md, section F).

#include <gtest/gtest.h>

#include <deque>
#include <nlohmann/json.hpp>
#include <set>

#include "save_test_support.hpp"
#include "sim/chronicle.hpp"
#include "sim/diplomacy.hpp"
#include "sim/engine.hpp"
#include "sim/rebellion.hpp"
#include "sim/save.hpp"
#include "sim/strategy.hpp"
#include "sim/treaties.hpp"
#include "sim/war_peace.hpp"
#include "test_support.hpp"
#include "world/campaign.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;
namespace fs = std::filesystem;
using nlohmann::json;

namespace {

const fs::path kRepo = test::source_dir();

struct World {
    sim::EngineRules rules;
    std::optional<world::WorldMap> map;
    std::shared_ptr<sim::MovementGraph> graph;
};
const World* world_or_null() {
    static const std::unique_ptr<World> w = []() -> std::unique_ptr<World> {
        if (!fs::exists(kRepo / "data/geo/build/world.aegeo")) return nullptr;
        auto x = std::make_unique<World>();
        x->rules = sim::load_engine_rules(kRepo);
        std::string error;
        x->map = world::read_world_map(kRepo / "data/geo/build/world.aegeo", error);
        if (!x->map || !x->rules.military || !x->rules.politics || !x->rules.statehood || !x->rules.states || !x->rules.diplomacy || !x->rules.rebellion) return nullptr;
        x->graph = sim::build_engine_graph(*x->map, kRepo, x->rules);
        return x->graph ? std::move(x) : nullptr;
    }();
    return w.get();
}
#define NEED_WORLD()                                                   \
    const World* W = world_or_null();                                  \
    if (!W) GTEST_SKIP() << "world map not imported or rules missing"; \
    const World& w = *W

std::unique_ptr<sim::Simulation> make_game(const World& w, std::uint64_t seed = 1444) {
    geo::IssueLog log;
    auto camp = world::load_campaign(kRepo / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(camp.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    setup.seed = seed;
    auto s = std::make_unique<sim::Simulation>(std::move(*camp), setup);
    sim::install_core_rules(*s);
    sim::schedule_documented_events(*s);
    (void)sim::install_engine_systems(*s, const_cast<World&>(w).rules, &*w.map, w.graph);
    return s;
}

std::unique_ptr<sim::Simulation> reload(const World& w, const sim::Simulation& g, const fs::path& file, std::vector<std::string>* warnings_out = nullptr) {
    std::string error;
    EXPECT_TRUE(sim::write_save(g, {}, file, error)) << error;
    std::vector<std::string> warnings;
    auto b = sim::load_save(file, kRepo, error, warnings);
    EXPECT_TRUE(b.has_value()) << error;
    if (!b) return nullptr;
    if (warnings_out) *warnings_out = warnings;
    auto out = std::make_unique<sim::Simulation>(std::move(*b));
    sim::install_core_rules(*out);
    (void)sim::install_engine_systems(*out, const_cast<World&>(w).rules, &*w.map, w.graph);
    return out;
}

json state_of(const sim::Simulation& g) {
    std::string error;
    auto text = sim::save_text(g, {}, error);
    EXPECT_TRUE(text.has_value()) << error;
    json j = json::parse(*text);
    j.erase("meta");
    return j;
}

std::string difference(const sim::Simulation& a, const sim::Simulation& b) {
    const json patch = json::diff(state_of(a), state_of(b));
    if (a.checksum() == b.checksum() && patch.empty()) return {};
    std::string out = "checksum " + std::string(a.checksum() == b.checksum() ? "equal" : "different") + ", " + std::to_string(patch.size()) + " differences\n";
    for (std::size_t i = 0; i < patch.size() && i < 10; ++i) out += "  " + patch[i].dump().substr(0, 300) + "\n";
    return out;
}

sim::RebellionContext context(const World& w) {
    return {&*w.rules.rebellion, &*w.rules.military, w.graph.get(), w.rules.economy ? &*w.rules.economy : nullptr, &*w.rules.politics,
            w.rules.dynasty.get(), w.rules.statehood.get(), w.rules.states ? &*w.rules.states : nullptr};
}

// `n` connected provinces of `tag`, its capital left out.
std::vector<std::string> cluster(const World& w, const sim::GameState& s, const std::string& tag, std::size_t n) {
    const std::string capital = s.campaign.nation(tag)->capital;
    for (const auto& [start, p] : s.campaign.provinces) {
        if (p.owner != tag || start == capital || w.graph->index(start) < 0) continue;
        std::vector<std::string> out;
        std::set<std::string> seen{start};
        std::deque<std::string> q{start};
        while (!q.empty() && out.size() < n) {
            const std::string id = q.front();
            q.pop_front();
            out.push_back(id);
            for (const int v : w.graph->neighbours(w.graph->index(id))) {
                const std::string x = w.graph->id(v);
                const world::ProvinceState* ps = s.campaign.state(x);
                if (!seen.count(x) && ps && ps->owner == tag && x != capital) {
                    seen.insert(x);
                    q.push_back(x);
                }
            }
        }
        if (out.size() == n) return out;
    }
    return {};
}

// A war between two states published in the chronicle as if it had ended today (a forced fact).
void forced_war_ended(sim::GameState& s, const std::string& a, const std::string& b, int importance, std::uint64_t id) {
    sim::ChronicleEvent e;
    e.day = s.today;
    e.category = "war";
    e.kind = "war_ended";
    e.subject = a;
    e.others = {b};
    e.importance = importance;
    e.source = "test";
    e.source_id = id;
    e.provenance = "developer";
    ASSERT_NE(sim::publish(s, e), 0u);
}

// Every remembered pair, weighed today: what must not change when the memory is read again or the game loaded.
std::vector<std::string> memory_print(const sim::GameState& s) {
    std::vector<std::string> out;
    std::set<std::string> tags;
    for (const auto& [tag, c] : s.countries) tags.insert(tag);
    for (const std::string& t : tags)
        for (const std::string& o : sim::remembered_states(s, t)) {
            const sim::MemorySummary m = sim::remember_of(s, t, o);
            out.push_back(t + ">" + o + ":" + std::to_string(m.wars) + "," + std::to_string(m.wars_together) + "," + std::to_string(m.provinces_lost) + "," +
                          std::to_string(m.provinces_gained) + "," + std::to_string(m.violations) + "," + std::to_string(m.grievance) + "," + std::to_string(m.gratitude) + "," +
                          std::to_string(m.opinion) + "," + (m.rival ? "r" : "-"));
        }
    return out;
}

void set_turn(sim::GameState& s, const std::string& tag, int every) {
    // The month on which `tag` reviews its plan (sim::diplomacy_turn), so that review_plans looks at it now.
    while ((static_cast<int>(s.months_run % static_cast<std::uint64_t>(every)) + sim::diplomacy_turn(tag, every)) % every != 0) ++s.months_run;
}

}  // namespace

// --- memory -----------------------------------------------------------------------------------------------------------

// The memory is derived from the chronicle alone: read again from nothing, or after loading, it is the same.
TEST(Strategy38, TheMemoryIsAPureFunctionOfTheChronicle) {
    NEED_WORLD();
    const auto dir = test::temp_dir("strategy_memory");
    fs::remove_all(dir);
    fs::create_directories(dir);
    auto a = make_game(w, 7);
    a->advance(730);
    const auto before = memory_print(a->state());
    EXPECT_FALSE(before.empty()) << "two years of a campaign leave some memory";
    a->state().strategic_memory = sim::StrategicMemory{};
    EXPECT_EQ(memory_print(a->state()), before);
    auto b = reload(w, *a, dir / "b.json");
    ASSERT_TRUE(b);
    EXPECT_EQ(memory_print(b->state()), before);
    fs::remove_all(dir);
}

TEST(Strategy38, ForcedAWarIsRememberedAndFadesWithoutVanishing) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    ASSERT_EQ(sim::remember_of(s, "CAS", "POR").wars, 0);
    forced_war_ended(s, "CAS", "POR", sim::kNormal, 1);
    const sim::MemorySummary now = sim::remember_of(s, "CAS", "POR");
    EXPECT_EQ(now.wars, 1);
    EXPECT_EQ(sim::remember_of(s, "POR", "CAS").wars, 1) << "both remember it";
    EXPECT_GT(now.grievance, 0);
    EXPECT_LT(now.opinion, 0);
    bool part = false;
    for (const sim::OpinionPart& p : sim::opinion(s, *w.rules.diplomacy, w.graph.get(), "CAS", "POR").parts) part = part || p.label == "memoria storica";
    EXPECT_TRUE(part) << "the memory is a part of the opinion, shown with its name";
    EXPECT_EQ(sim::remember_of(s, "CAS", "FRA").wars, 0) << "a state remembers only what it took part in";
    const int today = s.today;
    s.today = today + 100 * 365;
    const sim::MemorySummary later = sim::remember_of(s, "CAS", "POR");
    EXPECT_LT(later.grievance, now.grievance) << "a century later it weighs less";
    EXPECT_GT(later.grievance, 0) << "but it is not forgotten";
    EXPECT_EQ(later.wars, 1);
    s.today = today;
    forced_war_ended(s, "CAS", "POR", sim::kMajor, 2);
    s.today = today + 400 * 365;
    const sim::MemorySummary far = sim::remember_of(s, "CAS", "POR");
    EXPECT_EQ(far.wars, 2);
    EXPECT_GT(far.grievance, 0) << "a major war keeps its floor";
    s.today = today;
}

// --- goals ------------------------------------------------------------------------------------------------------------

TEST(Strategy38, ForcedAStateWhoseHouseBurnsConsolidates) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    s.countries.at("CAS").stability = -3000;
    sim::CivilWar& cw = s.civil_wars[999];
    cw.id = 999;
    cw.state = "CAS";
    cw.cause = "test";
    cw.status = "active";
    cw.started = s.today;
    const auto options = sim::weigh_goals(s, *w.graph, "CAS");
    ASSERT_FALSE(options.empty());
    EXPECT_EQ(options.front().goal, "consolidate");
    EXPECT_EQ(options.front().reason, "civil_war");
    EXPECT_FALSE(options.front().factors.empty());
}

TEST(Strategy38, ForcedAThreatenedSmallStateThinksOfSurvivalNotOfConquest) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::string great = "OTT";
    std::string small;
    for (const std::string& n : sim::neighbours_of(s, *w.graph, great))
        if (sim::provinces_held(s, n) <= 2 && n != s.player && !sim::allied(s, n, great)) {
            small = n;
            break;
        }
    ASSERT_FALSE(small.empty()) << "a small neighbour of the Ottomans";
    s.opinion_events[great + ">" + small] = -150;  // the great power dislikes it (forced)
    // It claims a province of the great power: a small state does not plan to take it back.
    for (auto& [id, p] : s.campaign.provinces)
        if (p.owner == great) {
            p.claims.push_back(small);
            break;
        }
    const auto options = sim::weigh_goals(s, *w.graph, small);
    ASSERT_FALSE(options.empty());
    EXPECT_EQ(options.front().goal, "survive");
    EXPECT_EQ(options.front().target, great);
    for (const sim::GoalOption& o : options) EXPECT_FALSE(o.goal == "recover" && o.target == great) << "no recovery against a far stronger state";
}

TEST(Strategy38, ForcedAClaimOnAWeakerNeighbourIsAGoalOfRecovery) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    s.countries.at("CAS").stability = 0;
    const std::string x = "POR";
    ASSERT_TRUE(sim::borders(s, *w.graph, "CAS", x));
    // The neighbour and its allies without armies (forced), two of its provinces claimed by Castile.
    std::set<std::string> drop{x};
    for (const std::string& a : sim::allies_of(s, x)) drop.insert(a);
    drop.erase("CAS");
    for (auto it = s.armies.begin(); it != s.armies.end();) it = drop.count(it->second.owner) ? s.armies.erase(it) : std::next(it);
    int claimed = 0;
    for (auto& [id, p] : s.campaign.provinces)
        if (p.owner == x && claimed < 2) {
            p.claims.push_back("CAS");
            ++claimed;
        }
    const auto options = sim::weigh_goals(s, *w.graph, "CAS");
    const auto it = std::find_if(options.begin(), options.end(), [&](const sim::GoalOption& o) { return o.goal == "recover"; });
    ASSERT_NE(it, options.end());
    EXPECT_EQ(it->target, x);
    EXPECT_GE(it->score, 420);
}

// A plan holds against small changes, gives way at once to an emergency, and after its minimum time to a clearly better goal.
TEST(Strategy38, ForcedAPlanHoldsAndChangesOnlyForAClearReason) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::StrategyRules& r = *w.rules.strategy;
    set_turn(s, "CAS", r.review_months);
    s.strategies["CAS"] = {"expand", "", s.today, s.today - 1, 350, "weaker_neighbours", {}, 0};
    s.countries.at("CAS").stability = -3000;  // consolidation 500: no emergency
    sim::review_plans(s, *w.graph);
    EXPECT_EQ(s.strategies.at("CAS").goal, "expand") << "held: not an emergency";
    sim::CivilWar& cw = s.civil_wars[999];
    cw.id = 999;
    cw.state = "CAS";
    cw.cause = "test";
    cw.status = "active";
    cw.started = s.today;
    sim::review_plans(s, *w.graph);
    EXPECT_EQ(s.strategies.at("CAS").goal, "consolidate") << "a civil war is an emergency";
    EXPECT_EQ(s.strategies.at("CAS").changes, 1);
    s.civil_wars.erase(999);
    s.countries.at("CAS").stability = 0;
    sim::review_plans(s, *w.graph);
    EXPECT_EQ(s.strategies.at("CAS").goal, "consolidate") << "within its minimum time it holds";
    s.today += (r.min_hold_months + 1) * 31;
    sim::review_plans(s, *w.graph);
    EXPECT_NE(s.strategies.at("CAS").goal, "consolidate") << "its reason gone and its time over, it gives way";
    EXPECT_EQ(s.strategies.at("CAS").changes, 2);
}

// --- effects on the decisions that exist --------------------------------------------------------------------------------

// Imposed on every state, consolidation stops the wars of choice of the AI for as long as it holds.
TEST(Strategy38, ForcedStatesThatMustConsolidateBeginNoWarOfChoice) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    for (const auto& [tag, c] : s.countries)
        if (tag != s.player) s.strategies[tag] = {"consolidate", "", s.today, s.today, 900, "test", {}, 0};
    g->advance(270);
    EXPECT_EQ(s.ai_diagnostics["war_gate:declared"], 0);
    EXPECT_GT(s.ai_diagnostics["war_gate:goal_consolidate"], 0);
}

TEST(Strategy38, ForcedARememberedEnemyLooksWeakerAsATarget) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    s.strategies["CAS"] = {"expand", "", s.today, s.today, 350, "test", {}, 0};
    EXPECT_EQ(sim::grievance_discount(s, "CAS", "POR"), 0);
    forced_war_ended(s, "CAS", "POR", sim::kImportant, 1);
    EXPECT_GT(sim::grievance_discount(s, "CAS", "POR"), 0);
    EXPECT_LE(sim::grievance_discount(s, "CAS", "POR"), w.rules.strategy->grievance_target_permille);
    EXPECT_EQ(sim::grievance_discount(s, "CAS", "FRA"), 0);
}

TEST(Strategy38, ForcedAStateThatMustConsolidateBearsAHarderPeace) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    ASSERT_TRUE(sim::declare_war_on(s, *w.rules.diplomacy, *w.rules.military, "CAS", "POR").ok);
    // A war going badly for Portugal (forced): its capital taken, its treasury empty, so that it would bear something.
    s.countries.at("POR").treasury = -1'000'000;
    s.campaign.provinces.at(s.campaign.nation("POR")->capital).controller = "CAS";
    s.strategies.erase("POR");
    const int plain = sim::peace_tolerance(s, *w.rules.military, *w.rules.diplomacy, "POR", "CAS");
    s.strategies["POR"] = {"consolidate", "", s.today, s.today, 900, "test", {}, 0};
    ASSERT_GT(plain, 0);
    EXPECT_EQ(sim::peace_tolerance(s, *w.rules.military, *w.rules.diplomacy, "POR", "CAS"), plain + w.rules.strategy->peace_tolerance_consolidate);
    s.strategies["POR"].goal = "expand";
    EXPECT_EQ(sim::peace_tolerance(s, *w.rules.military, *w.rules.diplomacy, "POR", "CAS"), plain);
}

TEST(Strategy38, ForcedAGovernmentFightingForSurvivalTalksToRebelsSooner) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    s.strategies["CAS"] = {"secure", "", s.today, s.today, 250, "test", {}, 0};
    EXPECT_EQ(sim::goal_negotiate_ratio(s, "CAS", 800), 800);
    s.strategies["CAS"].goal = "survive";
    EXPECT_EQ(sim::goal_negotiate_ratio(s, "CAS", 800), w.rules.strategy->survive_negotiate_ratio);
    EXPECT_EQ(sim::goal_negotiate_ratio(s, "CAS", 500), 500) << "never later than the rule of the rebellion";
}

// An ally that has become the threat of its goal is left, through the treaty AI and its usual conditions.
TEST(Strategy38, ForcedAnAllyThatBecameTheThreatIsLeft) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    g->advance(730);  // the alliances the AI made in two years
    std::string a, b;
    for (sim::Treaty& t : s.treaties) {
        if (t.type != "alliance" || t.a == s.player || t.b == s.player) continue;
        if (!sim::enemies_of(s, t.a).empty() || !sim::enemies_of(s, t.b).empty()) continue;
        a = t.a;
        b = t.b;
        t.since = s.today - (w.rules.diplomacy->treaties.ai_alliance_min_years + 1) * 366;  // old enough (forced)
        break;
    }
    ASSERT_FALSE(a.empty()) << "an alliance between two states at peace";
    s.strategies[a] = {"survive", b, s.today, s.today, 800, "test", {}, 0};
    for (int m = 0; m < 7 && sim::allied(s, a, b); ++m) g->advance(31);
    EXPECT_FALSE(sim::allied(s, a, b));
    EXPECT_GE(s.ai_diagnostics["treaty_ai:alliance_broken_by_goal"], 1);
}

// --- continuity -------------------------------------------------------------------------------------------------------

TEST(Continuity38, TwoRunsOfTheSameSeedAreTheSameWorldWithTheSamePlans) {
    NEED_WORLD();
    auto a = make_game(w, 2026);
    auto b = make_game(w, 2026);
    a->advance(365);
    b->advance(365);
    EXPECT_FALSE(a->state().strategies.empty());
    EXPECT_EQ(difference(*a, *b), "");
}

// After loading: the same plans, the same opinions (memory and trust included) of every remembered pair, and a year later
// the same game.
TEST(Continuity38, PlansAndRelationsComeBackWholeAfterLoading) {
    NEED_WORLD();
    const auto dir = test::temp_dir("strategy_continuity");
    fs::remove_all(dir);
    fs::create_directories(dir);
    auto a = make_game(w, 1444);
    a->advance(500);
    auto b = reload(w, *a, dir / "b.json");
    ASSERT_TRUE(b);
    ASSERT_EQ(a->state().strategies.size(), b->state().strategies.size());
    for (const auto& [tag, p] : a->state().strategies) {
        const sim::StrategicPlan& q = b->state().strategies.at(tag);
        EXPECT_EQ(q.goal, p.goal) << tag;
        EXPECT_EQ(q.target, p.target) << tag;
        EXPECT_EQ(q.since, p.since) << tag;
        EXPECT_EQ(q.checked, p.checked) << tag;
        EXPECT_EQ(q.factors, p.factors) << tag;
    }
    EXPECT_EQ(memory_print(a->state()), memory_print(b->state()));
    int pairs = 0;
    for (const auto& [tag, c] : a->state().countries)
        for (const std::string& o : sim::remembered_states(a->state(), tag)) {
            EXPECT_EQ(sim::opinion(a->state(), *w.rules.diplomacy, w.graph.get(), tag, o).total, sim::opinion(b->state(), *w.rules.diplomacy, w.graph.get(), tag, o).total) << tag << ">" << o;
            EXPECT_EQ(sim::trust(a->state(), tag, o), sim::trust(b->state(), tag, o));
            ++pairs;
        }
    EXPECT_GT(pairs, 0);
    a->advance(365);
    b->advance(365);
    EXPECT_EQ(difference(*a, *b), "");
    fs::remove_all(dir);
}

// A revolt in arms (started by hand, then left to the systems): saved and loaded while it is going on, the game goes on
// the same as the one never saved.
TEST(Continuity38, ForcedASaveDuringARevoltInArmsGoesOnTheSame) {
    NEED_WORLD();
    const auto dir = test::temp_dir("strategy_revolt");
    fs::remove_all(dir);
    fs::create_directories(dir);
    auto a = make_game(w, 1444);
    a->advance(40);
    sim::GameState& s = a->state();
    const sim::RebellionContext c = context(w);
    const auto ps = cluster(w, s, "CAS", 3);
    ASSERT_EQ(ps.size(), 3u);
    for (const std::string& p : ps) s.discontent[p].value = 700;
    const std::uint64_t id = sim::found_movement(s, c, "CAS", "popular", ps, {"taxes"});
    s.movements.at(id).organization = 700;
    s.movements.at(id).stage = "movement";
    ASSERT_TRUE(sim::start_insurrection(s, c, id).ok);
    a->advance(20);
    ASSERT_TRUE(a->state().movements.at(id).armed()) << "the revolt is in arms on the day of the save";
    auto b = reload(w, *a, dir / "b.json");
    ASSERT_TRUE(b);
    EXPECT_EQ(difference(*a, *b), "");
    for (int d = 0; d < 180; ++d) {
        a->advance(1);
        b->advance(1);
        ASSERT_EQ(a->checksum(), b->checksum()) << "day " << d + 1 << " after loading";
    }
    EXPECT_EQ(difference(*a, *b), "");
    fs::remove_all(dir);
}

// The same with a movement of independence in arms: the process of independence goes on the same after loading.
TEST(Continuity38, ForcedASaveDuringAWarOfIndependenceGoesOnTheSame) {
    NEED_WORLD();
    const auto dir = test::temp_dir("strategy_independence");
    fs::remove_all(dir);
    fs::create_directories(dir);
    auto a = make_game(w, 7);
    a->advance(40);
    sim::GameState& s = a->state();
    const sim::RebellionContext c = context(w);
    const auto ps = cluster(w, s, "CAS", 3);
    ASSERT_EQ(ps.size(), 3u);
    for (const std::string& p : ps) s.discontent[p].value = 800;
    const std::uint64_t id = sim::found_movement(s, c, "CAS", "independence", ps, {"taxes"});
    s.movements.at(id).organization = 800;
    s.movements.at(id).support = 800;
    s.movements.at(id).stage = "movement";
    ASSERT_TRUE(sim::start_insurrection(s, c, id).ok);
    a->advance(30);
    ASSERT_TRUE(a->state().movements.at(id).armed()) << "the war of independence is going on on the day of the save";
    auto b = reload(w, *a, dir / "b.json");
    ASSERT_TRUE(b);
    for (int d = 0; d < 240; ++d) {
        a->advance(1);
        b->advance(1);
        ASSERT_EQ(a->checksum(), b->checksum()) << "day " << d + 1 << " after loading";
    }
    EXPECT_EQ(difference(*a, *b), "");
    fs::remove_all(dir);
}

// Found by the 50-year campaign of seed 4096: a peace whose term fell on the day of the save (31 December) made the save
// unloadable, because the check called "expired" a treaty that diplomacy ends only on the next first of the month.
TEST(Continuity38, ForcedATreatyPastItsTermBeforeTheFirstOfTheMonthSavesAndLoads) {
    NEED_WORLD();
    const auto dir = test::temp_dir("strategy_treaty_term");
    fs::remove_all(dir);
    fs::create_directories(dir);
    auto a = make_game(w, 1444);
    a->advance(29);  // 30 January 1444
    const std::uint64_t id = sim::make_truce(a->state(), "CAS", "POR", a->state().today + 1, {}, "test");
    a->advance(1);  // 31 January: the term, still in force until the first of February
    std::vector<std::string> lines;
    sim::check_diplomacy(a->state(), lines);
    for (const std::string& l : lines) EXPECT_EQ(l.find("scaduto"), std::string::npos) << l;
    auto b = reload(w, *a, dir / "b.json");
    ASSERT_TRUE(b) << "a treaty at its term does not make the save unloadable";
    a->advance(1);
    b->advance(1);
    EXPECT_TRUE(std::none_of(a->state().treaties.begin(), a->state().treaties.end(), [&](const sim::Treaty& t) { return t.id == id; })) << "ended on the first of the month";
    EXPECT_EQ(difference(*a, *b), "");
    fs::remove_all(dir);
}

// A save of format 35 (no plans) loads; its plans are chosen at the next review, and nothing else changes.
TEST(Continuity38, AFormat35SaveLoadsAndItsPlansAreChosenAgain) {
    NEED_WORLD();
    const auto dir = test::temp_dir("strategy_format35");
    fs::remove_all(dir);
    fs::create_directories(dir);
    auto a = make_game(w, 1444);
    a->advance(100);
    std::string error;
    ASSERT_TRUE(sim::write_save(*a, {}, dir / "a.json", error)) << error;
    json save;
    std::ifstream(dir / "a.json") >> save;
    ASSERT_TRUE(save["state"].contains("strategies"));
    save["state"].erase("strategies");
    save["meta"]["format"] = 35;
    test::reseal_save(save);
    std::ofstream(dir / "old.json") << save.dump(1);
    std::vector<std::string> warnings;
    sim::SaveMeta meta;
    auto old = sim::load_save(dir / "old.json", kRepo, error, warnings, &meta);
    ASSERT_TRUE(old.has_value()) << error;
    EXPECT_EQ(meta.migrated_from, 35);
    EXPECT_TRUE(old->state().strategies.empty());
    for (const std::string& x : warnings) EXPECT_EQ(x.find("percorsi"), std::string::npos) << "format 35 saves routes: " << x;
    sim::install_core_rules(*old);
    (void)sim::install_engine_systems(*old, const_cast<World&>(w).rules, &*w.map, w.graph);
    old->advance(31);
    EXPECT_FALSE(old->state().strategies.empty());
    fs::remove_all(dir);
}
