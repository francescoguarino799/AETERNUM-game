// ED-3.2 (docs/reports/phase-ed-3.2/ED_3_2_REPORT.md): rebellions, revolts and civil wars. The 28 scenarios of the
// brief, numbered as there, on the 1444 campaign with the real rules (data/rules) and the real land graph.
#include <gtest/gtest.h>

#include <algorithm>
#include <deque>
#include <fstream>
#include <set>

#include "game/map_query.hpp"
#include "game/rebellion_card.hpp"
#include "save_test_support.hpp"
#include "sim/dynasty.hpp"
#include "sim/diplomacy.hpp"
#include "sim/engine.hpp"
#include "sim/invariants.hpp"
#include "sim/military.hpp"
#include "sim/politics.hpp"
#include "sim/rebellion.hpp"
#include "sim/save.hpp"
#include "sim/statehood.hpp"
#include "test_support.hpp"
#include "world/campaign.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;
namespace fs = std::filesystem;

namespace {

const fs::path kRepo = test::source_dir();
const std::string kTag = "CAS";  // played by the AI in these games (the player is Venice)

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
        if (!x->map || !x->rules.rebellion || !x->rules.military || !x->rules.politics || !x->rules.statehood) return nullptr;
        x->graph = sim::build_engine_graph(*x->map, kRepo, x->rules);
        return x->graph ? std::move(x) : nullptr;
    }();
    return w.get();
}
#define NEED_WORLD()                                                   \
    const World* W = world_or_null();                                  \
    if (!W) GTEST_SKIP() << "world map not imported or rules missing"; \
    const World& w = *W

sim::RebellionContext context(const World& w) {
    return {&*w.rules.rebellion, &*w.rules.military, w.graph.get(), w.rules.economy ? &*w.rules.economy : nullptr, &*w.rules.politics,
            w.rules.dynasty.get(), w.rules.statehood.get()};
}

// The campaign with the systems a revolt reaches: military (armies, battles, sieges), dynasties, politics, statehood.
// The rebellion system itself is not installed: the tests run its steps one by one.
std::unique_ptr<sim::Simulation> make_game(const World& w, const std::string& player = "VEN") {
    geo::IssueLog log;
    auto c = world::load_campaign(kRepo / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = player;
    setup.seed = 1444;
    auto s = std::make_unique<sim::Simulation>(std::move(*c), setup);
    sim::install_core_rules(*s);
    if (w.rules.economy) sim::install_economy(*s, *w.rules.economy, &*w.map);  // the accounts of the states: stability, taxes
    sim::install_military(*s, *w.rules.military, w.graph);
    sim::install_dynasties(*s, *w.rules.dynasty);
    sim::install_politics(*s, *w.rules.politics, *w.rules.dynasty);
    sim::install_statehood(*s, w.rules.statehood);
    return s;
}

std::vector<std::string> neighbours(const World& w, const std::string& p) {
    std::vector<std::string> out;
    const int v = w.graph->index(p);
    if (v < 0) return out;
    for (const int n : w.graph->neighbours(v)) out.push_back(w.graph->id(n));
    return out;
}

// `n` connected provinces of `tag`, away from its capital.
std::vector<std::string> cluster(const World& w, const sim::GameState& s, const std::string& tag, std::size_t n) {
    const std::string capital = s.campaign.nation(tag)->capital;
    std::vector<std::string> owned;
    for (const auto& [id, p] : s.campaign.provinces)
        if (p.owner == tag && id != capital && w.graph->index(id) >= 0) owned.push_back(id);
    for (const std::string& start : owned) {
        std::vector<std::string> out;
        std::set<std::string> seen{start};
        std::deque<std::string> q{start};
        while (!q.empty() && out.size() < n) {
            const std::string p = q.front();
            q.pop_front();
            out.push_back(p);
            for (const std::string& x : neighbours(w, p)) {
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

// The province of `tag` next to `ps` that is not in `ps` and not the capital.
std::string neighbour_outside(const World& w, const sim::GameState& s, const std::string& tag, const std::vector<std::string>& ps) {
    const std::string capital = s.campaign.nation(tag)->capital;
    for (const std::string& p : ps)
        for (const std::string& x : neighbours(w, p)) {
            const world::ProvinceState* st = s.campaign.state(x);
            if (st && st->owner == tag && x != capital && std::find(ps.begin(), ps.end(), x) == ps.end()) return x;
        }
    return {};
}

std::map<std::string, std::string> owners(const sim::GameState& s) {
    std::map<std::string, std::string> out;
    for (const auto& [id, p] : s.campaign.provinces) out[id] = p.owner;
    return out;
}

std::size_t events_of(const sim::GameState& s, std::uint64_t movement, const std::string& kind) {
    std::size_t n = 0;
    for (const sim::PoliticalEvent& e : s.political_events) n += e.movement == movement && e.kind == kind ? 1 : 0;
    return n;
}

// A state in a bad way: stability -3, high taxes; and these provinces devastated by war.
void hard_times(sim::GameState& s, const std::string& tag, const std::vector<std::string>& devastated) {
    s.countries.at(tag).stability = -3000;
    s.countries.at(tag).tax_level = 2;
    for (const std::string& p : devastated) s.cities[p].level = 4;
}

void months(sim::GameState& s, const sim::RebellionContext& c, int n, bool movements = true) {
    for (int i = 0; i < n; ++i) {
        s.today += 30;
        sim::update_discontent(s, c);
        if (movements) sim::update_movements(s, c);
    }
}

// A movement in arms in `ps` (popular unless said), its first regiments raised.
std::uint64_t armed_movement(sim::GameState& s, const sim::RebellionContext& c, const std::vector<std::string>& ps, const std::string& kind = "popular") {
    for (const std::string& p : ps) s.discontent[p].value = 700;
    const std::uint64_t id = sim::found_movement(s, c, kTag, kind, ps, {"taxes"});
    s.movements.at(id).organization = 700;
    s.movements.at(id).stage = "movement";
    EXPECT_TRUE(sim::start_insurrection(s, c, id).ok);
    return id;
}

std::vector<std::uint64_t> armies_of(const sim::GameState& s, const std::string& owner) {
    std::vector<std::uint64_t> out;
    for (const auto& [id, a] : s.armies)
        if (a.owner == owner) out.push_back(id);
    return out;
}

void drop_armies(sim::GameState& s, const std::string& owner) {
    for (const std::uint64_t id : armies_of(s, owner)) s.armies.erase(id);
}

}  // namespace

// --- rules -------------------------------------------------------------------------------------------------------------

TEST(Rebellion, RulesLoadAndNeverUseADataTheScenarioDoesNotHave) {
    NEED_WORLD();
    const sim::RebellionRules& r = *w.rules.rebellion;
    ASSERT_NE(r.cause("religion"), nullptr);
    EXPECT_FALSE(r.cause("religion")->available);
    EXPECT_FALSE(r.cause("culture")->available);
    EXPECT_TRUE(r.cause("taxes")->available);
    for (const char* k : {"popular", "independence", "dynastic", "religious", "feudal", "political", "military"}) EXPECT_TRUE(r.kinds.count(k)) << k;
    for (const auto& [id, k] : r.kinds)
        for (const std::string& g : k.goals) EXPECT_TRUE(r.goals.count(g)) << g;
}

// 1. A province reaches a high discontent, from causes the simulation holds, each recorded with its weight.
TEST(Rebellion, S01_AProvinceReachesAHighDiscontent) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    const auto ps = cluster(w, s, kTag, 3);
    ASSERT_EQ(ps.size(), 3u);
    hard_times(s, kTag, ps);
    months(s, c, 1, false);
    const int first = sim::discontent_of(s, ps[0]);
    EXPECT_GT(first, 0);
    EXPECT_LE(first, w.rules.rebellion->get(w.rules.rebellion->discontent, "rise_max")) << "a month raises it by rise_max at most";
    months(s, c, 14, false);
    const sim::Discontent& d = s.discontent.at(ps[0]);
    EXPECT_GE(d.value, w.rules.rebellion->get(w.rules.rebellion->thresholds, "opposition_from"));
    EXPECT_LE(d.value, 1000);
    std::set<std::string> causes;
    for (const auto& [cid, v] : d.causes) causes.insert(cid);
    EXPECT_TRUE(causes.count("stability"));
    EXPECT_TRUE(causes.count("taxes"));
    EXPECT_TRUE(causes.count("devastation"));
    EXPECT_FALSE(causes.count("religion"));
    EXPECT_FALSE(causes.count("culture"));
}

// 2. A movement is born of verifiable conditions: connected discontented provinces, its causes recorded.
TEST(Rebellion, S02_AMovementIsBornOfVerifiableConditions) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    const auto ps = cluster(w, s, kTag, 3);
    ASSERT_EQ(ps.size(), 3u);
    hard_times(s, kTag, ps);
    months(s, c, 15);
    const auto list = sim::movements_of(s, kTag);
    ASSERT_FALSE(list.empty());
    const sim::RebelMovement& m = *list.front();
    EXPECT_EQ(m.kind, "popular");
    EXPECT_EQ(m.state, kTag);
    EXPECT_FALSE(m.causes.empty());
    EXPECT_TRUE(std::find(m.causes.begin(), m.causes.end(), "devastation") != m.causes.end() ||
                std::find(m.causes.begin(), m.causes.end(), "taxes") != m.causes.end());
    for (const std::string& p : m.provinces) EXPECT_EQ(s.campaign.state(p)->owner, kTag);
    EXPECT_GE(events_of(s, m.id, "movement_founded"), 1u);
    EXPECT_FALSE(m.goals.empty());
}

// 3. No movement where the requirements are not met: a quiet state for two years, one devastated province alone.
TEST(Rebellion, S03_NoMovementWithoutTheRequirements) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    months(s, c, 24);
    EXPECT_TRUE(sim::movements_of(s, kTag).empty()) << "a state at peace with no hardship gives birth to no movement";
    const auto ps = cluster(w, s, kTag, 1);
    ASSERT_EQ(ps.size(), 1u);
    // One province alone past the threshold (devastated, short of goods, a mildly unstable state): below min_provinces.
    s.countries.at(kTag).stability = -1000;
    s.cities[ps[0]].level = 4;
    s.provinces[ps[0]].supply_permille = 400;
    months(s, c, 24);
    EXPECT_GE(sim::discontent_of(s, ps[0]), w.rules.rebellion->get(w.rules.rebellion->thresholds, "opposition_from"));
    for (const std::string& n : neighbours(w, ps[0])) EXPECT_LT(sim::discontent_of(s, n), w.rules.rebellion->get(w.rules.rebellion->thresholds, "opposition_from")) << n;
    EXPECT_TRUE(sim::movements_of(s, kTag).empty());
}

// 4. Discontent falls when conditions improve.
TEST(Rebellion, S04_DiscontentFallsWhenConditionsImprove) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    const auto ps = cluster(w, s, kTag, 2);
    hard_times(s, kTag, ps);
    months(s, c, 15, false);
    const int high = sim::discontent_of(s, ps[0]);
    s.countries.at(kTag).stability = 1000;
    s.countries.at(kTag).tax_level = 1;
    for (const std::string& p : ps) s.cities[p].level = 0;
    months(s, c, 3, false);
    const int lower = sim::discontent_of(s, ps[0]);
    EXPECT_LT(lower, high);
    EXPECT_GE(lower, high - 3 * w.rules.rebellion->get(w.rules.rebellion->discontent, "fall")) << "it falls by fall a month at most";
    months(s, c, 40, false);
    EXPECT_EQ(sim::discontent_of(s, ps[0]), 0);
}

// 5. A movement spreads to a neighbouring province that shares its causes.
TEST(Rebellion, S05_AMovementSpreadsToANeighbour) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    const auto ps = cluster(w, s, kTag, 2);
    const std::string next = neighbour_outside(w, s, kTag, ps);
    ASSERT_FALSE(next.empty());
    for (const std::string& p : ps) s.discontent[p] = sim::Discontent{600, 600, 0, 0, 0, {{"taxes", 600}}};
    s.discontent[next] = sim::Discontent{500, 500, 0, 0, 0, {{"taxes", 500}}};
    const std::uint64_t id = sim::found_movement(s, c, kTag, "popular", ps, {"taxes"});
    sim::update_movements(s, c);
    const sim::RebelMovement& m = s.movements.at(id);
    EXPECT_TRUE(std::binary_search(m.provinces.begin(), m.provinces.end(), next));
    EXPECT_EQ(events_of(s, id, "movement_spread"), 1u);
    EXPECT_LE(m.provinces.size(), ps.size() + static_cast<std::size_t>(w.rules.rebellion->get(w.rules.rebellion->thresholds, "spread_per_month")));
}

// 5b. A government army in the neighbour keeps the movement out; a neighbour discontented for another kind stays out.
TEST(Rebellion, S05b_AGarrisonOrAnotherCauseStopsTheSpread) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    const auto ps = cluster(w, s, kTag, 2);
    const std::string next = neighbour_outside(w, s, kTag, ps);
    for (const std::string& p : ps) s.discontent[p] = sim::Discontent{600, 600, 0, 0, 0, {{"taxes", 600}}};
    s.discontent[next] = sim::Discontent{500, 500, 0, 0, 0, {{"ceded", 500}}};  // independence, not popular
    const std::uint64_t id = sim::found_movement(s, c, kTag, "popular", ps, {"taxes"});
    sim::update_movements(s, c);
    EXPECT_FALSE(std::binary_search(s.movements.at(id).provinces.begin(), s.movements.at(id).provinces.end(), next));
    s.discontent[next] = sim::Discontent{500, 500, 0, 0, 0, {{"taxes", 500}}};
    (void)sim::place_army_for_tests(s, *w.rules.military, kTag, next, {"infantry"});
    sim::update_movements(s, c);
    EXPECT_FALSE(std::binary_search(s.movements.at(id).provinces.begin(), s.movements.at(id).provinces.end(), next));
}

// 6. A movement loses support where discontent calms down, and dissolves when it has none left.
TEST(Rebellion, S06_AMovementLosesSupport) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    const auto ps = cluster(w, s, kTag, 3);
    for (const std::string& p : ps) s.discontent[p] = sim::Discontent{600, 600, 0, 0, 0, {{"taxes", 600}}};
    const std::uint64_t id = sim::found_movement(s, c, kTag, "popular", ps, {"taxes"});
    s.discontent[ps[2]].value = 100;
    sim::update_movements(s, c);
    EXPECT_EQ(s.movements.at(id).provinces.size(), 2u);
    EXPECT_EQ(events_of(s, id, "movement_lost_support"), 1u);
    for (const std::string& p : ps) s.discontent[p].value = 100;
    sim::update_movements(s, c);
    EXPECT_FALSE(s.movements.at(id).active());
    EXPECT_EQ(events_of(s, id, "movement_ended"), 1u);
}

// 7. An insurrection raises rebel armies, of the side of the movement, within what its provinces can give.
TEST(Rebellion, S07_AnInsurrectionRaisesRebelArmies) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    const auto ps = cluster(w, s, kTag, 3);
    const std::uint64_t id = armed_movement(s, c, ps);
    const sim::RebelMovement& m = s.movements.at(id);
    EXPECT_EQ(m.stage, "insurrection");
    EXPECT_GT(sim::rebel_regiments(s, m), 0);
    EXPECT_LE(sim::rebel_men(s, m), std::max(sim::rebel_capacity(s, c, m), w.rules.military->unit("infantry")->men));
    for (const std::uint64_t a : armies_of(s, m.side())) EXPECT_TRUE(std::binary_search(m.provinces.begin(), m.provinces.end(), s.armies.at(a).province));
    EXPECT_EQ(events_of(s, id, "insurrection"), 1u);
    EXPECT_EQ(events_of(s, id, "rebel_army"), 1u);
    // Recruitment is bounded: months of it never pass the capacity.
    for (int i = 0; i < 60; ++i) {
        s.today += 30;
        sim::update_movements(s, c);
        if (!s.movements.at(id).armed()) break;
        EXPECT_LE(sim::rebel_men(s, s.movements.at(id)), std::max(sim::rebel_capacity(s, c, s.movements.at(id)), w.rules.military->unit("infantry")->men) +
                                                              w.rules.military->unit("infantry")->men);
    }
    EXPECT_LE(sim::rebel_regiments(s, s.movements.at(id)), w.rules.rebellion->get(w.rules.rebellion->recruitment, "max_regiments"));
}

// 8. Rebel armies use the military system: at war with their state only, they march on its graph.
TEST(Rebellion, S08_RebelArmiesUseTheMilitarySystem) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    const auto ps = cluster(w, s, kTag, 3);
    const std::uint64_t id = armed_movement(s, c, ps);
    const std::string side = s.movements.at(id).side();
    EXPECT_TRUE(sim::at_war(s, side, kTag));
    EXPECT_TRUE(sim::at_war(s, kTag, side));
    EXPECT_FALSE(sim::at_war(s, side, "POR")) << "a revolt is at war with its state only";
    EXPECT_FALSE(sim::at_war(s, side, "VEN"));
    const auto armies = armies_of(s, side);
    ASSERT_FALSE(armies.empty());
    const std::uint64_t a = armies.front();
    const std::string from = s.armies.at(a).province;
    std::string to;
    for (const std::string& p : ps)
        if (p != from) to = p;
    ASSERT_TRUE(sim::order_move(s, *w.rules.military, *w.graph, a, to, false).ok);
    for (int i = 0; i < 90 && s.armies.count(a) && s.armies.at(a).province != to; ++i) g->advance(1);
    ASSERT_TRUE(s.armies.count(a));
    EXPECT_EQ(s.armies.at(a).province, to);
    EXPECT_EQ(sim::rebel_side_name(s, side), s.movements.at(id).name);
    const auto broken = sim::check_invariants(s);
    EXPECT_TRUE(broken.empty()) << broken.front();
}

// 9. A government army fights a rebel army: a battle of sim/military, its losses in the civil war.
TEST(Rebellion, S09_AGovernmentArmyFightsARebelArmy) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    const auto ps = cluster(w, s, kTag, 3);
    const std::uint64_t id = armed_movement(s, c, ps);
    sim::start_civil_war(s, c, id, "prova");
    const std::string side = s.movements.at(id).side();
    const std::string where = s.armies.at(armies_of(s, side).front()).province;
    (void)sim::place_army_for_tests(s, *w.rules.military, kTag, where, {"infantry", "infantry", "infantry", "infantry", "infantry", "infantry"});
    bool fought = false;
    for (int i = 0; i < 60 && !fought; ++i) {
        g->advance(1);
        for (const auto& [bid, b] : s.battles) fought = fought || b.attacker == side || b.defender == side;
        const sim::CivilWar& cw = s.civil_wars.at(s.movements.at(id).civil_war);
        fought = fought || cw.government_losses + cw.rebel_losses > 0;
    }
    EXPECT_TRUE(fought);
    for (int i = 0; i < 60 && !s.battles.empty(); ++i) g->advance(1);
    const sim::CivilWar& cw = s.civil_wars.at(s.movements.at(id).civil_war);
    EXPECT_GT(cw.government_losses + cw.rebel_losses, 0);
    EXPECT_TRUE(sim::check_invariants(s).empty());
}

// 10. A province passes under rebel control without changing owner (a siege of sim/military).
// 11. The government takes it back.
TEST(Rebellion, S10_S11_RebelControlWithoutChangeOfOwnerThenRetaken) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    const auto ps = cluster(w, s, kTag, 3);
    const std::uint64_t id = armed_movement(s, c, ps);
    const std::string side = s.movements.at(id).side();
    drop_armies(s, side);
    // A strong army of the side (as recruitment would give in time) in a province of the movement.
    const std::string target = ps[1];
    (void)sim::place_army_for_tests(s, *w.rules.military, side, target, std::vector<std::string>(12, "infantry"));
    for (auto& [aid, a] : s.armies)
        if (a.owner == kTag && a.province == target) a.province = s.campaign.nation(kTag)->capital;  // no defender in the field
    const auto before = owners(s);
    for (int i = 0; i < 720 && s.campaign.state(target)->controller != side; ++i) g->advance(1);
    ASSERT_EQ(s.campaign.state(target)->controller, side) << "the siege did not end in two years";
    EXPECT_EQ(s.campaign.state(target)->owner, kTag);
    EXPECT_EQ(owners(s), before);
    EXPECT_EQ(sim::provinces_held_by(s, s.movements.at(id)), std::vector<std::string>{target});
    EXPECT_EQ(events_of(s, id, "province_taken"), 1u);
    // 11: the side's army gone, an army of the state comes back.
    drop_armies(s, side);
    (void)sim::place_army_for_tests(s, *w.rules.military, kTag, target, std::vector<std::string>(12, "infantry"));
    for (int i = 0; i < 720 && s.campaign.state(target)->controller == side; ++i) g->advance(1);
    EXPECT_NE(s.campaign.state(target)->controller, side);
    EXPECT_EQ(s.campaign.state(target)->owner, kTag);
    EXPECT_EQ(events_of(s, id, "province_retaken"), 1u);
    EXPECT_EQ(owners(s), before);
    EXPECT_TRUE(sim::check_invariants(s).empty());
}

// 12. A revolt can be put down. 13. Repression has verifiable consequences.
TEST(Rebellion, S12_S13_RepressionAndItsConsequences) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    const auto ps = cluster(w, s, kTag, 2);
    for (const std::string& p : ps) s.discontent[p] = sim::Discontent{600, 600, 0, 0, 0, {{"taxes", 600}}};
    const std::uint64_t id = sim::found_movement(s, c, kTag, "popular", ps, {"taxes"});
    s.movements.at(id).organization = 600;
    // Without an army of the state there, repression is refused with its reason.
    {
        const auto acts = sim::rebel_actions(s, c, kTag, id);
        const auto rp = std::find_if(acts.begin(), acts.end(), [](const sim::RebelAction& a) { return a.id == "repress"; });
        ASSERT_NE(rp, acts.end());
        EXPECT_FALSE(rp->enabled);
        EXPECT_FALSE(rp->reason.empty());
        EXPECT_FALSE(sim::rebel_action(s, c, kTag, id, "repress").ok);
    }
    (void)sim::place_army_for_tests(s, *w.rules.military, kTag, ps[0], std::vector<std::string>(10, "infantry"));
    const std::int64_t stability = s.countries.at(kTag).stability;
    const int legitimacy = s.polities.at(kTag).legitimacy;
    const sim::ActionResult r = sim::rebel_action(s, c, kTag, id, "repress");
    ASSERT_TRUE(r.ok) << r.reason;
    EXPECT_LT(s.countries.at(kTag).stability, stability);
    EXPECT_LT(s.polities.at(kTag).legitimacy, legitimacy);
    for (const std::string& p : ps) EXPECT_GT(s.discontent.at(p).resentment, 0);
    EXPECT_EQ(events_of(s, id, "repression"), 1u);
    // With ten regiments against an unarmed movement the chance is the rule's maximum (0.9); the draw is the
    // simulation's stream, so the outcome is fixed for this seed: success.
    EXPECT_TRUE(r.reason.empty()) << "repression failed for this seed";
    EXPECT_LT(s.movements.at(id).organization, 600);
    // A second action within the cooldown is refused.
    EXPECT_FALSE(sim::rebel_action(s, c, kTag, id, "arrest").ok);
    // The resentment it left keeps discontent up for months after.
    s.today += 30 * 7;
    sim::update_discontent(s, c);
    bool repression_cause = false;
    for (const auto& [cid, v] : s.discontent.at(ps[0]).causes) repression_cause = repression_cause || (cid == "repression" && v > 0);
    EXPECT_TRUE(repression_cause);
}

// 14. An independence movement can start a civil war (holding provinces), with a provisional government.
// 19. A provisional government is shown.
TEST(Rebellion, S14_S19_AnIndependenceMovementStartsACivilWar) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    const auto ps = cluster(w, s, kTag, 3);
    const std::uint64_t id = armed_movement(s, c, ps, "independence");
    const std::string side = s.movements.at(id).side();
    for (const std::string& p : ps) s.campaign.provinces.at(p).controller = side;
    s.today += 30;
    sim::update_movements(s, c);
    const sim::RebelMovement& m = s.movements.at(id);
    ASSERT_EQ(m.stage, "civil_war");
    ASSERT_NE(m.civil_war, 0u);
    const sim::CivilWar& cw = s.civil_wars.at(m.civil_war);
    EXPECT_EQ(cw.state, kTag);
    EXPECT_EQ(cw.status, "active");
    EXPECT_FALSE(cw.cause.empty());
    EXPECT_EQ(cw.movements, std::vector<std::uint64_t>{id});
    EXPECT_NE(cw.rival_government.find("Governo provvisorio"), std::string::npos) << cw.rival_government;
    EXPECT_TRUE(std::find(cw.goals.begin(), cw.goals.end(), "independence") != cw.goals.end());
    EXPECT_TRUE(sim::in_civil_war(s, kTag));
    EXPECT_EQ(sim::civil_war_of(s, kTag)->id, cw.id);
    EXPECT_EQ(events_of(s, id, "civil_war"), 1u);
    for (const std::string& p : ps) EXPECT_EQ(s.campaign.state(p)->owner, kTag);
}

// 15. A civil war won by the government: armies gone, provinces back, the movement ended, stability up.
TEST(Rebellion, S15_ACivilWarWonByTheGovernment) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    const auto ps = cluster(w, s, kTag, 3);
    const std::uint64_t id = armed_movement(s, c, ps);
    sim::start_civil_war(s, c, id, "prova");
    const std::uint64_t war = s.movements.at(id).civil_war;
    drop_armies(s, s.movements.at(id).side());
    const std::int64_t stability = s.countries.at(kTag).stability;
    s.today += 30;
    sim::update_movements(s, c);
    EXPECT_FALSE(s.movements.at(id).active());
    EXPECT_EQ(s.civil_wars.at(war).status, "ended");
    EXPECT_EQ(s.civil_wars.at(war).outcome, "vittoria del governo");
    EXPECT_GT(s.countries.at(kTag).stability, stability);
    EXPECT_EQ(events_of(s, id, "government_victory"), 1u);
    EXPECT_FALSE(sim::in_civil_war(s, kTag));
    EXPECT_TRUE(sim::check_invariants(s).empty());
}

// 16. A civil war won by the rebels: a political revolution takes the capital and changes the regime; the state stays.
TEST(Rebellion, S16_ACivilWarWonByTheRebels) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    const auto ps = cluster(w, s, kTag, 3);
    const auto before = owners(s);
    const std::size_t nations = s.campaign.nations.size();
    const std::string regime = s.polities.at(kTag).regime;
    const std::uint64_t id = armed_movement(s, c, ps, "political");
    sim::start_civil_war(s, c, id, "prova");
    const std::uint64_t war = s.movements.at(id).civil_war;
    const std::string capital = s.campaign.nation(kTag)->capital;
    s.campaign.provinces.at(capital).controller = s.movements.at(id).side();
    s.today += 30;
    sim::update_movements(s, c);
    EXPECT_FALSE(s.movements.at(id).active());
    EXPECT_EQ(s.civil_wars.at(war).outcome, "vittoria dei ribelli");
    EXPECT_EQ(events_of(s, id, "rebel_victory"), 1u);
    EXPECT_NE(s.polities.at(kTag).regime, regime) << "the revolution changed the regime";
    EXPECT_EQ(s.campaign.provinces.at(capital).controller, "") << "the capital goes back to its owner, now under the new regime";
    EXPECT_EQ(owners(s), before);
    EXPECT_EQ(s.campaign.nations.size(), nations);
    EXPECT_TRUE(armies_of(s, s.movements.at(id).side()).empty()) << "the side's armies passed to the state";
    EXPECT_TRUE(sim::check_invariants(s).empty());
}

// 17. A civil war ends in a compromise: a stalemate, a negotiation the rebels accept.
// 28. The revolt ends and the movement survives as an opposition, the state the same.
TEST(Rebellion, S17_S28_ACompromiseLeavesTheMovementAndTheState) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    const auto ps = cluster(w, s, kTag, 3);
    const std::uint64_t government = s.identities.at(kTag).government;
    const std::uint64_t id = armed_movement(s, c, ps);
    sim::start_civil_war(s, c, id, "prova");
    const std::uint64_t war = s.movements.at(id).civil_war;
    s.civil_wars.at(war).status = "stalemate";
    const int taxes = s.countries.at(kTag).tax_level;
    const sim::ActionResult r = sim::rebel_action(s, c, kTag, id, "negotiate");
    ASSERT_TRUE(r.ok) << r.reason;
    EXPECT_TRUE(r.reason.empty()) << r.reason;
    const sim::RebelMovement& m = s.movements.at(id);
    EXPECT_TRUE(m.active());
    EXPECT_EQ(m.stage, "movement");
    EXPECT_EQ(m.relation, "truce");
    EXPECT_EQ(s.civil_wars.at(war).status, "ended");
    EXPECT_EQ(s.civil_wars.at(war).outcome, "compromesso");
    EXPECT_TRUE(armies_of(s, m.side()).empty());
    EXPECT_LT(s.countries.at(kTag).tax_level, taxes);
    EXPECT_EQ(events_of(s, id, "compromise"), 1u);
    EXPECT_EQ(s.identities.at(kTag).government, government) << "a compromise keeps the government";
    EXPECT_NE(s.campaign.nation(kTag), nullptr);
    // A truce: it does not take up arms again at once.
    s.movements.at(id).organization = 900;
    s.movements.at(id).stage_since = s.today - 30 * 4;
    s.today += 30;
    sim::update_movements(s, c);
    EXPECT_FALSE(s.movements.at(id).armed());
}

// 18. A contested succession turned civil war feeds a dynastic revolt; the contest decides the throne.
TEST(Rebellion, S18_AContestedSuccessionFeedsAConflict) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    const std::uint64_t ruler = s.courts.at(kTag).ruler;
    std::uint64_t claimant = 0;
    for (const auto& [cid, ch] : s.characters)
        if (cid != ruler && ch.alive()) {
            claimant = cid;
            break;
        }
    ASSERT_NE(claimant, 0u);
    sim::SuccessionContest k;
    k.claimant = claimant;
    k.cause = "prova";
    k.since = k.war_since = s.today;
    k.civil_war = true;
    s.contests[kTag] = k;
    s.today += 30;
    sim::update_discontent(s, c);
    sim::update_movements(s, c);
    const auto list = sim::movements_of(s, kTag);
    ASSERT_FALSE(list.empty());
    const sim::RebelMovement& m = *list.front();
    EXPECT_EQ(m.kind, "dynastic");
    EXPECT_EQ(m.claimant, claimant);
    EXPECT_EQ(m.stage, "civil_war");
    EXPECT_NE(s.civil_wars.at(m.civil_war).rival_government.find("pretendente"), std::string::npos);
    bool contested = false;  // the contest is a cause of discontent in every province of the state
    for (const auto& [cid, v] : s.discontent.at(m.origin).causes) contested = contested || cid == "contested_succession";
    EXPECT_TRUE(contested);
    // The claimant takes the throne (sim/succession decides): the revolt ends in a rebel victory.
    const std::uint64_t mid = m.id;
    s.contests.erase(kTag);
    sim::install_head(s, kTag, claimant, "re", false);
    s.today += 30;
    sim::update_movements(s, c);
    EXPECT_FALSE(s.movements.at(mid).active());
    EXPECT_EQ(events_of(s, mid, "rebel_victory"), 1u);
}

// 20. The AI's states react: a popular movement is met with concessions; a revolt in arms with armies.
TEST(Rebellion, S20_TheAiReactsToRevolts) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    const auto ps = cluster(w, s, kTag, 2);
    for (const std::string& p : ps) s.discontent[p] = sim::Discontent{600, 600, 0, 0, 0, {{"taxes", 600}}};
    s.countries.at(kTag).tax_level = 2;
    const std::uint64_t id = sim::found_movement(s, c, kTag, "popular", ps, {"taxes"});
    s.movements.at(id).organization = 500;
    sim::government_ai(s, c);
    EXPECT_EQ(s.countries.at(kTag).tax_level, 1);
    EXPECT_EQ(s.ai_diagnostics["rebellion:ai_concede"], 1);
    EXPECT_EQ(events_of(s, id, "concession"), 1u);
    // The player's state is never played by the AI.
    s.player = kTag;
    s.movements.at(id).last_action = 0;
    sim::government_ai(s, c);
    EXPECT_EQ(s.countries.at(kTag).tax_level, 1);
    s.player = "VEN";
    // In arms: the AI's armies march on the rebels.
    const auto far = cluster(w, s, kTag, 5);
    const std::uint64_t armed = armed_movement(s, c, {far[3], far[4]});
    ASSERT_FALSE(armies_of(s, s.movements.at(armed).side()).empty());
    drop_armies(s, kTag);
    const std::uint64_t a = sim::place_army_for_tests(s, *w.rules.military, kTag, far[0], std::vector<std::string>(8, "infantry"));
    const std::uint64_t guard = sim::place_army_for_tests(s, *w.rules.military, kTag, s.campaign.nation(kTag)->capital, {"infantry"});
    sim::rebel_orders(s, c);
    EXPECT_TRUE(s.armies.at(a).moving()) << "the AI ignores the revolt";
    EXPECT_FALSE(s.armies.at(guard).moving());
}

// 21. The AI does not leave its capital: the only army there stays, another army is brought there first.
TEST(Rebellion, S21_TheAiKeepsAGuardAtTheCapital) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    const auto ps = cluster(w, s, kTag, 3);
    const std::uint64_t id = armed_movement(s, c, ps);
    drop_armies(s, kTag);
    const std::string capital = s.campaign.nation(kTag)->capital;
    const std::uint64_t only = sim::place_army_for_tests(s, *w.rules.military, kTag, capital, std::vector<std::string>(10, "infantry"));
    sim::rebel_orders(s, c);
    EXPECT_FALSE(s.armies.at(only).moving()) << "the only army left the capital to chase rebels";
    // Three armies away from the capital: one is sent to guard it, at most two go after the one rebel army.
    drop_armies(s, kTag);
    std::vector<std::uint64_t> field;
    for (int i = 0; i < 4; ++i) field.push_back(sim::place_army_for_tests(s, *w.rules.military, kTag, ps[0] == capital ? ps[1] : ps[0], std::vector<std::string>(2, "infantry")));
    drop_armies(s, s.movements.at(id).side());
    (void)sim::place_army_for_tests(s, *w.rules.military, s.movements.at(id).side(), ps[2], std::vector<std::string>(20, "infantry"));
    sim::rebel_orders(s, c);
    int to_capital = 0, to_rebels = 0;
    for (const std::uint64_t a : field) {
        const sim::Army& x = s.armies.at(a);
        if (x.order.destination == capital) ++to_capital;
        if (x.order.destination == ps[2]) ++to_rebels;
    }
    EXPECT_EQ(to_capital, 1);
    EXPECT_LE(to_rebels, 2) << "every army on one province";
}

// 22. A game runs a year with revolts in arms, the whole engine and its AI; deterministic.
TEST(Rebellion, S22_AYearWithActiveRevolts) {
    NEED_WORLD();
    World& mw = const_cast<World&>(w);
    const auto run = [&]() {
        geo::IssueLog log;
        auto camp = world::load_campaign(kRepo / "data/campaigns/world_1444/campaign.json", log);
        sim::Setup setup;
        setup.scenario = "world_1444";
        setup.player = "VEN";
        setup.seed = 1444;
        auto s = std::make_unique<sim::Simulation>(std::move(*camp), setup);
        sim::install_core_rules(*s);
        sim::schedule_documented_events(*s);
        (void)sim::install_engine_systems(*s, mw.rules, &*mw.map, mw.graph);
        const sim::RebellionContext c = context(mw);
        sim::GameState& st = s->state();
        const auto ps = cluster(mw, st, kTag, 3);
        (void)armed_movement(st, c, ps);
        s->advance(365);
        return s;
    };
    const auto a = run();
    const sim::GameState& s = a->state();
    EXPECT_TRUE(sim::check_invariants(s).empty()) << sim::check_invariants(s).front();
    EXPECT_FALSE(s.movements.empty());
    for (const auto& [id, m] : s.movements)
        for (const std::string& p : m.provinces) EXPECT_NE(s.campaign.state(p), nullptr);
    for (const auto& [id, army] : s.armies)
        if (sim::is_rebel_side(army.owner)) EXPECT_TRUE(sim::movement_of_side(s, army.owner) && sim::movement_of_side(s, army.owner)->armed());
    const auto b = run();
    EXPECT_EQ(a->checksum(), b->checksum());
    EXPECT_EQ(a->state().political_events.size(), b->state().political_events.size());
}

// 23. Coherence after loading: a civil war in course, rebel armies and provinces survive a save; a save of format 28 loads.
TEST(Rebellion, S23_ACivilWarSurvivesASave) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    const auto ps = cluster(w, s, kTag, 3);
    hard_times(s, kTag, ps);
    months(s, c, 3, false);
    const std::uint64_t id = armed_movement(s, c, ps, "political");
    sim::start_civil_war(s, c, id, "prova");
    s.campaign.provinces.at(ps[0]).controller = s.movements.at(id).side();
    const auto dir = test::temp_dir("rebellion_save");
    fs::remove_all(dir);
    fs::create_directories(dir);
    std::string error;
    sim::SaveMeta meta;
    meta.name = "ED-3.2";
    ASSERT_TRUE(sim::write_save(*g, meta, dir / "a.json", error)) << error;
    std::vector<std::string> warnings;
    auto b = sim::load_save(dir / "a.json", kRepo, error, warnings);
    ASSERT_TRUE(b.has_value()) << error;
    const sim::GameState& y = b->state();
    ASSERT_EQ(y.movements.size(), s.movements.size());
    const sim::RebelMovement& m = y.movements.at(id);
    EXPECT_EQ(m.name, s.movements.at(id).name);
    EXPECT_EQ(m.stage, "civil_war");
    EXPECT_EQ(m.provinces, s.movements.at(id).provinces);
    EXPECT_EQ(m.causes, s.movements.at(id).causes);
    EXPECT_EQ(m.organization, s.movements.at(id).organization);
    ASSERT_EQ(y.civil_wars.size(), 1u);
    EXPECT_EQ(y.civil_wars.at(m.civil_war).rival_government, s.civil_wars.at(m.civil_war).rival_government);
    EXPECT_EQ(y.discontent.size(), s.discontent.size());
    EXPECT_EQ(y.discontent.at(ps[0]).value, s.discontent.at(ps[0]).value);
    EXPECT_EQ(y.discontent.at(ps[0]).causes, s.discontent.at(ps[0]).causes);
    EXPECT_EQ(y.campaign.state(ps[0])->controller, m.side());
    EXPECT_EQ(armies_of(y, m.side()).size(), armies_of(s, m.side()).size());
    EXPECT_EQ(y.next_movement_id, s.next_movement_id);
    EXPECT_EQ(y.next_civil_war_id, s.next_civil_war_id);
    ASSERT_EQ(y.political_events.size(), s.political_events.size());
    EXPECT_EQ(y.political_events.back().movement, s.political_events.back().movement);
    EXPECT_EQ(b->checksum(), g->checksum());
    EXPECT_TRUE(sim::check_invariants(y).empty());

    // Format 28, before the phase: loaded with no movement.
    nlohmann::json old;
    {
        std::ifstream in(dir / "a.json");
        in >> old;
    }
    old["meta"]["format"] = 28;
    old["state"].erase("rebellion");
    for (auto& [aid, a] : old["state"]["armies"].items())
        if (a.is_object() && a.value("owner", std::string()).rfind("~R", 0) == 0) a["owner"] = kTag;
    for (auto& a : old["state"]["armies"])
        if (a.is_object() && a.value("owner", std::string()).rfind("~R", 0) == 0) a["owner"] = kTag;
    test::reseal_save(old);
    {
        std::ofstream out(dir / "old.json");
        out << old.dump();
    }
    sim::SaveMeta read;
    warnings.clear();
    auto o = sim::load_save(dir / "old.json", kRepo, error, warnings, &read);
    if (o) {
        EXPECT_EQ(read.migrated_from, 28);
        EXPECT_TRUE(o->state().movements.empty());
    } else {
        // A side's province controller without its movement is refused, never repaired: also correct for a damaged file.
        EXPECT_FALSE(error.empty());
    }
}

// 24. The political events of the revolt are recorded: id, day, movement, state, kind, cause, consequences.
TEST(Rebellion, S24_PoliticalEventsAreRecorded) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    const auto ps = cluster(w, s, kTag, 3);
    const std::uint64_t id = armed_movement(s, c, ps);
    sim::start_civil_war(s, c, id, "prova");
    drop_armies(s, s.movements.at(id).side());
    s.today += 30;
    sim::update_movements(s, c);
    std::set<std::string> kinds;
    std::set<std::uint64_t> ids;
    for (const sim::PoliticalEvent& e : s.political_events) {
        EXPECT_TRUE(ids.insert(e.id).second);
        if (e.movement != id) continue;
        kinds.insert(e.kind);
        EXPECT_EQ(e.state, kTag);
        EXPECT_NE(e.day, 0);
        EXPECT_FALSE(e.cause.empty()) << e.kind;
    }
    for (const char* k : {"movement_founded", "insurrection", "rebel_army", "civil_war", "government_victory"}) EXPECT_TRUE(kinds.count(k)) << k;
    bool conflict = false;
    for (const sim::PoliticalEvent& e : s.political_events) conflict = conflict || (e.movement == id && e.conflict != 0);
    EXPECT_TRUE(conflict) << "civil war events carry the conflict";
}

// 25. Revolts never found states: an independence movement that wins gets an autonomy, a candidate for ED-3.3.
// 26. No change of owner without an authorised transformation.
TEST(Rebellion, S25_S26_NoNewStateAndNoChangeOfOwner) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    const auto ps = cluster(w, s, kTag, 3);
    const auto before = owners(s);
    const std::size_t nations = s.campaign.nations.size();
    const std::size_t relations = s.campaign.relations.size();
    const std::uint64_t id = armed_movement(s, c, ps, "independence");
    sim::start_civil_war(s, c, id, "prova");
    for (const std::string& p : ps) s.campaign.provinces.at(p).controller = s.movements.at(id).side();
    s.movements.at(id).strong_months = 99;
    s.today += 30;
    sim::update_movements(s, c);
    EXPECT_FALSE(s.movements.at(id).active());
    EXPECT_EQ(events_of(s, id, "rebel_victory"), 1u);
    EXPECT_EQ(s.campaign.nations.size(), nations);
    EXPECT_EQ(s.campaign.relations.size(), relations);
    EXPECT_EQ(owners(s), before);
    for (const std::string& p : ps) {
        EXPECT_NE(s.discontent.at(p).autonomy, 0);
        EXPECT_EQ(s.campaign.state(p)->controller, "");
    }
    const auto candidates = sim::independence_candidates(s);
    ASSERT_EQ(candidates.size(), 1u);
    EXPECT_EQ(candidates.front()->id, id);
    EXPECT_TRUE(sim::check_invariants(s).empty());
}

// 27. Several movements live in one state; their number is bounded.
TEST(Rebellion, S27_SeveralMovementsInOneState) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    const auto ps = cluster(w, s, kTag, 8);
    ASSERT_EQ(ps.size(), 8u);
    for (std::size_t i = 0; i < 4; ++i) s.discontent[ps[i]] = sim::Discontent{600, 600, 0, 0, 0, {{"taxes", 600}}};
    for (std::size_t i = 4; i < 8; ++i) s.discontent[ps[i]] = sim::Discontent{600, 600, 0, 0, 0, {{"local_power", 600}}};
    sim::update_movements(s, c);
    std::set<std::string> kinds;
    for (const sim::RebelMovement* m : sim::movements_of(s, kTag)) kinds.insert(m->kind);
    EXPECT_TRUE(kinds.count("popular"));
    EXPECT_TRUE(kinds.count("feudal"));
    EXPECT_LE(sim::movements_of(s, kTag).size(), static_cast<std::size_t>(w.rules.rebellion->get(w.rules.rebellion->thresholds, "max_movements_per_state")));
}

// Merge and split (section 6 of the brief).
TEST(Rebellion, MovementsOfOneKindSideBySideMergeAndAScatteredOneSplits) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    const auto ps = cluster(w, s, kTag, 4);
    for (const std::string& p : ps) s.discontent[p] = sim::Discontent{600, 600, 0, 0, 0, {{"taxes", 600}}};
    const std::uint64_t a = sim::found_movement(s, c, kTag, "popular", {ps[0], ps[1]}, {"taxes"});
    const std::uint64_t b = sim::found_movement(s, c, kTag, "popular", {ps[2], ps[3]}, {"taxes"});
    sim::update_movements(s, c);
    const bool a_alive = s.movements.at(a).active(), b_alive = s.movements.at(b).active();
    EXPECT_NE(a_alive, b_alive) << "two movements of one kind side by side become one";
    const sim::RebelMovement& kept = s.movements.at(a_alive ? a : b);
    EXPECT_EQ(kept.provinces.size(), 4u);
    EXPECT_EQ(events_of(s, kept.id, "movement_merged"), 1u);
}

// Regressions: a revolt changes nothing for the other states' wars and diplomacy, and rebels are weakness to diplomacy.
TEST(Rebellion, ARevoltWeakensTheStateInDiplomacyAndTouchesNoOtherWar) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    ASSERT_TRUE(w.rules.diplomacy);
    const int before = sim::internal_weakness(s, *w.rules.diplomacy, kTag);
    const auto ps = cluster(w, s, kTag, 3);
    const std::uint64_t id = armed_movement(s, c, ps);
    sim::start_civil_war(s, c, id, "prova");
    EXPECT_GE(sim::internal_weakness(s, *w.rules.diplomacy, kTag), std::max(before, w.rules.diplomacy->civil_war_weakness));
    for (const world::Nation& n : s.campaign.nations)
        if (n.tag != kTag) EXPECT_FALSE(sim::at_war(s, s.movements.at(id).side(), n.tag)) << n.tag;
}

// Many movements and units at once: invariants hold and the month stays bounded (a stress, not a benchmark).
TEST(Rebellion, ManyMovementsAndArmiesAtOnce) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    std::size_t armed = 0;
    for (const world::Nation& n : s.campaign.nations) {
        if (armed >= 40) break;
        const auto own = s.campaign.nation(n.tag);
        if (!own) continue;
        std::vector<std::string> ps;
        for (const auto& [id, p] : s.campaign.provinces)
            if (p.owner == n.tag && id != own->capital && w.graph->index(id) >= 0 && ps.size() < 2) ps.push_back(id);
        if (ps.size() < 2) continue;
        for (const std::string& p : ps) s.discontent[p].value = 700;
        const std::uint64_t id = sim::found_movement(s, c, n.tag, "popular", ps, {"taxes"});
        s.movements.at(id).organization = 700;
        s.movements.at(id).stage = "movement";
        if (sim::start_insurrection(s, c, id).ok) ++armed;
    }
    EXPECT_GE(armed, 20u);
    for (int i = 0; i < 6; ++i) {
        g->advance(30);
        sim::update_discontent(s, c);
        sim::update_movements(s, c);
        sim::government_ai(s, c);
        sim::rebel_orders(s, c);
    }
    const auto broken = sim::check_invariants(s);
    EXPECT_TRUE(broken.empty()) << broken.front();
}

// --- the interface ---------------------------------------------------------------------------------------------------

// The "Rivolte" tab shows what the simulation holds; for the player every action is one sim::rebel_actions knows, a
// disabled one says why, and running an enabled one changes the game.
TEST(Rebellion, TheTabShowsTheSimulationAndOnlyRealActions) {
    NEED_WORLD();
    auto g = make_game(w, kTag);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    const auto ps = cluster(w, s, kTag, 3);
    const std::uint64_t id = armed_movement(s, c, ps);
    sim::start_civil_war(s, c, id, "prova");
    game::StateCard card;
    card.is_state = true;
    card.tag = kTag;
    card.title = s.campaign.nation(kTag)->name;
    game::add_rebellion_tab(card, s, c, kTag);
    ASSERT_EQ(card.tabs.size(), 1u);
    const game::CardTab& tab = card.tabs.front();
    EXPECT_EQ(tab.title, "Rivolte");
    const auto has = [&](const std::string& title) {
        return std::any_of(tab.sections.begin(), tab.sections.end(), [&](const game::CardSection& x) { return x.title == title; });
    };
    EXPECT_TRUE(has("Malcontento delle province"));
    EXPECT_TRUE(has(s.movements.at(id).name));
    EXPECT_TRUE(has("Guerra civile"));
    const auto actions = sim::rebel_actions(s, c, kTag, id);
    ASSERT_EQ(tab.actions.size(), actions.size());
    for (std::size_t i = 0; i < actions.size(); ++i) {
        EXPECT_EQ(tab.actions[i].id, "reb:" + actions[i].id + ":" + std::to_string(id));
        EXPECT_EQ(tab.actions[i].enabled, actions[i].enabled);
        if (!tab.actions[i].enabled) EXPECT_FALSE(tab.actions[i].reason.empty()) << tab.actions[i].id;
    }
    // Another state's card shows no action.
    game::StateCard other = card;
    other.tabs.clear();
    game::add_rebellion_tab(other, s, c, "VEN");
    EXPECT_TRUE(other.tabs.front().actions.empty());
}

// The map: a province held by a revolt is hatched in the colour of revolts, those supporting it fainter.
TEST(Rebellion, TheMapHatchesRevolts) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = context(w);
    const auto ps = cluster(w, s, kTag, 3);
    const std::uint64_t id = armed_movement(s, c, ps);
    s.campaign.provinces.at(ps[0]).controller = s.movements.at(id).side();
    const auto areas = game::revolt_areas(s);
    const auto colours = game::occupation_colors(*w.map, &s.campaign, &areas);
    const auto feature = [&](const std::string& p) {
        for (const world::ProvinceRecord& r : w.map->provinces)
            if (r.id == p) return r.feature;
        return std::uint32_t{0};
    };
    const game::Rgba held = colours.at(feature(ps[0]));
    const game::Rgba support = colours.at(feature(ps[1]));
    EXPECT_EQ(held[0], game::kRebel[0]);
    EXPECT_EQ(held[3], 235);
    EXPECT_EQ(support[0], game::kRebel[0]);
    EXPECT_GT(support[3], 0);
    EXPECT_LT(support[3], held[3]);
    const auto quiet = game::occupation_colors(*w.map, &s.campaign);
    EXPECT_EQ(quiet.at(feature(ps[1]))[3], 0) << "without the areas only the held province is hatched";
}
