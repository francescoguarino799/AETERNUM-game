// ED-3.3 (docs/reports/phase-ed-3.3/ED_3_3_REPORT.md): birth and end of states. The 48 scenarios of the brief,
// numbered as there, on the 1444 campaign with the real rules (data/rules) and the real land graph.
#include <gtest/gtest.h>

#include <algorithm>
#include <deque>
#include <fstream>
#include <set>

#include "game/map_query.hpp"
#include "game/state_card.hpp"
#include "game/state_history_card.hpp"
#include "save_test_support.hpp"
#include "sim/currency.hpp"
#include "sim/diplomacy.hpp"
#include "sim/dynasty.hpp"
#include "sim/engine.hpp"
#include "sim/invariants.hpp"
#include "sim/journal.hpp"
#include "sim/military.hpp"
#include "sim/politics.hpp"
#include "sim/rebellion.hpp"
#include "sim/rebels.hpp"
#include "sim/save.hpp"
#include "sim/state_formation.hpp"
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
        if (!x->map || !x->rules.rebellion || !x->rules.military || !x->rules.politics || !x->rules.statehood || !x->rules.states || !x->rules.diplomacy)
            return nullptr;
        x->graph = sim::build_engine_graph(*x->map, kRepo, x->rules);
        return x->graph ? std::move(x) : nullptr;
    }();
    return w.get();
}
#define NEED_WORLD()                                                   \
    const World* W = world_or_null();                                  \
    if (!W) GTEST_SKIP() << "world map not imported or rules missing"; \
    const World& w = *W

sim::StateContext sctx(const World& w) {
    return {&*w.rules.states, w.rules.statehood.get(), &*w.rules.politics, w.rules.dynasty.get(), w.rules.economy ? &*w.rules.economy : nullptr,
            &*w.rules.military, w.graph.get(), &*w.rules.rebellion, &*w.rules.diplomacy};
}
// The rebellion context; with `states` a movement of independence that wins founds its state.
sim::RebellionContext rctx(const World& w, bool states) {
    return {&*w.rules.rebellion, &*w.rules.military, w.graph.get(), w.rules.economy ? &*w.rules.economy : nullptr, &*w.rules.politics,
            w.rules.dynasty.get(), w.rules.statehood.get(), states ? &*w.rules.states : nullptr};
}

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
    if (w.rules.economy) sim::install_economy(*s, *w.rules.economy, &*w.map);
    sim::install_military(*s, *w.rules.military, w.graph);
    sim::install_dynasties(*s, *w.rules.dynasty);
    sim::install_politics(*s, *w.rules.politics, *w.rules.dynasty);
    sim::install_statehood(*s, w.rules.statehood);
    return s;
}

// The whole engine (every system, its AI), as the game runs it.
std::unique_ptr<sim::Simulation> make_engine_game(const World& w) {
    geo::IssueLog log;
    auto camp = world::load_campaign(kRepo / "data/campaigns/world_1444/campaign.json", log);
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    setup.seed = 1444;
    auto s = std::make_unique<sim::Simulation>(std::move(*camp), setup);
    sim::install_core_rules(*s);
    sim::schedule_documented_events(*s);
    (void)sim::install_engine_systems(*s, const_cast<World&>(w).rules, &*w.map, w.graph);
    return s;
}

std::vector<std::string> neighbours(const World& w, const std::string& p) {
    std::vector<std::string> out;
    const int v = w.graph->index(p);
    if (v < 0) return out;
    for (const int n : w.graph->neighbours(v)) out.push_back(w.graph->id(n));
    return out;
}

// `n` connected provinces of `tag`, away from its capital and from `avoid` (and not touching `avoid`).
std::vector<std::string> cluster(const World& w, const sim::GameState& s, const std::string& tag, std::size_t n, const std::set<std::string>& avoid = {}) {
    const std::string capital = s.campaign.nation(tag)->capital;
    auto usable = [&](const std::string& x) {
        const world::ProvinceState* ps = s.campaign.state(x);
        if (!ps || ps->owner != tag || x == capital || avoid.count(x) || w.graph->index(x) < 0) return false;
        for (const std::string& y : neighbours(w, x))
            if (avoid.count(y)) return false;
        return true;
    };
    std::vector<std::string> owned;
    for (const auto& [id, p] : s.campaign.provinces)
        if (usable(id)) owned.push_back(id);
    for (const std::string& start : owned) {
        std::vector<std::string> out;
        std::set<std::string> seen{start};
        std::deque<std::string> q{start};
        while (!q.empty() && out.size() < n) {
            const std::string p = q.front();
            q.pop_front();
            out.push_back(p);
            for (const std::string& x : neighbours(w, p))
                if (!seen.count(x) && usable(x)) {
                    seen.insert(x);
                    q.push_back(x);
                }
        }
        if (out.size() == n) return out;
    }
    return {};
}

std::map<std::string, std::string> owners(const sim::GameState& s) {
    std::map<std::string, std::string> out;
    for (const auto& [id, p] : s.campaign.provinces) out[id] = p.owner;
    return out;
}

std::vector<std::uint64_t> armies_of(const sim::GameState& s, const std::string& owner) {
    std::vector<std::uint64_t> out;
    for (const auto& [id, a] : s.armies)
        if (a.owner == owner) out.push_back(id);
    return out;
}

std::size_t owned_count(const sim::GameState& s, const std::string& tag) {
    std::size_t n = 0;
    for (const auto& [id, p] : s.campaign.provinces) n += p.owner == tag ? 1 : 0;
    return n;
}

std::size_t events_kind(const sim::GameState& s, const std::string& tag, const std::string& kind) {
    std::size_t n = 0;
    for (const sim::PoliticalEvent& e : s.political_events) n += e.state == tag && e.kind == kind ? 1 : 0;
    return n;
}

bool owner_recorded(const sim::GameState& s, const std::string& province, const std::string& from, const std::string& to) {
    const auto h = s.province_history.find(province);
    if (h == s.province_history.end()) return false;
    for (const sim::ProvinceChange& c : h->second.changes)
        if (c.kind == "owner" && c.from == from && c.to == to) return true;
    return false;
}

// A living character of `tag` who rules no state (a leader for a new state).
std::uint64_t free_character(const sim::GameState& s, const std::string& tag) {
    std::set<std::uint64_t> rulers;
    for (const auto& [t, c] : s.courts) rulers.insert(c.ruler);
    for (const auto& [id, ch] : s.characters)
        if (ch.alive() && ch.nation == tag && !rulers.count(id)) return id;
    return 0;
}

// A secession agreed by the old state: `provinces` of `from` become a new state.
sim::ChangeResult secede(sim::GameState& s, const sim::StateContext& c, const std::string& from, const std::vector<std::string>& provinces,
                         std::uint64_t leader = 0, bool war = false) {
    sim::FoundingRequest q;
    q.from = from;
    q.provinces = provinces;
    q.origin = "secession";
    q.source = war ? "war" : "agreement";
    q.cause = "prova";
    q.leader = leader;
    q.recognized_by_predecessor = !war;
    q.war_with_predecessor = war;
    return sim::found_state(s, c, q);
}

// Gives every province of `tag` to `to` as a treaty would (owner and history), not through ED-3.3.
void annex_by_treaty(sim::GameState& s, const std::string& tag, const std::string& to) {
    for (auto& [id, p] : s.campaign.provinces)
        if (p.owner == tag) {
            sim::record_province_change(s, id, {s.today, "owner", 0, 0, tag, to});
            p.owner = to;
            p.controller.clear();
        }
}

std::uint64_t armed_movement(sim::GameState& s, const sim::RebellionContext& c, const std::vector<std::string>& ps, const std::string& kind) {
    for (const std::string& p : ps) s.discontent[p].value = 700;
    const std::uint64_t id = sim::found_movement(s, c, kTag, kind, ps, {"taxes"});
    s.movements.at(id).organization = 700;
    s.movements.at(id).stage = "movement";
    EXPECT_TRUE(sim::start_insurrection(s, c, id).ok);
    return id;
}

// An independence movement in civil war holding all its provinces.
std::uint64_t winning_movement(sim::GameState& s, const sim::RebellionContext& c, const std::vector<std::string>& ps) {
    const std::uint64_t id = armed_movement(s, c, ps, "independence");
    sim::start_civil_war(s, c, id, "prova");
    for (const std::string& p : ps) s.campaign.provinces.at(p).controller = s.movements.at(id).side();
    return id;
}

void expect_invariants(const sim::GameState& s) {
    const auto v = sim::check_invariants(s);
    EXPECT_TRUE(v.empty()) << v.front();
}

}  // namespace

TEST(StateFormation, RulesLoad) {
    NEED_WORLD();
    const sim::StateRules& r = *w.rules.states;
    EXPECT_EQ(r.tag_prefix, "N");
    EXPECT_GE(r.get(r.founding, "min_provinces"), 1);
    EXPECT_FALSE(r.colors.empty());
    for (const char* k : {"provisional", "republic", "monarchy", "union"}) EXPECT_NE(r.names.at(k).official.find("{place}"), std::string::npos);
}

// --- founding -------------------------------------------------------------------------------------------------------

// 1. A movement that meets the requirements founds a state; 16. its rebel armies become the state's.
TEST(StateFormation, S01_S16_AVictoriousMovementFoundsAStateWithItsArmies) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const auto ps = cluster(w, s, kTag, 3);
    ASSERT_EQ(ps.size(), 3u);
    const std::uint64_t id = winning_movement(s, rctx(w, false), ps);
    const std::string side = s.movements.at(id).side();
    const auto rebel_armies = armies_of(s, side);
    ASSERT_FALSE(rebel_armies.empty());
    const std::size_t nations = s.campaign.nations.size();
    const sim::ChangeResult r = sim::found_from_movement(s, sctx(w), id);
    ASSERT_TRUE(r.ok) << r.reason;
    EXPECT_EQ(s.campaign.nations.size(), nations + 1);
    ASSERT_NE(s.campaign.nation(r.tag), nullptr);
    const sim::StateIdentity& nid = s.identities.at(r.tag);
    EXPECT_TRUE(nid.dynamic);
    EXPECT_EQ(nid.origin, "civil_war");
    EXPECT_EQ(nid.origin_movement, id);
    EXPECT_EQ(nid.predecessors, std::vector<std::string>{kTag});
    EXPECT_EQ(nid.name_kind, "generated") << "a name made by the game is never historical";
    EXPECT_EQ(nid.emblem_kind, "provisional");
    EXPECT_TRUE(nid.symbol.empty());
    EXPECT_FALSE(s.movements.at(id).active());
    EXPECT_NE(s.movements.at(id).outcome.find("nasce lo Stato"), std::string::npos);
    for (const std::uint64_t a : rebel_armies) EXPECT_EQ(s.armies.at(a).owner, r.tag);
    EXPECT_TRUE(armies_of(s, side).empty());
    EXPECT_TRUE(s.courts.count(r.tag));
    EXPECT_TRUE(s.polities.count(r.tag));
    EXPECT_TRUE(s.countries.count(r.tag));
    expect_invariants(s);
}

// 2. A movement without the requirements cannot found a state: the wrong kind, too little organisation, too little control.
TEST(StateFormation, S02_NoStateWithoutTheRequirements) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = rctx(w, false);
    const auto ps = cluster(w, s, kTag, 4);
    ASSERT_EQ(ps.size(), 4u);
    const auto before = owners(s);
    const std::size_t nations = s.campaign.nations.size();
    const std::uint64_t popular = armed_movement(s, c, {ps[0], ps[1]}, "popular");
    EXPECT_FALSE(sim::found_from_movement(s, sctx(w), popular).ok);
    const std::uint64_t id = winning_movement(s, c, {ps[2], ps[3]});
    s.movements.at(id).organization = 100;
    const sim::ChangeResult weak = sim::found_from_movement(s, sctx(w), id);
    EXPECT_FALSE(weak.ok);
    EXPECT_NE(weak.reason.find("organizzazione"), std::string::npos) << weak.reason;
    s.movements.at(id).organization = 700;
    for (const std::string& p : {ps[2], ps[3]}) s.campaign.provinces.at(p).controller.clear();
    const sim::ChangeResult held = sim::found_from_movement(s, sctx(w), id);
    EXPECT_FALSE(held.ok);
    EXPECT_NE(held.reason.find("controllo"), std::string::npos) << held.reason;
    // One province is not a state.
    EXPECT_FALSE(secede(s, sctx(w), kTag, {ps[0]}).ok);
    EXPECT_EQ(s.campaign.nations.size(), nations);
    EXPECT_EQ(owners(s), before);
}

// 3. An independentist civil war ends with a new state (through the rebellion system, ED-3.2 -> ED-3.3).
TEST(StateFormation, S03_AnIndependentistCivilWarEndsWithANewState) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = rctx(w, true);
    const auto ps = cluster(w, s, kTag, 3);
    const std::uint64_t id = winning_movement(s, c, ps);
    const std::uint64_t war = s.movements.at(id).civil_war;
    s.movements.at(id).strong_months = 99;
    const std::size_t nations = s.campaign.nations.size();
    s.today += 30;
    sim::update_movements(s, c);
    ASSERT_EQ(s.campaign.nations.size(), nations + 1);
    const std::string tag = s.campaign.nations.back().tag;
    for (const std::string& p : ps) EXPECT_EQ(s.campaign.state(p)->owner, tag);
    EXPECT_EQ(s.civil_wars.at(war).status, "ended");
    EXPECT_NE(s.civil_wars.at(war).outcome.find("nasce"), std::string::npos);
    EXPECT_EQ(s.identities.at(tag).origin_civil_war, war);
    EXPECT_TRUE(sim::independence_candidates(s).empty()) << "a state, not an autonomy";
    expect_invariants(s);
}

// 4. A revolution changes the government, no new state.
TEST(StateFormation, S04_ARevolutionChangesTheGovernmentNotTheMap) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext c = rctx(w, true);
    const auto ps = cluster(w, s, kTag, 3);
    const auto before = owners(s);
    const std::size_t nations = s.campaign.nations.size();
    const std::string regime = s.polities.at(kTag).regime;
    const std::uint64_t id = armed_movement(s, c, ps, "political");
    sim::start_civil_war(s, c, id, "prova");
    s.campaign.provinces.at(s.campaign.nation(kTag)->capital).controller = s.movements.at(id).side();
    s.today += 30;
    sim::update_movements(s, c);
    EXPECT_FALSE(s.movements.at(id).active());
    EXPECT_NE(s.polities.at(kTag).regime, regime);
    EXPECT_EQ(s.campaign.nations.size(), nations);
    EXPECT_EQ(owners(s), before);
    EXPECT_TRUE(sim::dynamic_states(s).empty());
}

// 5. An autonomous province does not create a state by itself: not while its autonomy is recent, nor when it is content.
TEST(StateFormation, S05_AnAutonomousRegionIsNotAState) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const auto ps = cluster(w, s, kTag, 3);
    const std::uint64_t id = winning_movement(s, rctx(w, false), ps);  // without the states rules: ED-3.2's autonomy
    s.movements.at(id).strong_months = 99;
    s.today += 30;
    sim::update_movements(s, rctx(w, false));
    ASSERT_EQ(sim::independence_candidates(s).size(), 1u);
    const std::size_t nations = s.campaign.nations.size();
    const sim::StateContext c = sctx(w);
    for (int i = 0; i < 12; ++i) {
        s.today += 30;
        ++s.months_run;
        sim::states_month(s, c);
    }
    EXPECT_EQ(s.campaign.nations.size(), nations) << "autonomy too recent";
    EXPECT_FALSE(sim::can_declare_independence(s, c, id).ok);
    for (const std::string& p : ps) s.discontent[p].value = 50;  // content
    for (int i = 0; i < 24; ++i) {
        s.today += 30;
        ++s.months_run;
        sim::states_month(s, c);
    }
    EXPECT_EQ(s.campaign.nations.size(), nations) << "a content region stays autonomous";
    const sim::ActionResult why = sim::can_declare_independence(s, c, id);
    EXPECT_FALSE(why.ok);
    EXPECT_NE(why.reason.find("sostegno"), std::string::npos) << why.reason;
    // Discontented and autonomous long enough: it declares itself (and the old state, strong, refuses: a war).
    for (const std::string& p : ps) s.discontent[p].value = 600;
    s.today += 30;
    ++s.months_run;
    sim::states_month(s, c);
    ASSERT_EQ(s.campaign.nations.size(), nations + 1);
    const std::string tag = s.campaign.nations.back().tag;
    EXPECT_EQ(s.identities.at(tag).origin, "secession");
    EXPECT_TRUE(sim::at_war(s, tag, kTag) || sim::recognizes(s, kTag, tag)) << "accepted or fought, never ignored";
    EXPECT_FALSE(armies_of(s, tag).empty()) << "a region that declares itself raises its militia";
    expect_invariants(s);
}

// 6. The ID is permanent; 7. never duplicated, never reused.
TEST(StateFormation, S06_S07_PermanentUniqueIds) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::StateContext c = sctx(w);
    std::set<std::string> avoid;
    std::vector<std::string> tags;
    for (int i = 0; i < 4; ++i) {
        const auto ps = cluster(w, s, kTag, 2, avoid);
        ASSERT_EQ(ps.size(), 2u) << i;
        avoid.insert(ps.begin(), ps.end());
        const sim::ChangeResult r = secede(s, c, kTag, ps);
        ASSERT_TRUE(r.ok) << r.reason;
        tags.push_back(r.tag);
    }
    EXPECT_EQ(std::set<std::string>(tags.begin(), tags.end()).size(), tags.size());
    EXPECT_EQ(tags.front(), "N001");
    std::set<std::string> all;
    for (const world::Nation& n : s.campaign.nations) EXPECT_TRUE(all.insert(n.tag).second) << n.tag;
    // A new name, the same id.
    const std::string first = tags.front();
    s.identities.at(first).short_name = "Altro nome";
    EXPECT_TRUE(s.campaign.nation(first));
    // The first ends; the next state takes a new number, never its.
    annex_by_treaty(s, first, kTag);
    ASSERT_TRUE(sim::dissolve_state(s, first, {"prova", "dissolution", {}, {}, {}}).ok);
    const auto ps = cluster(w, s, kTag, 2, avoid);
    const sim::ChangeResult r = secede(s, c, kTag, ps);
    ASSERT_TRUE(r.ok) << r.reason;
    EXPECT_EQ(r.tag, "N005");
    EXPECT_NE(r.tag, first);
    EXPECT_EQ(s.next_state_number, 6u);
    EXPECT_TRUE(s.campaign.nation(first)) << "a dissolved state stays in the registry";
    expect_invariants(s);
}

// 8. A failed founding changes nothing: refused at the check, or failing after the commit (rolled back).
TEST(StateFormation, S08_AFailedFoundingLeavesTheWorldUntouched) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::StateContext c = sctx(w);
    const auto ps = cluster(w, s, kTag, 3);
    const std::uint64_t sum = g->checksum();
    const std::size_t events = s.political_events.size(), log = s.log.size(), nations = s.campaign.nations.size();
    sim::FoundingRequest bad;
    bad.from = kTag;
    bad.provinces = {ps[0], ps[1], s.campaign.nation("VEN")->capital};  // a province of another state
    EXPECT_FALSE(sim::found_state(s, c, bad).ok);
    sim::FoundingRequest q;
    q.from = kTag;
    q.provinces = ps;
    q.cause = "prova";
    q.fail_after_commit_for_tests = true;
    const sim::ChangeResult r = sim::found_state(s, c, q);
    EXPECT_FALSE(r.ok);
    EXPECT_EQ(g->checksum(), sum);
    EXPECT_EQ(s.political_events.size(), events);
    EXPECT_EQ(s.log.size(), log);
    EXPECT_EQ(s.campaign.nations.size(), nations);
    EXPECT_EQ(s.next_state_number, 1u);
    for (const std::string& p : ps) EXPECT_EQ(s.campaign.state(p)->owner, kTag);
}

// --- territories -----------------------------------------------------------------------------------------------------

// 9. The provinces pass to the new owner; 10. the old one keeps the others; 11. controller; 14. history.
TEST(StateFormation, S09_S10_S11_S14_ProvincesPassWithTheirHistory) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const auto ps = cluster(w, s, kTag, 3);
    const std::size_t before = owned_count(s, kTag);
    const auto all = owners(s);
    s.campaign.provinces.at(ps[0]).controller = kTag;  // a stale controller: cleared with the change
    const sim::ChangeResult r = secede(s, sctx(w), kTag, ps);
    ASSERT_TRUE(r.ok) << r.reason;
    for (const std::string& p : ps) {
        EXPECT_EQ(s.campaign.state(p)->owner, r.tag);
        EXPECT_EQ(s.campaign.state(p)->controller, "");
        EXPECT_TRUE(owner_recorded(s, p, kTag, r.tag)) << p;
    }
    EXPECT_EQ(owned_count(s, kTag), before - ps.size());
    for (const auto& [id, o] : all)
        if (std::find(ps.begin(), ps.end(), id) == ps.end()) EXPECT_EQ(s.campaign.state(id)->owner, o) << id;
    const auto former = sim::former_territory(s, r.tag);
    EXPECT_EQ(std::set<std::string>(former.begin(), former.end()), std::set<std::string>(ps.begin(), ps.end()));
    expect_invariants(s);
}

// 12. The new capital is one of its provinces, held by it; 13. the old state takes a new capital.
TEST(StateFormation, S12_S13_CapitalsOfBothStates) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::string old_capital = s.campaign.nation(kTag)->capital;
    std::vector<std::string> ps{old_capital};
    for (const std::string& x : neighbours(w, old_capital))
        if (s.campaign.state(x) && s.campaign.state(x)->owner == kTag) {
            ps.push_back(x);
            break;
        }
    ASSERT_EQ(ps.size(), 2u);
    const sim::ChangeResult r = secede(s, sctx(w), kTag, ps);
    ASSERT_TRUE(r.ok) << r.reason;
    const std::string cap = s.campaign.nation(r.tag)->capital;
    EXPECT_TRUE(std::find(ps.begin(), ps.end(), cap) != ps.end());
    EXPECT_EQ(s.campaign.state(cap)->owner, r.tag);
    const std::string moved = s.campaign.nation(kTag)->capital;
    EXPECT_NE(moved, old_capital);
    ASSERT_FALSE(moved.empty());
    EXPECT_EQ(s.campaign.state(moved)->owner, kTag);
    EXPECT_EQ(events_kind(s, kTag, "capital_moved"), 1u);
    // A capital asked for in an enemy's hands is refused.
    const auto other = cluster(w, s, kTag, 2);
    s.campaign.provinces.at(other[0]).controller = "VEN";
    sim::FoundingRequest q;
    q.from = kTag;
    q.provinces = other;
    q.capital = other[0];
    EXPECT_FALSE(sim::found_state(s, sctx(w), q).ok);
    expect_invariants(s);
}

// 15. Contested provinces are not assigned arbitrarily: they stay with the old state, with a claim of the new one.
TEST(StateFormation, S15_ContestedProvincesStayWithAClaim) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext rc = rctx(w, false);
    const auto ps = cluster(w, s, kTag, 4);
    ASSERT_EQ(ps.size(), 4u);
    const std::uint64_t id = winning_movement(s, rc, ps);
    // The last province is retaken by the state and does not support the movement: contested.
    s.campaign.provinces.at(ps[3]).controller.clear();
    s.discontent[ps[3]].value = 50;
    const sim::FoundingRequest q = sim::request_from_movement(s, sctx(w), s.movements.at(id), "war");
    EXPECT_TRUE(std::find(q.contested.begin(), q.contested.end(), ps[3]) != q.contested.end());
    EXPECT_TRUE(std::find(q.provinces.begin(), q.provinces.end(), ps[3]) == q.provinces.end());
    const sim::ChangeResult r = sim::found_from_movement(s, sctx(w), id);
    ASSERT_TRUE(r.ok) << r.reason;
    EXPECT_EQ(s.campaign.state(ps[3])->owner, kTag);
    const auto& claims = s.campaign.state(ps[3])->claims;
    EXPECT_TRUE(std::find(claims.begin(), claims.end(), r.tag) != claims.end());
    // Asking a province as both taken and contested is refused.
    sim::FoundingRequest both;
    both.from = kTag;
    both.provinces = cluster(w, s, kTag, 2);
    both.contested = {both.provinces[0]};
    EXPECT_FALSE(sim::found_state(s, sctx(w), both).ok);
    expect_invariants(s);
}

// --- armies --------------------------------------------------------------------------------------------------------

// 17. Units not converted are handled (sent home); 19. orders updated; 20. the old state keeps the others; 18. no army
// without an owner.
TEST(StateFormation, S17_S18_S19_S20_ArmiesAfterASecession) {
    NEED_WORLD();
    auto g = make_engine_game(w);  // the armies of 1444 are raised by the engine
    sim::GameState& s = g->state();
    const auto ps = cluster(w, s, kTag, 3);
    auto mine = armies_of(s, kTag);
    ASSERT_FALSE(mine.empty());
    while (mine.size() < 3) {  // three armies: one standing in the new land, one given, one elsewhere
        sim::Army copy = s.armies.at(mine.front());
        copy.id = s.next_army_id++;
        copy.commander = 0;
        for (sim::Regiment& r : copy.regiments) r.id = s.next_regiment_id++;
        s.armies.emplace(copy.id, copy);
        mine.push_back(copy.id);
    }
    sim::Army& inside = s.armies.at(mine[0]);
    inside.province = ps[0];
    inside.order = sim::ArmyOrder{};
    inside.battle = 0;
    sim::Army& given = s.armies.at(mine[1]);
    given.province = ps[1];
    given.battle = 0;
    sim::FoundingRequest q;
    q.from = kTag;
    q.provinces = ps;
    q.cause = "prova";
    q.source = "agreement";
    q.recognized_by_predecessor = true;
    q.armies = {mine[1]};
    const sim::ChangeResult r = sim::found_state(s, sctx(w), q);
    ASSERT_TRUE(r.ok) << r.reason;
    EXPECT_EQ(s.armies.at(mine[0]).owner, kTag) << "an army not given stays with the old state";
    EXPECT_TRUE(s.armies.at(mine[0]).moving()) << "and is sent home from a land no longer its own";
    EXPECT_EQ(s.armies.at(mine[1]).owner, r.tag) << "the army given by the agreement passes";
    EXPECT_FALSE(s.armies.at(mine[1]).moving()) << "with its orders cleared";
    for (std::size_t i = 2; i < mine.size(); ++i) EXPECT_EQ(s.armies.at(mine[i]).owner, kTag);
    for (const auto& [id, a] : s.armies) {
        if (sim::is_rebel_side(a.owner)) continue;
        EXPECT_NE(s.campaign.nation(a.owner), nullptr) << id;
        EXPECT_FALSE(sim::is_dissolved(s, a.owner)) << id;
    }
    expect_invariants(s);
}

// --- dissolution ------------------------------------------------------------------------------------------------------

// 21. A state without land is not dissolved at once; 22. in exile it keeps its identity; 23. dissolved by the rules.
TEST(StateFormation, S21_S22_S23_ExileThenDissolution) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::StateContext c = sctx(w);
    const std::uint64_t leader = free_character(s, kTag);
    ASSERT_NE(leader, 0u);
    const sim::ChangeResult r = secede(s, c, kTag, cluster(w, s, kTag, 2), leader);
    ASSERT_TRUE(r.ok) << r.reason;
    EXPECT_EQ(s.courts.at(r.tag).ruler, leader);
    EXPECT_EQ(s.identities.at(r.tag).name_kind, "generated");
    const std::string name = s.campaign.nation(r.tag)->name;
    s.today += 30;
    annex_by_treaty(s, r.tag, kTag);
    s.today += 1;
    ++s.months_run;
    sim::states_month(s, c);
    EXPECT_FALSE(sim::is_dissolved(s, r.tag));
    EXPECT_EQ(sim::state_status(s, r.tag), "exile");
    EXPECT_EQ(s.campaign.nation(r.tag)->name, name);
    EXPECT_EQ(s.courts.at(r.tag).ruler, leader);
    EXPECT_TRUE(s.polities.count(r.tag));
    EXPECT_EQ(events_kind(s, r.tag, "exile"), 1u);
    // Months pass: still in exile before the rules' term.
    for (int i = 0; i < 60; ++i) {
        s.today += 30;
        ++s.months_run;
        sim::states_month(s, c);
    }
    EXPECT_FALSE(sim::is_dissolved(s, r.tag));
    for (int i = 0; i < 61; ++i) {
        s.today += 30;
        ++s.months_run;
        sim::states_month(s, c);
    }
    EXPECT_TRUE(sim::is_dissolved(s, r.tag)) << "120 months without land and without war";
    EXPECT_EQ(sim::state_status(s, r.tag), "dissolved");
    EXPECT_EQ(s.identities.at(r.tag).successors, std::vector<std::string>{kTag});
    expect_invariants(s);
}

// 23 (without a ruler): a council in a landless state ends sooner.
TEST(StateFormation, S23b_ALandlessCouncilEndsSooner) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::StateContext c = sctx(w);
    const sim::ChangeResult r = secede(s, c, kTag, cluster(w, s, kTag, 2));
    ASSERT_TRUE(r.ok) << r.reason;
    EXPECT_EQ(s.courts.at(r.tag).ruler, 0u);
    EXPECT_EQ(s.polities.at(r.tag).regime, w.rules.states->without_leader);
    annex_by_treaty(s, r.tag, kTag);
    s.today += 1;
    ++s.months_run;
    sim::states_month(s, c);
    EXPECT_EQ(sim::state_status(s, r.tag), "without_territory");
    for (int i = 0; i < 25; ++i) {
        s.today += 30;
        ++s.months_run;
        sim::states_month(s, c);
    }
    EXPECT_TRUE(sim::is_dissolved(s, r.tag));
}

// 24. Successors get distinct ids; 25. continuity assigned correctly; 26. the dissolution keeps the history.
TEST(StateFormation, S24_S25_S26_FragmentationAndContinuity) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::StateContext c = sctx(w);
    // A new state of 6 provinces breaks into 3: nobody continues it.
    const auto ps = cluster(w, s, kTag, 6);
    ASSERT_EQ(ps.size(), 6u);
    const sim::ChangeResult made = secede(s, c, kTag, ps);
    ASSERT_TRUE(made.ok) << made.reason;
    const std::string old = made.tag;
    const std::size_t events_before = s.political_events.size();
    const sim::ChangeResult f = sim::fragment_state(s, c, old, {{ps[0], ps[1]}, {ps[2], ps[3]}, {ps[4], ps[5]}}, -1, "frammentazione di prova");
    ASSERT_TRUE(f.ok) << f.reason;
    ASSERT_EQ(f.tags.size(), 3u);
    EXPECT_EQ(std::set<std::string>(f.tags.begin(), f.tags.end()).size(), 3u);
    for (const std::string& t : f.tags) {
        EXPECT_NE(t, old);
        EXPECT_EQ(s.identities.at(t).continuity, "new");
        EXPECT_EQ(s.identities.at(t).origin, "fragmentation");
        EXPECT_TRUE(std::find(s.identities.at(t).predecessors.begin(), s.identities.at(t).predecessors.end(), old) != s.identities.at(t).predecessors.end());
    }
    EXPECT_TRUE(sim::is_dissolved(s, old));
    const sim::StateIdentity& gone = s.identities.at(old);
    EXPECT_EQ(gone.successors, f.tags);
    EXPECT_FALSE(gone.names.empty()) << "identity kept";
    EXPECT_GE(events_kind(s, old, "state_founded"), 1u) << "its history kept";
    EXPECT_EQ(events_kind(s, old, "state_dissolved"), 1u);
    EXPECT_GT(s.political_events.size(), events_before);
    // With a continuing part: the old state goes on with its tag.
    const auto rest = cluster(w, s, kTag, 4, std::set<std::string>(ps.begin(), ps.end()));
    ASSERT_EQ(rest.size(), 4u);
    const sim::ChangeResult two = secede(s, c, kTag, rest);
    ASSERT_TRUE(two.ok);
    const sim::ChangeResult g2 = sim::fragment_state(s, c, two.tag, {{rest[0], rest[1]}, {rest[2], rest[3]}}, 0, "secessione di prova");
    ASSERT_TRUE(g2.ok) << g2.reason;
    EXPECT_FALSE(sim::is_dissolved(s, two.tag));
    EXPECT_EQ(g2.tags.size(), 1u);
    // Continuity handed to a successor at a dissolution.
    const std::string heir = f.tags[0];
    annex_by_treaty(s, f.tags[1], f.tags[0]);
    sim::DissolutionSpec d;
    d.cause = "prova";
    d.successors = {heir};
    d.continuity_to = heir;
    ASSERT_TRUE(sim::dissolve_state(s, f.tags[1], d).ok);
    EXPECT_EQ(s.identities.at(heir).continuity, "continuing");
    EXPECT_EQ(s.identities.at(heir).continuity_of, f.tags[1]);
    expect_invariants(s);
}

// 27. A dissolved state is not treated as active: no diplomacy, no founding from it, no institutions running.
TEST(StateFormation, S27_ADissolvedStateIsNotActive) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::StateContext c = sctx(w);
    const auto ps = cluster(w, s, kTag, 2);
    const sim::ChangeResult r = secede(s, c, kTag, ps);
    ASSERT_TRUE(r.ok);
    annex_by_treaty(s, r.tag, kTag);
    ASSERT_TRUE(sim::dissolve_state(s, r.tag, {"prova", "dissolution", {kTag}, {}, {}}).ok);
    EXPECT_TRUE(sim::is_dissolved(s, r.tag));
    EXPECT_FALSE(sim::can_propose_alliance(s, *w.rules.diplomacy, w.graph.get(), "ARA", r.tag).ok);
    EXPECT_FALSE(sim::dissolve_state(s, r.tag, {"ancora", "dissolution", {}, {}, {}}).ok);
    sim::FoundingRequest q;
    q.from = r.tag;
    q.provinces = ps;
    EXPECT_FALSE(sim::found_state(s, c, q).ok);
    const std::int64_t legitimacy = s.polities.at(r.tag).legitimacy;
    g->advance(31);
    EXPECT_EQ(s.polities.at(r.tag).legitimacy, legitimacy) << "its institutions no longer run";
    for (const world::Relation& x : s.campaign.relations) EXPECT_TRUE(x.a != r.tag && x.b != r.tag);
    const auto archive = sim::dissolved_states(s);
    EXPECT_TRUE(std::find(archive.begin(), archive.end(), r.tag) != archive.end());
    expect_invariants(s);
}

// 28. A restoration never reuses the old id: a new tag, the old name, continuity "restored".
TEST(StateFormation, S28_RestorationTakesANewId) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::StateContext c = sctx(w);
    const auto ps = cluster(w, s, kTag, 3);
    const sim::ChangeResult r = secede(s, c, kTag, ps);
    ASSERT_TRUE(r.ok);
    const std::string name = s.campaign.nation(r.tag)->name;
    s.today += 30;
    annex_by_treaty(s, r.tag, kTag);
    ASSERT_TRUE(sim::dissolve_state(s, r.tag, {"prova", "dissolution", {kTag}, {}, {}}).ok);
    EXPECT_FALSE(sim::can_restore(s, c, r.tag, cluster(w, s, kTag, 2, std::set<std::string>(ps.begin(), ps.end()))).ok) << "not its land";
    s.today += 30;
    const sim::ChangeResult back = sim::restore_state(s, c, r.tag, kTag, ps, "restaurazione di prova", "agreement");
    ASSERT_TRUE(back.ok) << back.reason;
    EXPECT_NE(back.tag, r.tag);
    EXPECT_EQ(s.campaign.nation(back.tag)->name, name);
    const sim::StateIdentity& nid = s.identities.at(back.tag);
    EXPECT_EQ(nid.continuity, "restored");
    EXPECT_EQ(nid.continuity_of, r.tag);
    EXPECT_EQ(nid.origin, "restoration");
    EXPECT_TRUE(sim::is_dissolved(s, r.tag)) << "the old one stays dissolved: history is not rewritten";
    EXPECT_TRUE(std::find(s.identities.at(r.tag).successors.begin(), s.identities.at(r.tag).successors.end(), back.tag) != s.identities.at(r.tag).successors.end());
    EXPECT_EQ(events_kind(s, back.tag, "restoration"), 1u);
    expect_invariants(s);
}

// --- unification -------------------------------------------------------------------------------------------------------

// 29. Two states unify; 31. provinces assigned once; 32. a valid capital and government; 33. armies and diplomacy.
TEST(StateFormation, S29_S31_S32_S33_TwoStatesUnify) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::StateContext c = sctx(w);
    const auto pa = cluster(w, s, kTag, 3);
    const sim::ChangeResult a = secede(s, c, kTag, pa);
    ASSERT_TRUE(a.ok);
    const auto pb = cluster(w, s, kTag, 3, std::set<std::string>(pa.begin(), pa.end()));
    ASSERT_EQ(pb.size(), 3u);
    const sim::ChangeResult b = secede(s, c, kTag, pb, free_character(s, kTag));
    ASSERT_TRUE(b.ok);
    EXPECT_FALSE(sim::can_unify(s, c, a.tag, b.tag, "new").ok) << "no tie between them";
    s.campaign.relations.push_back({"personal_union", b.tag, a.tag, "", "game", "", "prova"});
    s.truces.push_back({b.tag, "ARA", s.today + 900});
    const auto armies_b = armies_of(s, b.tag);
    const std::size_t total = pa.size() + pb.size();
    const sim::ChangeResult u = sim::unify_states(s, c, a.tag, b.tag, "new", "unione di prova");
    ASSERT_TRUE(u.ok) << u.reason;
    EXPECT_NE(u.tag, a.tag);
    EXPECT_NE(u.tag, b.tag);
    EXPECT_EQ(owned_count(s, u.tag), total);
    EXPECT_EQ(owned_count(s, a.tag) + owned_count(s, b.tag), 0u);
    std::map<std::string, int> seen;
    for (const auto& [id, p] : s.campaign.provinces) ++seen[id];
    for (const auto& [id, n] : seen) EXPECT_EQ(n, 1);
    EXPECT_TRUE(sim::is_dissolved(s, a.tag));
    EXPECT_TRUE(sim::is_dissolved(s, b.tag));
    const sim::StateIdentity& nid = s.identities.at(u.tag);
    EXPECT_EQ(nid.origin, "unification");
    EXPECT_EQ((std::vector<std::string>{std::min(a.tag, b.tag), std::max(a.tag, b.tag)}), nid.predecessors);
    const std::string cap = s.campaign.nation(u.tag)->capital;
    ASSERT_FALSE(cap.empty());
    EXPECT_EQ(s.campaign.state(cap)->owner, u.tag);
    EXPECT_TRUE(s.courts.count(u.tag));
    EXPECT_TRUE(s.polities.count(u.tag));
    EXPECT_FALSE(s.polities.at(u.tag).regime.empty());
    for (const std::uint64_t x : armies_b) EXPECT_EQ(s.armies.at(x).owner, u.tag);
    for (const world::Relation& x : s.campaign.relations) EXPECT_TRUE(x.a != b.tag && x.b != b.tag && x.a != a.tag && x.b != a.tag);
    for (const sim::Truce& t : s.truces) EXPECT_TRUE(t.a != b.tag && t.b != b.tag);
    EXPECT_EQ(events_kind(s, u.tag, "unification"), 1u);
    expect_invariants(s);
}

// 29 (merge): one state joins the other, which goes on with its id.
TEST(StateFormation, S29b_AStateJoinsAnother) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::StateContext c = sctx(w);
    const auto pa = cluster(w, s, kTag, 2);
    const sim::ChangeResult a = secede(s, c, kTag, pa);
    const auto pb = cluster(w, s, kTag, 2, std::set<std::string>(pa.begin(), pa.end()));
    const sim::ChangeResult b = secede(s, c, kTag, pb);
    ASSERT_TRUE(a.ok && b.ok);
    s.campaign.relations.push_back({"vassal", b.tag, a.tag, "", "game", "", "prova"});
    const sim::ChangeResult u = sim::unify_states(s, c, a.tag, b.tag, "merge", "unione di prova");
    ASSERT_TRUE(u.ok) << u.reason;
    EXPECT_EQ(u.tag, a.tag);
    EXPECT_FALSE(sim::is_dissolved(s, a.tag));
    EXPECT_TRUE(sim::is_dissolved(s, b.tag));
    EXPECT_EQ(s.identities.at(b.tag).absorbed_by, a.tag);
    EXPECT_EQ(owned_count(s, a.tag), 4u);
    expect_invariants(s);
}

// ED-3.9: the money of a state that joins another of a different currency is converted, not added as it is.
TEST(StateFormation, S29c_AUnionConvertsTheTreasuryOfAnotherCurrency) {
    NEED_WORLD();
    auto g = make_game(w);
    ASSERT_TRUE(w.rules.currencies);
    sim::install_currencies(*g, *w.rules.currencies);  // this fixture installs only some systems
    sim::GameState& s = g->state();
    const sim::StateContext c = sctx(w);
    const auto pa = cluster(w, s, kTag, 2);
    const sim::ChangeResult a = secede(s, c, kTag, pa);
    const auto pb = cluster(w, s, kTag, 2, std::set<std::string>(pa.begin(), pa.end()));
    const sim::ChangeResult b = secede(s, c, kTag, pb);
    ASSERT_TRUE(a.ok && b.ok);
    const sim::Currency* mine = sim::currency_of(s, a.tag);
    ASSERT_NE(mine, nullptr) << "the engine installs the currencies";
    std::string other;
    for (const auto& [id, cur] : s.currencies)
        if (other.empty() && cur.rate_micro != mine->rate_micro) other = id;
    ASSERT_FALSE(other.empty());
    s.countries.at(b.tag).currency = other;
    s.countries.at(a.tag).treasury = 1'000'000;
    s.countries.at(b.tag).treasury = 2'000'000;
    const sim::Money expected = 1'000'000 + sim::to_national(s, a.tag, sim::to_account(s, b.tag, 2'000'000));
    ASSERT_NE(expected, 3'000'000) << "the two currencies are worth differently";
    s.campaign.relations.push_back({"vassal", b.tag, a.tag, "", "game", "", "prova"});
    const sim::ChangeResult u = sim::unify_states(s, c, a.tag, b.tag, "merge", "unione di prova");
    ASSERT_TRUE(u.ok) << u.reason;
    EXPECT_EQ(s.countries.at(a.tag).treasury, expected);
    EXPECT_EQ(s.countries.at(b.tag).treasury, 0);
}

// Phase 4.1: with one currency the treasury passes whole, even when that currency is not worth 1 unit of account.
TEST(StateFormation, S29d_AUnionInTheSameCurrencyKeepsTheTreasuryToTheUnit) {
    NEED_WORLD();
    auto g = make_game(w);
    ASSERT_TRUE(w.rules.currencies);
    sim::install_currencies(*g, *w.rules.currencies);
    sim::GameState& s = g->state();
    const sim::StateContext c = sctx(w);
    const auto pa = cluster(w, s, kTag, 2);
    const sim::ChangeResult a = secede(s, c, kTag, pa);
    const auto pb = cluster(w, s, kTag, 2, std::set<std::string>(pa.begin(), pa.end()));
    const sim::ChangeResult b = secede(s, c, kTag, pb);
    ASSERT_TRUE(a.ok && b.ok);
    std::string odd;  // a currency whose rate makes the round trip through the unit of account lossy
    for (const auto& [id, cur] : s.currencies)
        if (odd.empty() && cur.rate_micro != 1'000'000) odd = id;
    ASSERT_FALSE(odd.empty());
    s.countries.at(a.tag).currency = odd;
    s.countries.at(b.tag).currency = odd;
    s.countries.at(a.tag).treasury = 1'000'001;
    s.countries.at(b.tag).treasury = 2'000'003;
    s.campaign.relations.push_back({"vassal", b.tag, a.tag, "", "game", "", "prova"});
    const sim::ChangeResult u = sim::unify_states(s, c, a.tag, b.tag, "merge", "unione di prova");
    ASSERT_TRUE(u.ok) << u.reason;
    EXPECT_EQ(s.countries.at(a.tag).treasury, 3'000'004);
}

// ED-3.9: a state born in play and its capital take the names of the world map, not the province ids in words.
TEST(StateFormation, S12b_ANewStateIsNamedFromTheMap) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    {  // what install_engine_systems does (this fixture installs only some systems)
        auto names = std::make_shared<std::unordered_map<std::string, std::string>>();
        for (const world::ProvinceRecord& p : w.map->provinces)
            if (!p.id.empty() && !p.name.empty()) names->emplace(p.id, p.name);
        s.place_names = std::move(names);
    }
    const auto ps = cluster(w, s, kTag, 2);
    const sim::ChangeResult r = secede(s, sctx(w), kTag, ps);
    ASSERT_TRUE(r.ok) << r.reason;
    const world::Nation* n = s.campaign.nation(r.tag);
    const std::string& map_name = s.place_names->at(n->capital);
    ASSERT_NE(map_name, n->capital);
    EXPECT_EQ(n->capital_name, map_name);
    std::string words = n->capital;  // what the name was before: "esp_navarra" -> "Esp Navarra"
    for (std::size_t i = 0; i < words.size(); ++i) {
        if (words[i] == '_') words[i] = ' ';
        if ((i == 0 || words[i - 1] == ' ') && words[i] >= 'a' && words[i] <= 'z') words[i] = static_cast<char>(words[i] - 'a' + 'A');
    }
    if (words != map_name) EXPECT_EQ(n->name.find(words), std::string::npos) << n->name << " is named from the id " << n->capital;
}

// 30. An annexation is not a unification: the annexed state loses its land, is not merged, is not dissolved at once.
TEST(StateFormation, S30_AnnexationIsNotUnification) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::StateContext c = sctx(w);
    const sim::ChangeResult r = secede(s, c, kTag, cluster(w, s, kTag, 2), free_character(s, kTag));
    ASSERT_TRUE(r.ok);
    s.today += 30;
    annex_by_treaty(s, r.tag, kTag);
    s.today += 1;
    ++s.months_run;
    sim::states_month(s, c);
    EXPECT_EQ(events_kind(s, r.tag, "annexation"), 1u);
    EXPECT_EQ(events_kind(s, r.tag, "unification"), 0u);
    EXPECT_EQ(events_kind(s, kTag, "unification"), 0u);
    EXPECT_FALSE(sim::is_dissolved(s, r.tag));
    EXPECT_TRUE(s.identities.at(r.tag).absorbed_by.empty());
    EXPECT_EQ(sim::state_status(s, r.tag), "exile");
}

// --- diplomacy and AI ------------------------------------------------------------------------------------------------

// 34. A new state enters diplomacy; 35. it may not be recognised; 36. recognition can change; 37. no dissolved references.
TEST(StateFormation, S34_S35_S36_S37_RecognitionAndWars) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::StateContext c = sctx(w);
    const sim::ChangeResult r = secede(s, c, kTag, cluster(w, s, kTag, 3), 0, true);  // the old state refuses: war
    ASSERT_TRUE(r.ok) << r.reason;
    EXPECT_TRUE(sim::at_war(s, r.tag, kTag));
    EXPECT_FALSE(sim::recognizes(s, kTag, r.tag));
    EXPECT_TRUE(s.identities.at(r.tag).recognized_by.empty());
    bool record = false;
    for (const sim::WarRecord& x : s.war_records) record = record || ((x.a == r.tag && x.b == kTag) || (x.a == kTag && x.b == r.tag));
    EXPECT_TRUE(record) << "a war of independence, with its record";
    // Not recognised by a third state: no alliance with it.
    const auto refused = sim::can_propose_alliance(s, *w.rules.diplomacy, w.graph.get(), "ARA", r.tag);
    EXPECT_FALSE(refused.ok);
    // The neighbours judge after the wait; the old state at war refuses.
    for (int i = 0; i < 7; ++i) {
        s.today += 30;
        ++s.months_run;
        sim::states_month(s, c);
    }
    const sim::StateIdentity& nid = s.identities.at(r.tag);
    EXPECT_FALSE(nid.recognized_by.empty() && nid.refused_by.size() <= 1) << "states in contact judged it";
    EXPECT_TRUE(std::binary_search(nid.refused_by.begin(), nid.refused_by.end(), kTag));
    // 36: recognition changes, both ways, recorded.
    sim::set_recognition(s, "ARA", r.tag, true, "prova");
    EXPECT_TRUE(sim::recognizes(s, "ARA", r.tag));
    sim::set_recognition(s, "ARA", r.tag, false, "prova");
    EXPECT_FALSE(sim::recognizes(s, "ARA", r.tag));
    EXPECT_GE(events_kind(s, r.tag, "recognition"), 1u);
    EXPECT_GE(events_kind(s, r.tag, "recognition_refused"), 1u);
    // 34: once recognised both ways, it is a partner like any other (the recognition gate is gone).
    sim::set_recognition(s, "ARA", r.tag, true, "prova");
    const auto now = sim::can_propose_alliance(s, *w.rules.diplomacy, w.graph.get(), "ARA", r.tag);
    EXPECT_EQ(now.reason.find("riconosc"), std::string::npos) << now.reason;
    // 37: the state ends while at war: no war, record or relation points to it any more.
    annex_by_treaty(s, r.tag, kTag);
    ASSERT_TRUE(sim::dissolve_state(s, r.tag, {"prova", "dissolution", {kTag}, {}, {}}).ok);
    for (const world::Relation& x : s.campaign.relations) EXPECT_TRUE(x.a != r.tag && x.b != r.tag) << x.type;
    for (const sim::WarRecord& x : s.war_records) EXPECT_TRUE(x.a != r.tag && x.b != r.tag);
    EXPECT_FALSE(sim::at_war(s, r.tag, kTag));
    expect_invariants(s);
}

// 36 (peace): the old state recognises once a truce stands.
TEST(StateFormation, S36b_ThePredecessorRecognisesAfterPeace) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::StateContext c = sctx(w);
    const sim::ChangeResult r = secede(s, c, kTag, cluster(w, s, kTag, 3), 0, true);
    ASSERT_TRUE(r.ok);
    ASSERT_TRUE(sim::make_peace(s, r.tag, kTag, false).ok);
    if (!sim::truce_between(s, r.tag, kTag)) s.truces.push_back({r.tag, kTag, s.today + 1800});
    for (int i = 0; i < 13; ++i) {
        s.today += 30;
        ++s.months_run;
        sim::states_month(s, c);
    }
    EXPECT_TRUE(sim::recognizes(s, kTag, r.tag));
}

// 38. The AI governs the new state; 39. successors decide on their own. The whole engine, a year.
TEST(StateFormation, S38_S39_TheAiGovernsNewStates) {
    NEED_WORLD();
    auto g = make_engine_game(w);
    sim::GameState& s = g->state();
    const sim::StateContext c = sctx(w);
    const auto ps = cluster(w, s, kTag, 6);
    ASSERT_EQ(ps.size(), 6u);
    const sim::ChangeResult made = secede(s, c, kTag, ps);
    ASSERT_TRUE(made.ok);
    const sim::ChangeResult f = sim::fragment_state(s, c, made.tag, {{ps[0], ps[1], ps[2]}, {ps[3], ps[4], ps[5]}}, -1, "frammentazione di prova");
    ASSERT_TRUE(f.ok) << f.reason;
    for (const std::string& t : f.tags) s.countries.at(t).treasury += 500000;  // enough to act
    g->advance(365);
    for (const std::string& t : f.tags) {
        EXPECT_FALSE(sim::is_dissolved(s, t));
        EXPECT_FALSE(s.countries.at(t).history.empty()) << t << ": its economy runs";
        std::size_t acts = 0;
        for (const sim::LogEntry& e : s.log) acts += e.subject == t ? 1 : 0;
        EXPECT_GT(acts, 0u) << t << ": the rules act for it";
    }
    EXPECT_NE(s.countries.at(f.tags[0]).treasury, s.countries.at(f.tags[1]).treasury) << "two states, two accounts";
    for (const std::string& t : f.tags) {
        EXPECT_TRUE(s.courts.count(t)) << t << ": its own court";
        EXPECT_TRUE(s.polities.count(t)) << t << ": its own institutions";
    }
    expect_invariants(s);
}

// --- UI and persistence -------------------------------------------------------------------------------------------------

// 40. The map shows the new borders; 41. the new state is selectable; 42. dissolved states are in the archive.
TEST(StateFormation, S40_S41_S42_MapSelectionArchive) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::StateContext c = sctx(w);
    const auto ps = cluster(w, s, kTag, 2);
    const sim::ChangeResult r = secede(s, c, kTag, ps);
    ASSERT_TRUE(r.ok);
    std::uint32_t index = 0;
    bool found = false;
    for (std::uint32_t i = 0; i < w.map->provinces.size(); ++i)
        if (w.map->provinces[i].id == ps[0]) {
            index = i;
            found = true;
        }
    ASSERT_TRUE(found);
    const auto colours = game::political_colors(*w.map, &s.campaign);
    const game::Rgba col = colours.at(w.map->provinces[index].feature);
    const auto& nc = s.campaign.nation(r.tag)->color;
    EXPECT_EQ(col[0], nc[0]);
    EXPECT_EQ(col[1], nc[1]);
    EXPECT_EQ(col[2], nc[2]);
    game::StateSelection sel;
    sel.province = index;
    sel.open = true;
    game::refresh_selection(sel, s.campaign, *w.map);
    EXPECT_EQ(sel.owner, r.tag);
    game::StateCard card = game::build_state_card(s.campaign, *w.map, nullptr, sel);
    EXPECT_TRUE(card.is_state);
    EXPECT_EQ(card.tag, r.tag);
    game::add_state_history_tab(card, s, &c, s.player);
    ASSERT_FALSE(card.tabs.empty());
    const game::CardTab& tab = card.tabs.back();
    EXPECT_EQ(tab.title, "Stato");
    bool recognise = false;
    for (const game::CardAction& a : tab.actions) recognise = recognise || a.id == "stf:recognize:" + r.tag;
    EXPECT_TRUE(recognise) << "the player decides on a new state";
    // The archive.
    const auto ps2 = cluster(w, s, kTag, 2, std::set<std::string>(ps.begin(), ps.end()));
    const sim::ChangeResult r2 = secede(s, c, kTag, ps2);
    ASSERT_TRUE(r2.ok);
    annex_by_treaty(s, r2.tag, kTag);
    ASSERT_TRUE(sim::dissolve_state(s, r2.tag, {"prova", "dissolution", {kTag}, {}, {}}).ok);
    game::StateCard again = game::build_state_card(s.campaign, *w.map, nullptr, sel);
    game::add_state_history_tab(again, s, &c, s.player);
    bool archived = false;
    for (const game::CardSection& sec : again.tabs.back().sections)
        if (sec.title == "Archivio degli Stati dissolti")
            for (const game::CardRow& row : sec.rows) archived = archived || row.label == s.campaign.nation(r2.tag)->name;
    EXPECT_TRUE(archived);
    // A dissolved state owns nothing: no click selects it.
    for (const auto& [id, p] : s.campaign.provinces) EXPECT_NE(p.owner, r2.tag);
    // The player's action on the tab works.
    EXPECT_TRUE(game::run_state_action(s, c, s.player, "stf:recognize:" + r.tag).ok);
    EXPECT_TRUE(sim::recognizes(s, s.player, r.tag));
    EXPECT_FALSE(game::run_state_action(s, c, s.player, "stf:recognize:" + r2.tag).ok) << "not on a dissolved state";
}

// 43. Founding and dissolution are notified (the journal of the world).
TEST(StateFormation, S43_Notifications) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::StateContext c = sctx(w);
    const std::size_t from = s.log.size();
    const sim::ChangeResult r = secede(s, c, kTag, cluster(w, s, kTag, 2));
    ASSERT_TRUE(r.ok);
    annex_by_treaty(s, r.tag, kTag);
    ASSERT_TRUE(sim::dissolve_state(s, r.tag, {"prova", "dissolution", {kTag}, {}, {}}).ok);
    std::set<std::string> kinds;
    for (const sim::Notice& n : sim::notices(s, from)) kinds.insert(n.kind);
    EXPECT_TRUE(kinds.count("state_founded"));
    EXPECT_TRUE(kinds.count("state_dissolved"));
}

// 44. A save keeps the dynamic states; 45. loading rebuilds their relations; 46. the reloaded game stays deterministic.
TEST(StateFormation, S44_S45_S46_DynamicStatesSurviveASave) {
    NEED_WORLD();
    auto g = make_engine_game(w);
    sim::GameState& s = g->state();
    const sim::StateContext c = sctx(w);
    const auto ps = cluster(w, s, kTag, 3);
    const sim::ChangeResult r = secede(s, c, kTag, ps, 0, true);
    ASSERT_TRUE(r.ok) << r.reason;
    const auto ps2 = cluster(w, s, kTag, 2, std::set<std::string>(ps.begin(), ps.end()));
    const sim::ChangeResult r2 = secede(s, c, kTag, ps2);
    ASSERT_TRUE(r2.ok);
    annex_by_treaty(s, r2.tag, kTag);
    ASSERT_TRUE(sim::dissolve_state(s, r2.tag, {"prova", "dissolution", {kTag}, {}, {}}).ok);
    sim::set_recognition(s, "ARA", r.tag, true, "prova");
    g->advance(40);
    const auto dir = test::temp_dir("state_formation_save");
    fs::remove_all(dir);
    fs::create_directories(dir);
    std::string error;
    sim::SaveMeta meta;
    meta.name = "ED-3.3";
    ASSERT_TRUE(sim::write_save(*g, meta, dir / "a.json", error)) << error;
    std::vector<std::string> warnings;
    auto b = sim::load_save(dir / "a.json", kRepo, error, warnings);
    ASSERT_TRUE(b.has_value()) << error;
    const sim::GameState& y = b->state();
    ASSERT_NE(y.campaign.nation(r.tag), nullptr);
    ASSERT_NE(y.campaign.nation(r2.tag), nullptr);
    EXPECT_EQ(y.campaign.nation(r.tag)->name, s.campaign.nation(r.tag)->name);
    EXPECT_EQ(y.campaign.nation(r.tag)->color, s.campaign.nation(r.tag)->color);
    EXPECT_EQ(y.campaign.nation(r.tag)->capital, s.campaign.nation(r.tag)->capital);
    const sim::StateIdentity& a1 = s.identities.at(r.tag);
    const sim::StateIdentity& b1 = y.identities.at(r.tag);
    EXPECT_TRUE(b1.dynamic);
    EXPECT_EQ(b1.founded, a1.founded);
    EXPECT_EQ(b1.origin, a1.origin);
    EXPECT_EQ(b1.predecessors, a1.predecessors);
    EXPECT_EQ(b1.recognized_by, a1.recognized_by);
    EXPECT_EQ(b1.refused_by, a1.refused_by);
    EXPECT_EQ(b1.name_kind, a1.name_kind);
    EXPECT_EQ(b1.emblem_kind, a1.emblem_kind);
    EXPECT_TRUE(sim::is_dissolved(y, r2.tag));
    EXPECT_EQ(y.identities.at(r2.tag).successors, s.identities.at(r2.tag).successors);
    EXPECT_EQ(y.identities.at(kTag).successors, s.identities.at(kTag).successors);
    EXPECT_EQ(y.next_state_number, s.next_state_number);
    EXPECT_TRUE(sim::at_war(y, r.tag, kTag));
    EXPECT_EQ(y.war_records.size(), s.war_records.size());
    for (const std::string& p : ps) EXPECT_EQ(y.campaign.state(p)->owner, r.tag);
    ASSERT_EQ(y.political_events.size(), s.political_events.size());
    EXPECT_EQ(y.political_events.back().predecessor, s.political_events.back().predecessor);
    EXPECT_EQ(y.political_events.back().successors, s.political_events.back().successors);
    EXPECT_EQ(b->checksum(), g->checksum());
    expect_invariants(y);
    // 46: both go on the same way.
    sim::install_core_rules(*b);
    (void)sim::install_engine_systems(*b, const_cast<World&>(w).rules, &*w.map, w.graph);
    g->advance(120);
    b->advance(120);
    EXPECT_EQ(b->checksum(), g->checksum());
    EXPECT_EQ(b->state().political_events.size(), g->state().political_events.size());
    fs::remove_all(dir);
}

// 44 (migration): a save of format 29 loads, with no dynamic state.
TEST(StateFormation, S44b_AFormat29SaveLoads) {
    NEED_WORLD();
    auto g = make_game(w);
    const auto dir = test::temp_dir("state_formation_old");
    fs::remove_all(dir);
    fs::create_directories(dir);
    std::string error;
    ASSERT_TRUE(sim::write_save(*g, {}, dir / "a.json", error)) << error;
    nlohmann::json old;
    {
        std::ifstream in(dir / "a.json");
        in >> old;
    }
    old["meta"]["format"] = 29;
    test::reseal_save(old);
    {
        std::ofstream out(dir / "old.json");
        out << old.dump();
    }
    sim::SaveMeta read;
    std::vector<std::string> warnings;
    auto o = sim::load_save(dir / "old.json", kRepo, error, warnings, &read);
    ASSERT_TRUE(o.has_value()) << error;
    EXPECT_EQ(read.migrated_from, 29);
    EXPECT_TRUE(sim::dynamic_states(o->state()).empty());
    EXPECT_EQ(o->checksum(), g->checksum());
    fs::remove_all(dir);
}

// 47. The chronology keeps the whole transformation: movement -> insurrection -> civil war -> state.
TEST(StateFormation, S47_TheChronologyKeepsTheWholePath) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const auto ps = cluster(w, s, kTag, 3);
    const std::uint64_t id = winning_movement(s, rctx(w, false), ps);
    const sim::ChangeResult r = sim::found_from_movement(s, sctx(w), id);
    ASSERT_TRUE(r.ok) << r.reason;
    std::vector<std::string> kinds;
    for (const sim::PoliticalEvent* e : sim::state_chronicle(s, r.tag)) kinds.push_back(e->kind);
    auto at = [&](const std::string& k) { return std::find(kinds.begin(), kinds.end(), k) - kinds.begin(); };
    for (const char* k : {"movement_founded", "insurrection", "civil_war", "state_founded", "independence"})
        EXPECT_NE(at(k), static_cast<std::ptrdiff_t>(kinds.size())) << k;
    EXPECT_LT(at("movement_founded"), at("state_founded"));
    EXPECT_LT(at("civil_war"), at("state_founded"));
    for (const sim::PoliticalEvent* e : sim::state_chronicle(s, r.tag))
        if (e->kind == "state_founded") {
            EXPECT_EQ(e->predecessor, kTag);
            EXPECT_EQ(e->movement, id);
            EXPECT_FALSE(e->provinces.empty());
            EXPECT_FALSE(e->capital_after.empty());
        }
}

// 48. The invariants hold after a complex sequence: secession, war, fragmentation, union, annexation, dissolution, restoration.
TEST(StateFormation, S48_InvariantsAfterAComplexSequence) {
    NEED_WORLD();
    auto g = make_engine_game(w);
    sim::GameState& s = g->state();
    const sim::StateContext c = sctx(w);
    std::set<std::string> used;
    auto take = [&](std::size_t n) {
        auto ps = cluster(w, s, kTag, n, used);
        used.insert(ps.begin(), ps.end());
        return ps;
    };
    const auto p1 = take(4);
    const sim::ChangeResult a = secede(s, c, kTag, p1, 0, true);
    ASSERT_TRUE(a.ok) << a.reason;
    expect_invariants(s);
    g->advance(60);
    const sim::ChangeResult f = sim::fragment_state(s, c, a.tag, {{p1[0], p1[1]}, {p1[2], p1[3]}}, -1, "crollo");
    ASSERT_TRUE(f.ok) << f.reason;
    expect_invariants(s);
    s.campaign.relations.push_back({"personal_union", f.tags[1], f.tags[0], "", "game", "", "prova"});
    const sim::ChangeResult u = sim::unify_states(s, c, f.tags[0], f.tags[1], "merge", "riunificazione");
    ASSERT_TRUE(u.ok) << u.reason;
    expect_invariants(s);
    g->advance(60);
    const auto p2 = take(3);
    const sim::ChangeResult b = secede(s, c, kTag, p2, free_character(s, kTag));
    ASSERT_TRUE(b.ok) << b.reason;
    annex_by_treaty(s, b.tag, kTag);
    g->advance(31);
    EXPECT_EQ(sim::state_status(s, b.tag), "exile");
    expect_invariants(s);
    annex_by_treaty(s, u.tag, kTag);
    ASSERT_TRUE(sim::dissolve_state(s, u.tag, {"fine", "dissolution", {kTag}, {}, {}}).ok);
    expect_invariants(s);
    const sim::ChangeResult back = sim::restore_state(s, c, u.tag, kTag, {p1[0], p1[1]}, "restaurazione", "agreement");
    ASSERT_TRUE(back.ok) << back.reason;
    expect_invariants(s);
    g->advance(90);
    expect_invariants(s);
    std::set<std::string> tags;
    for (const world::Nation& n : s.campaign.nations) EXPECT_TRUE(tags.insert(n.tag).second);
    EXPECT_EQ(sim::dynamic_states(s).size(), 5u);  // secession, 2 fragments, the exile, the restoration (the merge founds none)
}


// Nothing changes where nothing is born: an ordinary year of the whole engine with the system "states" and without it
// gives the same world (the capitals of the 1444 data outside their state are left as they are).
TEST(StateFormation, AnOrdinaryYearIsTheSameWithTheSystem) {
    NEED_WORLD();
    auto with = make_engine_game(w);
    World without_rules = w;
    without_rules.rules.states.reset();
    geo::IssueLog log;
    auto camp = world::load_campaign(kRepo / "data/campaigns/world_1444/campaign.json", log);
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    setup.seed = 1444;
    auto without = std::make_unique<sim::Simulation>(std::move(*camp), setup);
    sim::install_core_rules(*without);
    sim::schedule_documented_events(*without);
    (void)sim::install_engine_systems(*without, without_rules.rules, &*w.map, w.graph);
    with->advance(365);
    without->advance(365);
    EXPECT_TRUE(sim::dynamic_states(with->state()).empty());
    EXPECT_EQ(events_kind(with->state(), "BAH", "capital_moved"), 0u);
    EXPECT_EQ(with->checksum(), without->checksum());
}


// 5 (the path a real game takes): the government compromises, the region keeps its autonomy, the movement dissolves
// later. The region is still autonomous (ED-3.2's list of candidates, which reads the movement's outcome, no longer has
// it) and, discontented long enough, declares its independence.
TEST(StateFormation, S05b_AnAutonomyOutlivesItsMovement) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext rc = rctx(w, true);
    const auto ps = cluster(w, s, kTag, 3);
    const std::uint64_t id = armed_movement(s, rc, ps, "independence");
    for (const std::uint64_t a : armies_of(s, s.movements.at(id).side())) s.armies.erase(a);
    for (const std::string& p : ps) s.discontent[p].autonomy = s.today;  // the compromise of ED-3.2
    sim::RebelMovement& m = s.movements.at(id);
    m.stage = "ended";
    m.ended = s.today;
    m.outcome = "sciolto: il malcontento si è spento";
    EXPECT_TRUE(sim::independence_candidates(s).empty());
    ASSERT_EQ(sim::autonomous_regions(s).size(), 1u);
    const sim::StateContext c = sctx(w);
    const std::size_t nations = s.campaign.nations.size();
    for (int i = 0; i < 25; ++i) {
        for (const std::string& p : ps) s.discontent[p].value = 500;
        s.today += 30;
        ++s.months_run;
        sim::states_month(s, c);
    }
    ASSERT_EQ(s.campaign.nations.size(), nations + 1);
    EXPECT_EQ(s.identities.at(s.campaign.nations.back().tag).origin_movement, id);
    EXPECT_TRUE(sim::autonomous_regions(s).empty()) << "a region declares once";
    expect_invariants(s);
}

// --- ED-3.2B (docs/reports/phase-ed-3.2b/ED_3_2B_REPORT.md): the calibration of the independence chain -----------------

TEST(RebellionCalibration, B1_CivilWarsCountTheForcesAtHome) {
    NEED_WORLD();
    auto g = make_engine_game(w);
    sim::GameState& s = g->state();
    const auto mine = armies_of(s, kTag);
    ASSERT_FALSE(mine.empty());
    EXPECT_EQ(sim::home_men(s, kTag), sim::state_men(s, kTag));
    std::string abroad;
    for (const auto& [id, p] : s.campaign.provinces)
        if (p.owner == "POR") abroad = id;
    sim::Army& a = s.armies.at(mine.front());
    const int men = a.men();
    a.province = abroad;
    EXPECT_EQ(sim::home_men(s, kTag), sim::state_men(s, kTag) - men) << "an army abroad is not on the state's soil this month";
}

TEST(RebellionCalibration, B2_B3_AnAutonomousRegionKeepsItsTerritoryAndCanRiseAgain) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext rc = rctx(w, true);
    const auto ps = cluster(w, s, kTag, 3);
    for (const std::string& p : ps) s.discontent[p].value = 450;
    const std::uint64_t id = sim::found_movement(s, rc, kTag, "independence", ps, {"ceded"});
    for (const std::string& p : ps) s.discontent[p] = sim::Discontent{.value = 100, .autonomy = s.today, .causes = {}};
    for (int i = 0; i < 8 && s.movements.at(id).active(); ++i) {
        s.today += 30;
        sim::update_movements(s, rc);
    }
    const sim::RebelMovement& m = s.movements.at(id);
    ASSERT_FALSE(m.active()) << "a satisfied autonomy dissolves its movement";
    EXPECT_EQ(m.outcome.rfind("sciolto: sostegno troppo debole", 0), 0u) << m.outcome;
    EXPECT_EQ(m.provinces.size(), 3u) << "the calm autonomous provinces stay the region's territory";
    ASSERT_EQ(sim::autonomous_regions(s).size(), 1u);
    // Years later a crisis: the region's grievance finds its movement again, not a new one.
    const std::size_t movements = s.movements.size();
    for (const std::string& p : ps) {
        s.discontent[p].value = 500;
        s.discontent[p].causes = {{"stability", 300}, {"ceded", 75}};
    }
    s.today += 30;
    sim::update_movements(s, rc);
    EXPECT_EQ(s.movements.size(), movements);
    EXPECT_TRUE(s.movements.at(id).active());
    EXPECT_EQ(s.movements.at(id).stage, "opposition");
    EXPECT_EQ(events_kind(s, kTag, "movement_reactivated"), 1u);
}

TEST(RebellionCalibration, B4_RebelsOnTheWayToVictoryRefuseToSettle) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext rc = rctx(w, true);
    const std::uint64_t id = winning_movement(s, rc, cluster(w, s, kTag, 3));
    s.movements.at(id).strong_months = 1;
    const sim::ActionResult r = sim::rebel_action(s, rc, kTag, id, "negotiate");
    EXPECT_EQ(r.reason, "trattativa rifiutata");
    EXPECT_TRUE(s.movements.at(id).armed());
}

TEST(RebellionCalibration, B5_AnAutonomousRegionInArmsNegotiatesItsIndependence) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext rc = rctx(w, true);
    const auto ps = cluster(w, s, kTag, 3);
    const std::uint64_t id = winning_movement(s, rc, ps);
    for (const std::string& p : ps) s.discontent[p].autonomy = s.today - 3650;  // granted ten years before
    s.civil_wars.at(s.movements.at(id).civil_war).status = "stalemate";
    const std::size_t nations = s.campaign.nations.size();
    ASSERT_TRUE(sim::rebel_action(s, rc, kTag, id, "negotiate").ok);
    ASSERT_EQ(s.campaign.nations.size(), nations + 1) << "the agreement founds the state";
    EXPECT_EQ(s.identities.at(s.campaign.nations.back().tag).origin_movement, id);
    expect_invariants(s);
}

TEST(RebellionCalibration, B6_WithoutAutonomyASettlementStaysAnAutonomy) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::RebellionContext rc = rctx(w, true);
    const auto ps = cluster(w, s, kTag, 3);
    const std::uint64_t id = winning_movement(s, rc, ps);
    s.civil_wars.at(s.movements.at(id).civil_war).status = "stalemate";
    const std::size_t nations = s.campaign.nations.size();
    ASSERT_TRUE(sim::rebel_action(s, rc, kTag, id, "negotiate").ok);
    EXPECT_EQ(s.campaign.nations.size(), nations);
    EXPECT_EQ(events_kind(s, kTag, "compromise"), 1u);
    for (const std::string& p : ps) EXPECT_NE(s.discontent.at(p).autonomy, 0);
    EXPECT_EQ(sim::autonomous_regions(s).size(), 1u);
}
