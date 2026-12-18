// ED-3.5 (docs/reports/ED_3_5_TERRITORIAL_REPORT.md): territory. Sovereignty and control, atomic transfers, capitals,
// claims with provenance, derived statuses, continuity on the real land borders, the territorial chronology, saves and
// invariants; on the 1444 campaign with the real rules (data/rules) and the real map.
#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>
#include <set>

#include "save_test_support.hpp"
#include "sim/engine.hpp"
#include "sim/heraldry_evolution.hpp"
#include "sim/invariants.hpp"
#include "sim/military.hpp"
#include "sim/save.hpp"
#include "sim/state_formation.hpp"
#include "sim/territory.hpp"
#include "test_support.hpp"
#include "world/campaign.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;
namespace fs = std::filesystem;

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
        if (!x->map || !x->rules.military || !x->rules.politics || !x->rules.statehood || !x->rules.states || !x->rules.diplomacy) return nullptr;
        x->graph = sim::build_engine_graph(*x->map, kRepo, x->rules);
        return x->graph ? std::move(x) : nullptr;
    }();
    return w.get();
}
#define NEED_WORLD()                                                   \
    const World* W = world_or_null();                                  \
    if (!W) GTEST_SKIP() << "world map not imported or rules missing"; \
    const World& w = *W

// The whole engine, as the game runs it.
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

void expect_invariants(const sim::GameState& s) {
    const auto v = sim::check_invariants(s);
    EXPECT_TRUE(v.empty()) << v.front();
}

std::vector<std::string> owned(const sim::GameState& s, const std::string& tag) {
    std::vector<std::string> out;
    for (const auto& [id, p] : s.campaign.provinces)
        if (p.owner == tag) out.push_back(id);
    return out;
}

// A province of `tag` other than its capital (the least developed: a cession that costs little).
std::string not_capital(const sim::GameState& s, const std::string& tag) {
    const std::string capital = s.campaign.nation(tag)->capital;
    std::string best;
    int best_dev = 1 << 30;
    for (const std::string& id : owned(s, tag)) {
        if (id == capital) continue;
        const auto pe = s.provinces.find(id);
        const int d = pe == s.provinces.end() ? 0 : pe->second.development;
        if (d < best_dev) {
            best_dev = d;
            best = id;
        }
    }
    return best;
}

sim::TransferRequest cede(std::vector<std::string> provinces, const std::string& to) {
    sim::TransferRequest q;
    q.provinces = std::move(provinces);
    q.to = to;
    q.kind = "cession";
    q.category = "diplomatic";
    q.cause = "prova";
    q.treaty = "trattato di prova";
    q.source = "treaty";
    q.cession = sim::CessionMark::Record;
    return q;
}

// Occupation as sim/military does it (an army of `by` takes the province): only the controller changes.
void occupy(sim::GameState& s, const std::string& province, const std::string& by) {
    world::ProvinceState& p = s.campaign.provinces.at(province);
    const std::string before = p.controller;
    p.controller = by;
    s.taken_from[province] = p.owner;
    sim::record_province_change(s, province, {s.today, "controller", 0, 0, before, by});
}

}  // namespace

// --- 19.1 sovereignty and control -----------------------------------------------------------------------------------

TEST(Territory, OccupationNeverChangesTheOwner) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::string p = not_capital(s, "CAS");
    occupy(s, p, "POR");
    const sim::TerritorialStatus st = sim::territorial_status(s, p);
    EXPECT_EQ(st.owner, "CAS");
    EXPECT_EQ(st.holder, "POR");
    EXPECT_TRUE(st.occupied);
    EXPECT_EQ(st.code, "occupied");
    ASSERT_FALSE(s.territory.events.empty());
    const sim::TerritorialEvent& e = s.territory.events.back();
    EXPECT_EQ(e.kind, "occupation");
    EXPECT_EQ(e.category, "military");
    ASSERT_EQ(e.changes.size(), 1u);
    EXPECT_EQ(e.changes[0].owner_before, "CAS");
    EXPECT_EQ(e.changes[0].owner_after, "CAS");
    EXPECT_EQ(e.changes[0].controller_after, "POR");
}

TEST(Territory, AnOrdinaryCampaignChangesOwnersOnlyByLegitimateOperations) {
    NEED_WORLD();
    auto g = make_game(w);
    g->advance(365 * 3);
    const sim::GameState& s = g->state();
    int military = 0, owner_changes = 0;
    for (const sim::TerritorialEvent& e : s.territory.events) {
        for (const sim::TerritorialChange& c : e.changes) {
            if (e.category == "military") EXPECT_EQ(c.owner_before, c.owner_after) << "evento " << e.id << " (" << e.kind << ") su " << c.province;
            if (c.owner_before != c.owner_after) ++owner_changes;
        }
        military += e.category == "military" ? 1 : 0;
    }
    RecordProperty("military_events", military);
    RecordProperty("owner_changes", owner_changes);
    expect_invariants(s);
}

// --- 19.2 transfers ---------------------------------------------------------------------------------------------------

TEST(Territory, AnInvalidTransferChangesNothing) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::string p = not_capital(s, "CAS");
    const auto before_events = s.territory.events.size();
    for (const sim::TransferRequest& q : {cede({p, "nessuna_provincia"}, "POR"), cede({p, p}, "POR"), cede({p}, "XXX"), cede({}, "POR")}) {
        const sim::TransferResult r = sim::transfer_provinces(s, q);
        EXPECT_FALSE(r.ok);
        EXPECT_FALSE(r.error.empty());
        EXPECT_EQ(s.campaign.state(p)->owner, "CAS");
    }
    EXPECT_EQ(s.territory.events.size(), before_events);
    // A dissolved recipient is refused.
    s.identities["POR"].dissolved = s.today;
    EXPECT_FALSE(sim::transfer_provinces(s, cede({p}, "POR")).ok);
    s.identities["POR"].dissolved = 0;
    EXPECT_EQ(s.campaign.state(p)->owner, "CAS");
}

TEST(Territory, AMultiProvinceCessionIsOneAtomicEvent) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    std::vector<std::string> ps;
    const std::string capital = s.campaign.nation("CAS")->capital;
    for (const std::string& id : owned(s, "CAS"))
        if (id != capital && ps.size() < 3) ps.push_back(id);
    ASSERT_EQ(ps.size(), 3u);
    occupy(s, ps[0], "POR");  // a control that ends with the cession
    s.changes.owners = false;
    const sim::TransferResult r = sim::transfer_provinces(s, cede(ps, "POR"));
    ASSERT_TRUE(r.ok) << r.error;
    EXPECT_EQ(r.moved, ps);
    EXPECT_EQ(r.losers, std::vector<std::string>{"CAS"});
    for (const std::string& id : ps) {
        EXPECT_EQ(s.campaign.state(id)->owner, "POR");
        EXPECT_TRUE(s.campaign.state(id)->controller.empty());
        EXPECT_EQ(s.ceded_from.at(id), "CAS");
        EXPECT_EQ(s.taken_from.count(id), 0u);
    }
    EXPECT_TRUE(s.changes.owners);  // the map is told
    const sim::TerritorialEvent& e = s.territory.events.back();
    EXPECT_EQ(e.id, r.event);
    EXPECT_EQ(e.kind, "cession");
    EXPECT_EQ(e.category, "diplomatic");
    EXPECT_EQ(e.state, "CAS");
    EXPECT_EQ(e.recipient, "POR");
    EXPECT_EQ(e.treaty, "trattato di prova");
    EXPECT_EQ(e.source, "treaty");
    ASSERT_EQ(e.changes.size(), 3u);
    EXPECT_EQ(e.changes[0].controller_before, "POR");
    EXPECT_EQ(e.changes[0].controller_after, "");
    EXPECT_EQ(s.campaign.nation("CAS")->capital, capital);  // not ceded: it stays
    expect_invariants(s);
}

TEST(Territory, AProvinceAlreadyOwnedMovesNothing) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const auto n = s.territory.events.size();
    const sim::TransferResult r = sim::transfer_provinces(s, cede({not_capital(s, "CAS")}, "CAS"));
    EXPECT_TRUE(r.ok);
    EXPECT_TRUE(r.moved.empty());
    EXPECT_EQ(s.territory.events.size(), n);
}

TEST(Territory, AForeignEnemyKeepsWhatItOccupiesUnderTheRuleOfStateFormation) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::string p = not_capital(s, "CAS");
    occupy(s, p, "FRA");
    s.campaign.relations.push_back({"war", "FRA", "POR", "1444-01-01", "game", "", "prova"});
    sim::TransferRequest q = cede({p}, "POR");
    q.keep_foreign_enemy = true;
    ASSERT_TRUE(sim::transfer_provinces(s, q).ok);
    EXPECT_EQ(s.campaign.state(p)->owner, "POR");
    EXPECT_EQ(s.campaign.state(p)->controller, "FRA");  // at war with the new owner: it keeps it
    sim::TransferRequest back = cede({p}, "CAS");  // default: the new owner holds what it receives
    ASSERT_TRUE(sim::transfer_provinces(s, back).ok);
    EXPECT_TRUE(s.campaign.state(p)->controller.empty());
}

TEST(Territory, ArmiesAreNeitherDeletedNorTeleportedAndGoHome) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    std::uint64_t army = 0;
    std::string where;
    for (const auto& [id, a] : s.armies)
        if (a.owner == "CAS" && !a.moving() && a.battle == 0 && s.campaign.state(a.province) && s.campaign.state(a.province)->owner == "CAS") {
            army = id;
            where = a.province;
            break;
        }
    ASSERT_NE(army, 0u) << "nessun esercito castigliano fermo in Castiglia";
    ASSERT_TRUE(sim::transfer_provinces(s, cede({where}, "POR")).ok);
    ASSERT_EQ(s.armies.count(army), 1u);
    EXPECT_EQ(s.armies.at(army).province, where);  // not moved by the transfer itself
    g->advance(1);
    ASSERT_EQ(s.armies.count(army), 1u);
    // The forced return (P1.2.3) starts at once after a cession too (ED-3.5), not on the 2nd of the month.
    EXPECT_TRUE(s.armies.at(army).moving() || s.armies.at(army).province != where);
}

// --- 19.3 capitals ----------------------------------------------------------------------------------------------------

TEST(Territory, ACededCapitalMovesAndIsRecorded) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::string capital = s.campaign.nation("CAS")->capital;
    // The expected new capital: the most developed province left, by id if tied.
    std::string expected;
    int best = -1;
    for (const std::string& id : owned(s, "CAS"))
        if (id != capital && s.provinces.at(id).development > best) {
            best = s.provinces.at(id).development;
            expected = id;
        }
    const auto political = s.political_events.size();
    ASSERT_TRUE(sim::transfer_provinces(s, cede({capital}, "POR")).ok);
    EXPECT_EQ(s.campaign.nation("CAS")->capital, expected);
    const sim::TerritorialEvent& e = s.territory.events.back();
    EXPECT_EQ(e.capital_before, capital);
    EXPECT_EQ(e.capital_after, expected);
    ASSERT_GT(s.political_events.size(), political);
    EXPECT_EQ(s.political_events.back().kind, "capital_moved");
    EXPECT_EQ(s.political_events.back().capital_after, expected);
    expect_invariants(s);
}

TEST(Territory, AnOccupiedCapitalStays) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::string capital = s.campaign.nation("CAS")->capital;
    occupy(s, capital, "POR");
    EXPECT_EQ(s.campaign.nation("CAS")->capital, capital);
    // Ceding another province does not move it either.
    ASSERT_TRUE(sim::transfer_provinces(s, cede({not_capital(s, "CAS")}, "POR")).ok);
    EXPECT_EQ(s.campaign.nation("CAS")->capital, capital);
}

TEST(Territory, ACapitalLostWithoutTransferBreaksAnInvariant) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::string capital = s.campaign.nation("CAS")->capital;
    sim::record_province_change(s, capital, {s.today, "owner", 0, 0, "CAS", "POR"});
    s.campaign.provinces.at(capital).owner = "POR";
    const auto v = sim::check_invariants(s);
    EXPECT_TRUE(std::any_of(v.begin(), v.end(), [](const std::string& l) { return l.find("senza essere trasferita") != std::string::npos; }));
}

// --- 19.4 annexation and the rules of ED-3.3 --------------------------------------------------------------------------

TEST(Territory, AnAnnexedStateGoesIntoExileNotIntoNothing) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    g->advance(32);  // ED-3.3 knows a state held land after its first month (StateIdentity::ever_held)
    const std::vector<std::string> land = owned(s, "NAV");
    ASSERT_FALSE(land.empty());
    sim::TransferRequest q = cede(land, "CAS");
    q.kind = "annexation";
    const sim::TransferResult r = sim::transfer_provinces(s, q);
    ASSERT_TRUE(r.ok) << r.error;
    EXPECT_TRUE(owned(s, "NAV").empty());
    EXPECT_TRUE(s.campaign.nation("NAV")->capital.empty());  // no land, no capital
    EXPECT_FALSE(sim::is_dissolved(s, "NAV"));
    g->advance(40);  // the monthly system of ED-3.3 notes it
    EXPECT_NE(s.identities.at("NAV").landless_since, 0);
    EXPECT_FALSE(sim::is_dissolved(s, "NAV"));
    expect_invariants(s);
}

TEST(Territory, ABorderChangeDoesNotCreateNewArms) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const auto versions = [&](const std::string& tag) {
        const sim::HeraldicIdentity* h = sim::heraldic_identity(s, tag);
        return h ? h->versions.size() : 0u;
    };
    const auto cas = versions("CAS"), por = versions("POR");
    ASSERT_TRUE(sim::transfer_provinces(s, cede({not_capital(s, "CAS")}, "POR")).ok);
    g->advance(3);
    EXPECT_EQ(versions("CAS"), cas);
    EXPECT_EQ(versions("POR"), por);
}

// --- 19.5 claims ------------------------------------------------------------------------------------------------------

TEST(Territory, ScenarioClaimsAreRecordedWithTheirOrigin) {
    NEED_WORLD();
    auto g = make_game(w);
    const sim::GameState& s = g->state();
    std::size_t listed = 0;
    for (const auto& [id, p] : s.campaign.provinces) listed += p.claims.size();
    ASSERT_GT(listed, 0u);
    std::size_t active = 0;
    for (const sim::ClaimRecord& c : s.territory.claims) {
        if (c.status != "active") continue;
        ++active;
        EXPECT_EQ(c.origin, "scenario");
        EXPECT_EQ(c.created, s.start_day);
        EXPECT_FALSE(c.reason.empty());
    }
    EXPECT_EQ(active, listed);
    EXPECT_TRUE(s.territory.built);
}

TEST(Territory, ClaimsAreValidatedAndNeverChangeOwnership) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::string p = not_capital(s, "CAS");
    EXPECT_FALSE(sim::add_claim(s, "CAS", p, "developer", "prova").ok);           // the owner
    EXPECT_FALSE(sim::add_claim(s, "XXX", p, "developer", "prova").ok);           // no such state
    EXPECT_FALSE(sim::add_claim(s, "POR", "nessuna", "developer", "prova").ok);   // no such province
    EXPECT_FALSE(sim::add_claim(s, "POR", p, "", "prova").ok);                    // no origin
    EXPECT_FALSE(sim::add_claim(s, "POR", p, "developer", "").ok);                // no reason
    EXPECT_FALSE(sim::add_claim(s, "POR", p, "developer", "prova", s.today).ok);  // already expired
    const sim::ClaimResult c = sim::add_claim(s, "POR", p, "developer", "prova");
    ASSERT_TRUE(c.ok) << c.error;
    EXPECT_FALSE(sim::add_claim(s, "POR", p, "developer", "prova").ok);  // already active
    EXPECT_EQ(s.campaign.state(p)->owner, "CAS");
    EXPECT_TRUE(sim::territorial_status(s, p).contested);
    ASSERT_EQ(sim::claims_on(s, p).size(), 1u);
    EXPECT_EQ(sim::claims_on(s, p)[0]->origin, "developer");
    expect_invariants(s);
}

TEST(Territory, AClaimObtainedIsResolved) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::string p = not_capital(s, "CAS");
    ASSERT_TRUE(sim::add_claim(s, "POR", p, "developer", "prova").ok);
    ASSERT_TRUE(sim::transfer_provinces(s, cede({p}, "POR")).ok);
    EXPECT_TRUE(s.campaign.state(p)->claims.empty() || std::find(s.campaign.state(p)->claims.begin(), s.campaign.state(p)->claims.end(), "POR") == s.campaign.state(p)->claims.end());
    const auto all = sim::claims_on(s, p, false);
    const auto it = std::find_if(all.begin(), all.end(), [](const sim::ClaimRecord* c) { return c->tag == "POR"; });
    ASSERT_NE(it, all.end());
    EXPECT_EQ((*it)->status, "resolved");
    EXPECT_EQ((*it)->resolved, s.today);
    EXPECT_NE((*it)->resolution.find("ottenuta"), std::string::npos);
    expect_invariants(s);
}

TEST(Territory, ClaimsExpireMonthlyAndEndWithTheirState) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::string p = not_capital(s, "CAS"), q = not_capital(s, "FRA");
    ASSERT_TRUE(sim::add_claim(s, "POR", p, "developer", "prova", s.today + 20).ok);
    g->advance(45);
    EXPECT_EQ(sim::claims_on(s, p).size(), 0u);
    const auto all = sim::claims_on(s, p, false);
    ASSERT_FALSE(all.empty());
    EXPECT_EQ(all.back()->status, "expired");
    ASSERT_TRUE(sim::add_claim(s, "POR", q, "developer", "prova").ok);
    const auto active = sim::claims_by(s, "POR").size();  // the scenario's too, if any
    EXPECT_EQ(sim::void_claims_of(s, "POR", "prova"), static_cast<int>(active));
    EXPECT_TRUE(sim::claims_by(s, "POR").empty());
    for (const sim::ClaimRecord* c : sim::claims_by(s, "POR", false)) EXPECT_NE(c->status, "active");
    expect_invariants(s);
}

TEST(Territory, AForgedClaimBreaksAnInvariant) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    s.campaign.provinces.at(not_capital(s, "CAS")).claims.push_back("POR");  // written without the registry
    const auto v = sim::check_invariants(s);
    EXPECT_TRUE(std::any_of(v.begin(), v.end(), [](const std::string& l) { return l.find("senza provenienza") != std::string::npos; }));
}

// --- 19.6 statuses and continuity -------------------------------------------------------------------------------------

TEST(Territory, StatusesAreDerived) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::string p = not_capital(s, "CAS");
    EXPECT_EQ(sim::territorial_status(s, p).code, "national");
    occupy(s, p, "~R999");
    EXPECT_EQ(sim::territorial_status(s, p).code, "rebel");
    EXPECT_FALSE(sim::territorial_status(s, p).occupied);
    for (const auto& [id, ps] : s.campaign.provinces)
        if (!ps.local_authority.empty()) {
            EXPECT_TRUE(sim::territorial_status(s, id).autonomous) << id;
            break;
        }
    const sim::TerritorySummary sum = sim::territory_summary(s, "CAS");
    EXPECT_EQ(sum.owned, static_cast<int>(owned(s, "CAS").size()));
    EXPECT_GE(sum.held_by_others, 1);
}

TEST(Territory, ContinuityFollowsTheRealLandBorders) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::TerritoryShape before = sim::territory_shape(s, *w.map, "CAS");
    ASSERT_FALSE(before.parts.empty());
    EXPECT_TRUE(before.parts.front().capital);
    // An exclave: Castile is given a French province that touches none of its land.
    std::string far;
    for (const std::string& id : owned(s, "FRA")) {
        const world::ProvinceRecord* rec = w.map->province(id);
        if (!rec || id == s.campaign.nation("FRA")->capital) continue;
        bool touches = false;
        for (const std::uint32_t n : rec->neighbors) touches = touches || s.campaign.state(w.map->provinces[n].id)->owner == "CAS";
        if (!touches) {
            far = id;
            break;
        }
    }
    ASSERT_FALSE(far.empty());
    ASSERT_TRUE(sim::transfer_provinces(s, cede({far}, "CAS")).ok);
    const sim::TerritoryShape after = sim::territory_shape(s, *w.map, "CAS");
    EXPECT_EQ(after.parts.size(), before.parts.size() + 1);
    EXPECT_EQ(after.exclaves, before.exclaves + 1);
    EXPECT_FALSE(after.contiguous());
    EXPECT_TRUE(after.parts.front().capital);
    // Not a condition of existence: the state is still there, with its capital.
    EXPECT_FALSE(sim::is_dissolved(s, "CAS"));
    // The shapes of every state, in one pass, agree with the single one.
    const auto all = sim::territory_shapes(s, *w.map);
    EXPECT_EQ(all.at("CAS").parts.size(), after.parts.size());
}

TEST(Territory, AnEnclaveIsSurroundedByOneStateWithoutCoast) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    // An inland province whose land neighbours all belong to its owner: given to another state, it is an enclave.
    std::string pick, owner;
    for (const world::ProvinceRecord& r : w.map->provinces) {
        const world::ProvinceState* p = s.campaign.state(r.id);
        if (!p || p->owner.empty() || p->owner == "VEN" || !r.sea_zones.empty() || r.neighbors.empty()) continue;
        if (s.campaign.nation(p->owner) && s.campaign.nation(p->owner)->capital == r.id) continue;
        bool ok = true;
        for (const std::uint32_t n : r.neighbors) {
            const world::ProvinceState* q = s.campaign.state(w.map->provinces[n].id);
            ok = ok && q && q->owner == p->owner;
        }
        if (ok) {
            pick = r.id;
            owner = p->owner;
            break;
        }
    }
    ASSERT_FALSE(pick.empty());
    ASSERT_TRUE(sim::transfer_provinces(s, cede({pick}, "VEN")).ok);
    const sim::TerritoryShape v = sim::territory_shape(s, *w.map, "VEN");
    const auto it = std::find_if(v.parts.begin(), v.parts.end(), [&](const sim::TerritoryPart& p) { return p.provinces == std::vector<std::string>{pick}; });
    ASSERT_NE(it, v.parts.end());
    EXPECT_TRUE(it->enclave);
    EXPECT_EQ(it->surrounded_by, owner);
    EXPECT_GE(v.enclaves, 1);
}

// --- 19.7 the chronology ----------------------------------------------------------------------------------------------

TEST(Territory, ScopesGroupChangesAndDropEmptyEvents) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const auto n = s.territory.events.size();
    {
        sim::TerritorialEvent h;
        h.kind = "transfer";
        h.category = "administrative";
        sim::TerritoryScope outer(s, h);
        sim::TerritoryScope inner(s, h);  // joins the outer one
        EXPECT_EQ(&outer.event(), &inner.event());
    }
    EXPECT_EQ(s.territory.events.size(), n);  // nothing changed: no event
    EXPECT_EQ(s.territory.open, -1);
}

TEST(Territory, TheChronologyReadsByProvinceAndByState) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::string p = not_capital(s, "CAS");
    occupy(s, p, "POR");
    g->advance(1);
    ASSERT_TRUE(sim::transfer_provinces(s, cede({p}, "POR")).ok);
    const auto byp = sim::territorial_events_of_province(s, p);
    ASSERT_GE(byp.size(), 2u);
    EXPECT_EQ(byp[0]->kind, "cession");  // newest first
    EXPECT_EQ(byp[1]->kind, "occupation");
    const auto bys = sim::territorial_events_of_state(s, "CAS", 1);
    ASSERT_EQ(bys.size(), 1u);
    EXPECT_EQ(bys[0]->kind, "cession");
    EXPECT_EQ(sim::territorial_kind_name("cession"), "Cessione");
    EXPECT_EQ(sim::territorial_category_name("diplomatic"), "diplomatica");
}

TEST(Territory, TheChronologyAgreesWithTheProvinces) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::string p = not_capital(s, "CAS");
    ASSERT_TRUE(sim::transfer_provinces(s, cede({p}, "POR")).ok);
    expect_invariants(s);
    s.campaign.provinces.at(p).owner = "FRA";  // written behind the chronology's back
    const auto v = sim::check_invariants(s);
    EXPECT_TRUE(std::any_of(v.begin(), v.end(), [](const std::string& l) { return l.find("cronologia territoriale la dà") != std::string::npos; }));
}

// --- 19.8 saves -------------------------------------------------------------------------------------------------------

TEST(Territory, ASaveKeepsTheChronologyAndTheClaimsWithoutDuplicates) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::string p = not_capital(s, "CAS");
    occupy(s, p, "POR");
    ASSERT_TRUE(sim::transfer_provinces(s, cede({p}, "POR")).ok);
    ASSERT_TRUE(sim::add_claim(s, "CAS", p, "developer", "prova", s.today + 400).ok);
    const auto dir = test::temp_dir("territory_save");
    fs::remove_all(dir);
    fs::create_directories(dir);
    std::string error;
    ASSERT_TRUE(sim::write_save(*g, {}, dir / "a.json", error)) << error;
    std::vector<std::string> warnings;
    auto b = sim::load_save(dir / "a.json", kRepo, error, warnings);
    ASSERT_TRUE(b.has_value()) << error;
    sim::install_core_rules(*b);
    (void)sim::install_engine_systems(*b, const_cast<World&>(w).rules, &*w.map, w.graph);
    const sim::TerritoryState& x = s.territory;
    const sim::TerritoryState& y = b->state().territory;
    ASSERT_EQ(y.events.size(), x.events.size());
    ASSERT_EQ(y.claims.size(), x.claims.size());  // build_territory after the load adds nothing
    EXPECT_EQ(y.next_event_id, x.next_event_id);
    EXPECT_EQ(y.next_claim_id, x.next_claim_id);
    EXPECT_EQ(y.events.back().kind, x.events.back().kind);
    EXPECT_EQ(y.events.back().treaty, x.events.back().treaty);
    ASSERT_EQ(y.events.back().changes.size(), x.events.back().changes.size());
    EXPECT_EQ(y.events.back().changes[0].controller_before, x.events.back().changes[0].controller_before);
    EXPECT_EQ(y.claims.back().expires, x.claims.back().expires);
    EXPECT_EQ(b->checksum(), g->checksum());
    expect_invariants(b->state());
    // Saved again and loaded again: the same, nothing doubled.
    ASSERT_TRUE(sim::write_save(*b, {}, dir / "b.json", error)) << error;
    auto c = sim::load_save(dir / "b.json", kRepo, error, warnings);
    ASSERT_TRUE(c.has_value()) << error;
    EXPECT_EQ(c->state().territory.events.size(), x.events.size());
    EXPECT_EQ(c->state().territory.claims.size(), x.claims.size());
    fs::remove_all(dir);
}

TEST(Territory, AFormat31SaveIsMigrated) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::string p = not_capital(s, "CAS");
    ASSERT_TRUE(sim::transfer_provinces(s, cede({p}, "POR")).ok);
    const auto dir = test::temp_dir("territory_old");
    fs::remove_all(dir);
    fs::create_directories(dir);
    std::string error;
    ASSERT_TRUE(sim::write_save(*g, {}, dir / "a.json", error)) << error;
    nlohmann::json old;
    {
        std::ifstream in(dir / "a.json");
        in >> old;
    }
    old["meta"]["format"] = 31;
    old["state"].erase("territory");
    test::reseal_save(old);
    {
        std::ofstream out(dir / "old.json");
        out << old.dump();
    }
    sim::SaveMeta read;
    std::vector<std::string> warnings;
    auto o = sim::load_save(dir / "old.json", kRepo, error, warnings, &read);
    ASSERT_TRUE(o.has_value()) << error;
    EXPECT_EQ(read.migrated_from, 31);
    EXPECT_FALSE(o->state().territory.built);  // built at install, as the game does after loading
    sim::install_core_rules(*o);
    (void)sim::install_engine_systems(*o, const_cast<World&>(w).rules, &*w.map, w.graph);
    const sim::TerritoryState& t = o->state().territory;
    EXPECT_TRUE(t.built);
    const auto events = sim::territorial_events_of_province(o->state(), p);
    ASSERT_FALSE(events.empty());
    EXPECT_EQ(events[0]->source, "migration");
    EXPECT_EQ(events[0]->changes[0].owner_after, "POR");
    std::size_t listed = 0, active = 0;
    for (const auto& [id, ps] : o->state().campaign.provinces) listed += ps.claims.size();
    for (const sim::ClaimRecord& c : t.claims) active += c.status == "active" ? 1 : 0;
    EXPECT_EQ(active, listed);
    EXPECT_EQ(o->checksum(), g->checksum());  // the migration changes nothing that decides
    expect_invariants(o->state());
    fs::remove_all(dir);
}

// --- determinism ------------------------------------------------------------------------------------------------------

TEST(Territory, TwoRunsWriteTheSameChronology) {
    NEED_WORLD();
    auto a = make_game(w, 7);
    auto b = make_game(w, 7);
    a->advance(365);
    b->advance(365);
    EXPECT_EQ(a->checksum(), b->checksum());
    const auto& x = a->state().territory.events;
    const auto& y = b->state().territory.events;
    ASSERT_EQ(x.size(), y.size());
    for (std::size_t i = 0; i < x.size(); ++i) {
        EXPECT_EQ(x[i].id, y[i].id);
        EXPECT_EQ(x[i].kind, y[i].kind);
        EXPECT_EQ(x[i].changes.size(), y[i].changes.size());
    }
}
