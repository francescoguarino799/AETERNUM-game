// ED-3.6 (docs/reports/ED_3_6_DIPLOMATIC_REPORT.md): the diplomatic order. Recognition directional and recorded, treaties
// with a life (signed, in force, expired / terminated / violated / annulled, archived), alliances, military access,
// guarantees, violations and their consequences, peace treaties with their clauses, claims with an expiry, dissolution,
// saves (format 33 and the migration from 32), determinism; on the 1444 campaign with the real rules and the real map.
#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>
#include <map>
#include <set>

#include "save_test_support.hpp"
#include "sim/diplomacy.hpp"
#include "sim/engine.hpp"
#include "sim/invariants.hpp"
#include "sim/military.hpp"
#include "sim/save.hpp"
#include "sim/state_formation.hpp"
#include "sim/territory.hpp"
#include "sim/treaties.hpp"
#include "sim/war_peace.hpp"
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

const sim::DiplomacyRules& rules(const World& w) { return *w.rules.diplomacy; }
const sim::MilitaryRules& military(const World& w) { return *w.rules.military; }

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

std::string not_capital(const sim::GameState& s, const std::string& tag) {
    const std::string capital = s.campaign.nation(tag)->capital;
    for (const std::string& id : owned(s, tag))
        if (id != capital) return id;
    return {};
}

std::uint64_t sign(sim::GameState& s, const std::string& type, const std::string& a, const std::string& b, int until = 0) {
    sim::Treaty t;
    t.type = type;
    t.a = a;
    t.b = b;
    t.until = until;
    t.cause = "prova";
    return sim::sign_treaty(s, std::move(t));
}

const sim::Treaty* archived(const sim::GameState& s, std::uint64_t id) {
    for (const sim::Treaty& t : s.diplomacy.archive)
        if (t.id == id) return &t;
    return nullptr;
}

bool has_clause(const sim::Treaty& t, const std::string& kind) {
    return std::any_of(t.clauses.begin(), t.clauses.end(), [&](const sim::TreatyClause& c) { return c.kind == kind; });
}

const sim::ClaimRecord* active_claim(const sim::GameState& s, const std::string& tag, const std::string& province) {
    for (const sim::ClaimRecord& c : s.territory.claims)
        if (c.tag == tag && c.province == province && c.status == "active") return &c;
    return nullptr;
}

}  // namespace

// 17.1 — the 1444 bootstrap invents nothing: the scenario's alliances get their treaty, nobody refuses anybody.
TEST(Diplomacy36, The1444StartInventsNoDisputeAndDocumentsTheScenario) {
    NEED_WORLD();
    auto g = make_game(w);
    const sim::GameState& s = g->state();
    EXPECT_TRUE(s.diplomacy.built);
    int alliances = 0;
    for (const world::Relation& x : s.campaign.relations) {
        if (x.type != "alliance") continue;
        ++alliances;
        const sim::Treaty* t = sim::treaty_in_force(s, "alliance", x.a, x.b);
        ASSERT_NE(t, nullptr) << x.a << "-" << x.b;
        EXPECT_EQ(t->source, "scenario");
        EXPECT_TRUE(has_clause(*t, "mutual_defence"));
    }
    std::size_t alliance_treaties = 0;
    for (const sim::Treaty& t : s.treaties) alliance_treaties += t.type == "alliance" ? 1u : 0u;
    EXPECT_EQ(alliance_treaties, static_cast<std::size_t>(alliances));  // no treaty without its relation, none invented
    for (const auto& [tag, id] : s.identities) EXPECT_TRUE(id.refused_by.empty()) << tag;
    EXPECT_TRUE(s.diplomacy.violations.empty());
    EXPECT_TRUE(s.diplomacy.trust.empty());
    EXPECT_TRUE(s.diplomacy.cooldowns.empty());
    EXPECT_TRUE(s.diplomacy.archive.empty());
    for (const world::Nation& n : s.campaign.nations) EXPECT_TRUE(sim::recognizes(s, "CAS", n.tag)) << n.tag;
    expect_invariants(s);
}

// 17.2 — recognition is directional: withdrawn by one, the other still recognises; recorded; treaties that need it end.
TEST(Diplomacy36, RecognitionIsDirectionalRecordedAndWithdrawable) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::uint64_t pact = sign(s, "non_aggression", "CAS", "POR", s.today + 400);
    ASSERT_TRUE(sim::withdraw_recognition(s, rules(w), "CAS", "POR").ok);
    EXPECT_FALSE(sim::recognizes(s, "CAS", "POR"));
    EXPECT_TRUE(sim::recognizes(s, "POR", "CAS"));
    const sim::Treaty* gone = archived(s, pact);
    ASSERT_NE(gone, nullptr);
    EXPECT_EQ(gone->status, "annulled");
    const auto records = sim::recognition_records(s, "POR");
    ASSERT_FALSE(records.empty());
    EXPECT_EQ(records.front()->by, "CAS");
    EXPECT_EQ(records.front()->kind, "revoked");
    const sim::RecognitionView view = sim::recognition_view(s, "POR");
    EXPECT_FALSE(view.universal);
    EXPECT_TRUE(std::find(view.refused.begin(), view.refused.end(), "CAS") != view.refused.end());
    EXPECT_FALSE(sim::can_propose_pact(s, rules(w), w.graph.get(), "CAS", "POR", 60).ok);
    EXPECT_FALSE(sim::can_withdraw_recognition(s, "CAS", "POR").ok);  // already withdrawn
    expect_invariants(s);
    // Given back: recorded again, the pair can sign treaties.
    ASSERT_TRUE(sim::grant_recognition(s, "CAS", "POR").ok);
    EXPECT_TRUE(sim::recognizes(s, "CAS", "POR"));
    EXPECT_EQ(sim::recognition_records(s, "POR").front()->kind, "recognized");
    EXPECT_TRUE(sim::recognition_view(s, "POR").universal);
    // Never towards an ally.
    sim::form_alliance(s, "CAS", "POR", "prova");
    EXPECT_FALSE(sim::can_withdraw_recognition(s, "CAS", "POR").ok);
    expect_invariants(s);
}

// 17.2 — a request to the player is a proposal; a refusal is recorded and starts the cooldown.
TEST(Diplomacy36, ARecognitionRequestToThePlayerIsAProposalWithACooldown) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    ASSERT_TRUE(sim::withdraw_recognition(s, rules(w), "VEN", "CAS").ok);
    ASSERT_TRUE(sim::request_recognition(s, rules(w), w.graph.get(), "CAS", "VEN").ok);
    ASSERT_EQ(s.proposals.size(), 1u);
    EXPECT_EQ(s.proposals[0].kind, "recognition");
    EXPECT_FALSE(sim::request_recognition(s, rules(w), w.graph.get(), "CAS", "VEN").ok);  // never twice
    ASSERT_TRUE(sim::answer_proposal(s, rules(w), w.graph.get(), s.proposals[0].id, false).ok);
    EXPECT_TRUE(s.proposals.empty());
    EXPECT_FALSE(sim::recognizes(s, "VEN", "CAS"));
    EXPECT_TRUE(sim::cooling(s, "recognition", "CAS", "VEN"));
    EXPECT_FALSE(sim::can_request_recognition(s, rules(w), w.graph.get(), "CAS", "VEN").ok);
    EXPECT_EQ(sim::recognition_records(s, "CAS").front()->kind, "refused");
    expect_invariants(s);
    // Accepted, another time.
    s.diplomacy.cooldowns.clear();
    ASSERT_TRUE(sim::request_recognition(s, rules(w), w.graph.get(), "CAS", "VEN").ok);
    ASSERT_TRUE(sim::answer_proposal(s, rules(w), w.graph.get(), s.proposals.back().id, true).ok);
    EXPECT_TRUE(sim::recognizes(s, "VEN", "CAS"));
    expect_invariants(s);
}

// 17.3 — every ending of a treaty is kept: expired (trust grows both ways), terminated, never erased.
TEST(Diplomacy36, TreatiesHaveALifeAndEndInTheArchive) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::uint64_t short_pact = sign(s, "non_aggression", "CAS", "POR", s.today + 20);
    const sim::Treaty* t = sim::find_treaty(s, short_pact);
    ASSERT_NE(t, nullptr);
    EXPECT_EQ(t->status, "active");
    EXPECT_TRUE(has_clause(*t, "no_war"));
    EXPECT_EQ(t->cause, "prova");
    g->advance(45);  // the first of the month passes: the diplomacy system expires it
    const sim::Treaty* e = archived(s, short_pact);
    ASSERT_NE(e, nullptr);
    EXPECT_EQ(e->status, "expired");
    EXPECT_GE(e->ended, e->since);  // serial days of 1444 are negative
    EXPECT_GT(sim::trust(s, "CAS", "POR"), 0);
    EXPECT_GT(sim::trust(s, "POR", "CAS"), 0);
    EXPECT_EQ(sim::treaty_in_force(s, "non_aggression", "CAS", "POR"), nullptr);
    // Broken early: terminated, the other side trusts less.
    const std::uint64_t pact = sign(s, "non_aggression", "CAS", "POR", s.today + 3000);
    const int before = sim::trust(s, "POR", "CAS");
    ASSERT_TRUE(sim::break_pact(s, rules(w), "CAS", "POR").ok);
    ASSERT_NE(archived(s, pact), nullptr);
    EXPECT_EQ(archived(s, pact)->status, "terminated");
    EXPECT_LT(sim::trust(s, "POR", "CAS"), before);
    // An embargo: signed and lifted through the registry.
    ASSERT_TRUE(sim::declare_embargo(s, "CAS", "POR").ok);
    const sim::Treaty* emb = sim::embargo_by(s, "CAS", "POR");
    ASSERT_NE(emb, nullptr);
    const std::uint64_t emb_id = emb->id;
    ASSERT_TRUE(sim::lift_embargo(s, "CAS", "POR").ok);
    ASSERT_NE(archived(s, emb_id), nullptr);
    EXPECT_EQ(archived(s, emb_id)->status, "terminated");
    expect_invariants(s);
}

// 17.4 — leaving an ally at war is a violation of the alliance, with its consequences and a cooldown.
TEST(Diplomacy36, BreakingAnAllianceWhileTheAllyIsAtWarIsAViolation) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    sim::form_alliance(s, "CAS", "POR", "prova");
    const sim::Treaty* alliance = sim::treaty_in_force(s, "alliance", "CAS", "POR");
    ASSERT_NE(alliance, nullptr);
    const std::uint64_t id = alliance->id;
    const sim::ActionResult war = sim::declare_war_on(s, rules(w), military(w), "COR", "POR");
    ASSERT_TRUE(war.ok) << war.reason;
    ASSERT_TRUE(sim::at_war(s, "COR", "POR"));
    EXPECT_TRUE(sim::at_war(s, "CAS", "COR")) << "the ally joins the defensive war";
    EXPECT_GT(sim::trust(s, "POR", "CAS"), 0) << "an obligation honoured";
    ASSERT_TRUE(sim::break_alliance(s, rules(w), "CAS", "POR").ok);
    const sim::Treaty* ended = archived(s, id);
    ASSERT_NE(ended, nullptr);
    EXPECT_EQ(ended->status, "violated");
    ASSERT_FALSE(s.diplomacy.violations.empty());
    const sim::TreatyViolation& v = s.diplomacy.violations.back();
    EXPECT_EQ(v.treaty, id);
    EXPECT_EQ(v.clause, "mutual_defence");
    EXPECT_EQ(v.by, "CAS");
    EXPECT_EQ(v.against, "POR");
    EXPECT_FALSE(v.consequences.empty());
    EXPECT_LT(sim::trust(s, "POR", "CAS"), 0);
    EXPECT_FALSE(sim::allied(s, "CAS", "POR"));
    EXPECT_TRUE(sim::cooling(s, "alliance", "CAS", "POR"));
    EXPECT_FALSE(sim::can_propose_alliance(s, rules(w), w.graph.get(), "CAS", "POR").ok);
    expect_invariants(s);
}

// 17.5 — military access: directional, read by the movement, never changes owner; revoking it early is a violation.
TEST(Diplomacy36, MilitaryAccessIsDirectionalAndReadByTheMovement) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::string por = s.campaign.nation("POR")->capital, cas = s.campaign.nation("CAS")->capital;
    ASSERT_FALSE(sim::can_enter(s, military(w), "CAS", por));
    ASSERT_TRUE(sim::grant_access(s, rules(w), "POR", "CAS", rules(w).treaties.access_months.front()).ok);
    EXPECT_TRUE(sim::can_enter(s, military(w), "CAS", por));
    EXPECT_FALSE(sim::can_enter(s, military(w), "POR", cas)) << "access is one way";
    EXPECT_EQ(s.campaign.state(por)->owner, "POR");
    EXPECT_EQ(sim::access_granted_to(s, "CAS"), std::vector<std::string>{"POR"});
    expect_invariants(s);
    ASSERT_TRUE(sim::revoke_access(s, rules(w), "POR", "CAS").ok);
    EXPECT_FALSE(sim::can_enter(s, military(w), "CAS", por));
    ASSERT_FALSE(s.diplomacy.violations.empty());
    EXPECT_EQ(s.diplomacy.violations.back().clause, "passage");
    EXPECT_EQ(s.diplomacy.violations.back().by, "POR");
    // Asked of the player: a proposal, accepted in the panel.
    ASSERT_TRUE(sim::request_access(s, rules(w), w.graph.get(), "CAS", "VEN", rules(w).treaties.access_months.front()).ok);
    ASSERT_EQ(s.proposals.back().kind, "military_access");
    ASSERT_TRUE(sim::answer_proposal(s, rules(w), w.graph.get(), s.proposals.back().id, true).ok);
    EXPECT_NE(sim::directed_treaty(s, "military_access", "VEN", "CAS"), nullptr);
    expect_invariants(s);
}

// 17.6 — a guarantee: honoured (the guarantor goes to war) or declined by a weak AI guarantor (a violation).
TEST(Diplomacy36, AGuaranteeIsHonouredOrViolated) {
    NEED_WORLD();
    {
        auto g = make_game(w);
        sim::GameState& s = g->state();
        sim::DiplomacyRules r = rules(w);
        r.treaties.guarantee_honour_permille = 0;  // always strong enough
        sign(s, "guarantee", "CAS", "POR", s.today + 3650);
        const auto joined = sim::honour_guarantees(s, r, military(w), "COR", "POR", true);
        ASSERT_EQ(joined, std::vector<std::string>{"CAS"});
        EXPECT_TRUE(sim::at_war(s, "CAS", "COR"));
        EXPECT_GT(sim::trust(s, "POR", "CAS"), 0);
    }
    {
        auto g = make_game(w);
        sim::GameState& s = g->state();
        sim::DiplomacyRules r = rules(w);
        r.treaties.guarantee_honour_permille = 1000000;  // never strong enough
        const std::uint64_t id = sign(s, "guarantee", "CAS", "POR", s.today + 3650);
        EXPECT_TRUE(sim::honour_guarantees(s, r, military(w), "COR", "POR", true).empty());
        EXPECT_FALSE(sim::at_war(s, "CAS", "COR"));
        ASSERT_NE(archived(s, id), nullptr);
        EXPECT_EQ(archived(s, id)->status, "violated");
        EXPECT_EQ(s.diplomacy.violations.back().clause, "guarantee");
        EXPECT_LT(sim::trust(s, "POR", "CAS"), 0);
        expect_invariants(s);
    }
}

// 17.7 — a war against a non-aggression pact: refused as before, allowed only as an explicit breach (a violation).
TEST(Diplomacy36, AWarAgainstAPactIsAnExplicitViolation) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::uint64_t pact = sign(s, "non_aggression", "CAS", "POR", s.today + 3000);
    EXPECT_FALSE(sim::can_declare_war(s, military(w), "CAS", "POR").ok);
    const sim::ActionResult r = sim::declare_war_breaking(s, rules(w), military(w), "CAS", "POR");
    ASSERT_TRUE(r.ok) << r.reason;
    EXPECT_TRUE(sim::at_war(s, "CAS", "POR"));
    ASSERT_NE(archived(s, pact), nullptr);
    EXPECT_EQ(archived(s, pact)->status, "violated");
    EXPECT_EQ(s.diplomacy.violations.back().clause, "no_war");
    expect_invariants(s);
}

// 17.8 — a peace is a treaty with its clauses; a cession goes through transfer_provinces and leaves a claim that expires;
// a later peace can make the old owner give it up.
TEST(Diplomacy36, APeaceRecordsItsClausesAndCessionsLeaveExpiringClaims) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::ActionResult war = sim::declare_war_on(s, rules(w), military(w), "CAS", "POR");
    ASSERT_TRUE(war.ok) << war.reason;
    const std::string p = not_capital(s, "POR");
    ASSERT_FALSE(p.empty());
    world::ProvinceState& ps = s.campaign.provinces.at(p);
    ps.controller = "CAS";
    s.taken_from[p] = "POR";
    sim::record_province_change(s, p, {s.today, "controller", 0, 0, "", "CAS"});
    const std::size_t events = s.territory.events.size();
    const sim::ActionResult peace = sim::apply_treaty(s, military(w), "CAS", "POR", {{"cede_province", p, "CAS"}});
    ASSERT_TRUE(peace.ok) << peace.reason;
    EXPECT_EQ(s.campaign.state(p)->owner, "CAS");
    EXPECT_GT(s.territory.events.size(), events) << "the cession went through transfer_provinces";
    const sim::Treaty* t = sim::treaty_in_force(s, "peace", "CAS", "POR");
    ASSERT_NE(t, nullptr);
    EXPECT_TRUE(has_clause(*t, "end_hostilities"));
    EXPECT_TRUE(has_clause(*t, "truce"));
    bool ceded = false;
    for (const sim::TreatyClause& c : t->clauses) ceded = ceded || (c.kind == "cede_province" && c.provinces == std::vector<std::string>{p});
    EXPECT_TRUE(ceded);
    EXPECT_NE(sim::truce_between(s, "CAS", "POR"), nullptr);
    const sim::ClaimRecord* claim = active_claim(s, "POR", p);
    ASSERT_NE(claim, nullptr);
    EXPECT_EQ(claim->origin, "treaty");
    EXPECT_EQ(claim->expires, s.today + rules(w).treaties.claim_cession_years * 365);
    expect_invariants(s);
    // A new war (the peace annulled for the test), and a peace in which POR renounces its claim.
    ASSERT_TRUE(sim::end_treaty(s, t->id, "annulled", "prova"));
    EXPECT_EQ(sim::truce_between(s, "CAS", "POR"), nullptr) << "the truce ends with its treaty";
    const sim::ActionResult again = sim::declare_war_on(s, rules(w), military(w), "CAS", "POR");
    ASSERT_TRUE(again.ok) << again.reason;
    const sim::ActionResult renounce = sim::apply_treaty(s, military(w), "CAS", "POR", {{"renounce_claim", p, "POR"}});
    ASSERT_TRUE(renounce.ok) << renounce.reason;
    EXPECT_EQ(active_claim(s, "POR", p), nullptr);
    EXPECT_FALSE(sim::validate_terms(s, military(w), "CAS", "POR", {{"renounce_claim", p, "POR"}}).ok) << "no longer at war, no longer a claim";
    expect_invariants(s);
}

// 17.8 — continuity: a province next to the loser's capital costs more; nothing is free.
TEST(Diplomacy36, ContinuityWeighsTheCostOfACession) {
    NEED_WORLD();
    auto g = make_game(w);
    const sim::GameState& s = g->state();
    const sim::TreatyRules& q = rules(w).treaties;
    const std::string capital = s.campaign.nation("CAS")->capital;
    std::string near;
    for (const int n : w.graph->neighbours(w.graph->index(capital)))
        if (const world::ProvinceState* p = s.campaign.state(w.graph->id(n)); p && p->owner == "CAS") near = w.graph->id(n);
    ASSERT_FALSE(near.empty());
    const sim::ProvincePlace place = sim::province_place(s, near, "CAS", "POR");
    EXPECT_TRUE(place.core);
    EXPECT_FALSE(place.exclave);
    EXPECT_EQ(sim::cession_weight(s, q, near, "CAS", "POR"), 1000 + q.cost_core_permille);
    for (const std::string& id : owned(s, "CAS")) {
        EXPECT_GE(sim::demand_weight(s, q, id, "POR", "CAS"), 1000);
        EXPECT_GT(sim::cession_weight(s, q, id, "CAS", "POR"), 0);
    }
}

// 17.9 — a dissolved state: its treaties end annulled, archived; its successor inherits none of them.
TEST(Diplomacy36, ADissolvedStateLeavesItsTreatiesToTheArchiveNotToItsSuccessor) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::uint64_t pact = sign(s, "non_aggression", "POR", "COR", s.today + 3000);
    sim::form_alliance(s, "POR", "FRA", "prova");
    sim::TransferRequest q;
    q.provinces = owned(s, "POR");
    q.to = "CAS";
    q.kind = "annexation";
    q.category = "diplomatic";
    q.cause = "prova";
    q.source = "treaty";
    ASSERT_TRUE(sim::transfer_provinces(s, q).ok);
    const sim::ChangeResult d = sim::dissolve_state(s, "POR", {"prova", "dissolution", {"CAS"}, "CAS", {}});
    ASSERT_TRUE(d.ok) << d.reason;
    for (const sim::Treaty& t : s.treaties) EXPECT_TRUE(t.a != "POR" && t.b != "POR") << t.type;
    ASSERT_NE(archived(s, pact), nullptr);
    EXPECT_EQ(archived(s, pact)->status, "annulled");
    EXPECT_FALSE(sim::allied(s, "POR", "FRA"));
    EXPECT_FALSE(sim::allied(s, "CAS", "FRA") && !sim::treaty_in_force(s, "alliance", "CAS", "FRA")) << "nothing passes to the successor";
    EXPECT_EQ(sim::treaty_in_force(s, "non_aggression", "CAS", "COR"), nullptr);
    expect_invariants(s);
}

// 17.10 — format 33: everything back as it was; a format 32 save is migrated without inventing anything.
TEST(Diplomacy36, Format33KeepsTheRecordsAndFormat32IsMigrated) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    sim::form_alliance(s, "CAS", "POR", "prova");
    sign(s, "non_aggression", "CAS", "COR", s.today + 3000);
    ASSERT_TRUE(sim::grant_access(s, rules(w), "POR", "CAS", rules(w).treaties.access_months.front()).ok);
    ASSERT_TRUE(sim::revoke_access(s, rules(w), "POR", "CAS").ok);  // a violation and an archived treaty
    ASSERT_TRUE(sim::withdraw_recognition(s, rules(w), "FRA", "COR").ok);
    sim::start_cooldown(s, "alliance", "FRA", "COR", 24);
    const auto dir = test::temp_dir("diplomacy36_save");
    fs::remove_all(dir);
    fs::create_directories(dir);
    std::string error;
    ASSERT_TRUE(sim::write_save(*g, {}, dir / "a.json", error)) << error;
    std::vector<std::string> warnings;
    auto b = sim::load_save(dir / "a.json", kRepo, error, warnings);
    ASSERT_TRUE(b.has_value()) << error;
    sim::install_core_rules(*b);
    (void)sim::install_engine_systems(*b, const_cast<World&>(w).rules, &*w.map, w.graph);
    const sim::GameState& x = b->state();
    ASSERT_EQ(x.treaties.size(), s.treaties.size());
    ASSERT_EQ(x.diplomacy.archive.size(), s.diplomacy.archive.size());
    EXPECT_EQ(x.diplomacy.recognitions.size(), s.diplomacy.recognitions.size());
    EXPECT_EQ(x.diplomacy.violations.size(), s.diplomacy.violations.size());
    EXPECT_EQ(x.diplomacy.trust, s.diplomacy.trust);
    EXPECT_EQ(x.diplomacy.cooldowns, s.diplomacy.cooldowns);
    EXPECT_EQ(x.diplomacy.archive.back().status, s.diplomacy.archive.back().status);
    EXPECT_EQ(x.diplomacy.archive.back().clauses.size(), s.diplomacy.archive.back().clauses.size());
    EXPECT_EQ(x.treaties.back().cause, s.treaties.back().cause);
    EXPECT_FALSE(sim::recognizes(x, "FRA", "COR"));
    EXPECT_EQ(b->checksum(), g->checksum());
    expect_invariants(x);
    // The same game written as format 32 (no block "diplomacy", treaties without their life).
    nlohmann::json old;
    {
        std::ifstream in(dir / "a.json");
        in >> old;
    }
    old["meta"]["format"] = 32;
    old["state"].erase("diplomacy");
    for (auto& t : old["state"]["treaties"])
        for (const char* k : {"proposed", "status", "ended", "end_reason", "cause", "source", "political_event", "clauses"}) t.erase(k);
    test::reseal_save(old);
    {
        std::ofstream out(dir / "old.json");
        out << old.dump();
    }
    sim::SaveMeta read;
    auto o = sim::load_save(dir / "old.json", kRepo, error, warnings, &read);
    ASSERT_TRUE(o.has_value()) << error;
    EXPECT_EQ(read.migrated_from, 32);
    EXPECT_FALSE(o->state().diplomacy.built);
    sim::install_core_rules(*o);
    (void)sim::install_engine_systems(*o, const_cast<World&>(w).rules, &*w.map, w.graph);
    const sim::GameState& m = o->state();
    EXPECT_TRUE(m.diplomacy.built);
    for (const world::Relation& r : m.campaign.relations)
        if (r.type == "alliance") EXPECT_NE(sim::treaty_in_force(m, "alliance", r.a, r.b), nullptr);
    for (const sim::Treaty& t : m.treaties) EXPECT_FALSE(t.clauses.empty()) << t.type;
    EXPECT_TRUE(m.diplomacy.violations.empty()) << "the migration invents no violation";
    EXPECT_EQ(m.campaign.relations.size(), s.campaign.relations.size());
    expect_invariants(m);
    fs::remove_all(dir);
}

// Determinism and stability: two campaigns with the same seed are the same; the invariants hold; no alliance flips back
// and forth between two states.
TEST(Diplomacy36, TwoYearsOfCampaignAreDeterministicAndStable) {
    NEED_WORLD();
    auto a = make_game(w, 7);
    auto b = make_game(w, 7);
    a->advance(365 * 2);
    b->advance(365 * 2);
    EXPECT_EQ(a->checksum(), b->checksum());
    const sim::GameState& s = a->state();
    EXPECT_EQ(s.treaties.size(), b->state().treaties.size());
    EXPECT_EQ(s.diplomacy.archive.size(), b->state().diplomacy.archive.size());
    EXPECT_EQ(s.diplomacy.violations.size(), b->state().diplomacy.violations.size());
    EXPECT_EQ(s.diplomacy.trust, b->state().diplomacy.trust);
    expect_invariants(s);
    std::map<std::string, int> formed;
    auto count = [&](const sim::Treaty& t) {
        if (t.type == "alliance" && t.source == "game") ++formed[std::min(t.a, t.b) + "|" + std::max(t.a, t.b)];
    };
    for (const sim::Treaty& t : s.treaties) count(t);
    for (const sim::Treaty& t : s.diplomacy.archive) count(t);
    for (const auto& [pair, n] : formed) EXPECT_LE(n, 1) << pair << ": an alliance made again within two years";
}
