// ED-3.7 (docs/reports/ED_3_7_CHRONICLE_REPORT.md): the memory of the world. The bootstrap of 1444 (a situation, never a
// founding of every state), one event per fact with its source and the names of its day, episodes (a founding with its
// territory and recognition, a war with its battles, peace and cessions), no history from an operation undone, the
// dissolved states, the past map, queries, the saves (format 34, the migration from 33, idempotence), and that recording
// changes nothing in the simulation; on the 1444 campaign with the real rules and the real map.
#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>
#include <map>
#include <set>

#include "save_test_support.hpp"
#include "sim/chronicle.hpp"
#include "sim/diplomacy.hpp"
#include "sim/engine.hpp"
#include "sim/invariants.hpp"
#include "sim/military.hpp"
#include "sim/save.hpp"
#include "sim/state_formation.hpp"
#include "sim/statehood.hpp"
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

std::unique_ptr<sim::Simulation> make_game(const World& w, std::uint64_t seed = 1444, const sim::EngineRules* rules = nullptr) {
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
    (void)sim::install_engine_systems(*s, const_cast<sim::EngineRules&>(rules ? *rules : w.rules), &*w.map, w.graph);
    return s;
}
sim::StateContext sctx(const World& w) {
    return {&*w.rules.states, w.rules.statehood.get(), &*w.rules.politics, w.rules.dynasty.get(), w.rules.economy ? &*w.rules.economy : nullptr,
            &*w.rules.military, w.graph.get(), &*w.rules.rebellion, &*w.rules.diplomacy};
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
std::string not_capital(const sim::GameState& s, const std::string& tag) {
    const std::string capital = s.campaign.nation(tag)->capital;
    for (const std::string& id : owned(s, tag))
        if (id != capital) return id;
    return {};
}

std::vector<const sim::ChronicleEvent*> of_kind(const sim::GameState& s, const std::string& kind) {
    std::vector<const sim::ChronicleEvent*> out;
    for (const sim::ChronicleEvent& e : s.chronicle.events)
        if (e.kind == kind) out.push_back(&e);
    return out;
}
std::vector<const sim::ChronicleEvent*> all(const sim::GameState& s, sim::ChronicleQuery q) {
    return sim::query_chronicle(s, q, 0, 1000000).events;
}

}  // namespace

// The start: one situation of the scenario (provenance scenario, not verified), the states it holds and its wars,
// never a founding; the gaps said; invariants.
TEST(Chronicle37, ANewGameStartsFromTheSituationOfTheScenarioNotFromFoundings) {
    NEED_WORLD();
    auto g = make_game(w);
    const sim::GameState& s = g->state();
    const sim::ChronicleState& c = s.chronicle;
    ASSERT_TRUE(c.built);
    ASSERT_FALSE(c.events.empty());
    const sim::ChronicleEvent& boot = c.events.front();
    EXPECT_EQ(boot.kind, "campaign_start");
    EXPECT_EQ(boot.day, s.start_day);
    EXPECT_EQ(boot.provenance, "scenario");
    EXPECT_EQ(boot.reliability, "unverified");
    EXPECT_EQ(sim::chronicle_title(s, boot), "Situazione iniziale della campagna — 1444");
    EXPECT_TRUE(of_kind(s, "state_founded").empty()) << "no state is founded on the first day";
    std::set<std::string> landed;
    for (const auto& [id, p] : s.campaign.provinces)
        if (!p.owner.empty()) landed.insert(p.owner);
    EXPECT_EQ(of_kind(s, "initial_state").size(), landed.size());
    for (const sim::ChronicleEvent* e : of_kind(s, "initial_state")) {
        EXPECT_EQ(e->episode, boot.id);
        EXPECT_EQ(e->provenance, "scenario");
    }
    std::size_t wars = 0;
    for (const world::Relation& r : s.campaign.relations) wars += r.type == "war" ? 1 : 0;
    EXPECT_EQ(of_kind(s, "war_at_start").size(), wars);
    EXPECT_EQ(c.open_wars.size(), wars);
    ASSERT_FALSE(c.gaps.empty());
    EXPECT_EQ(c.gaps.front().source, "scenario");
    expect_invariants(s);
}

// A political fact enters once, with the names of its day: a renamed state keeps its old name in the old events.
TEST(Chronicle37, PoliticalFactsEnterOnceWithTheNamesOfTheirDay) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::string before = s.campaign.nation("POR")->name;
    g->advance(10);
    const std::size_t events = s.chronicle.events.size();
    ASSERT_TRUE(sim::rename_state(s, "POR", "Regno Unito di Prova", "Prova", "regno", "prova").ok);
    ASSERT_GT(s.chronicle.events.size(), events);
    const sim::ChronicleEvent& renamed = s.chronicle.events.back();
    EXPECT_EQ(renamed.kind, "rename");
    EXPECT_EQ(renamed.category, "politics");
    EXPECT_EQ(renamed.source, "political");
    EXPECT_EQ(renamed.source_id, s.political_events.back().id);
    EXPECT_NE(sim::chronicle_title(s, renamed).find("Regno Unito di Prova"), std::string::npos);
    // The same fact published again is the same event.
    const std::size_t now = s.chronicle.events.size();
    sim::chronicle_political(s, s.political_events.back());
    EXPECT_EQ(s.chronicle.events.size(), now);
    // An event of 1444 still names Portugal as it was then.
    for (const sim::ChronicleEvent* e : of_kind(s, "initial_state"))
        if (e->subject == "POR") EXPECT_EQ(sim::chronicle_name(*e, "POR"), before);
    // A succession is the dynasty's.
    ASSERT_TRUE(w.rules.dynasty);
    (void)sim::succeed(s, *w.rules.dynasty, "FRA", "prova");
    const auto succ = of_kind(s, "succession");
    if (!succ.empty()) EXPECT_EQ(succ.back()->category, "dynasty");
    expect_invariants(s);
}

// A founding is an episode: the political event, the provinces it takes (ED-3.5), its recognition by the old state
// (one event, not two), its first arms (ED-3.4); the query by episode finds them all.
TEST(Chronicle37, AFoundingIsOneEpisodeWithItsTerritoryRecognitionAndArms) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    // Two neighbouring provinces of Castile, not its capital.
    const std::string capital = s.campaign.nation("CAS")->capital;
    std::vector<std::string> part;
    for (const std::string& p : owned(s, "CAS")) {
        if (p == capital || w.graph->index(p) < 0) continue;
        for (const int n : w.graph->neighbours(w.graph->index(p))) {
            const std::string x = w.graph->id(n);
            if (const world::ProvinceState* ps = s.campaign.state(x); ps && ps->owner == "CAS" && x != capital) {
                part = {p, x};
                break;
            }
        }
        if (!part.empty()) break;
    }
    ASSERT_EQ(part.size(), 2u);
    sim::FoundingRequest q;
    q.from = "CAS";
    q.provinces = part;
    q.origin = "secession";
    q.source = "agreement";
    q.cause = "prova";
    q.recognized_by_predecessor = true;
    const sim::ChangeResult r = sim::found_state(s, sctx(w), q);
    ASSERT_TRUE(r.ok) << r.reason;
    const auto founded = of_kind(s, "state_founded");
    ASSERT_EQ(founded.size(), 1u);
    const sim::ChronicleEvent& f = *founded.front();
    EXPECT_EQ(f.category, "states");
    EXPECT_GE(f.importance, sim::kImportant);
    // The provinces of the founding: a territorial event in the same episode, linked to it.
    bool territory = false;
    for (const sim::ChronicleEvent& e : s.chronicle.events)
        if (e.source == "territorial" && e.episode == f.id) {
            territory = true;
            for (const std::string& p : part) EXPECT_TRUE(std::binary_search(e.provinces.begin(), e.provinces.end(), p));
        }
    if (!territory)
        for (const sim::ChronicleEvent& e : s.chronicle.events)
            if (e.id > f.id - 5) ADD_FAILURE() << e.id << " " << e.source << " " << e.kind << " ep=" << e.episode << " rel=" << (e.related.empty() ? 0 : e.related[0]);
    EXPECT_TRUE(territory);
    // Recognition by the old state: the political event of ED-3.3 is the only one (the record of ED-3.6 joins it).
    std::size_t recognitions = 0;
    for (const sim::ChronicleEvent& e : s.chronicle.events)
        if ((e.kind == "recognition" || e.kind == "recognition_recognized") && (e.subject == f.subject || std::count(e.others.begin(), e.others.end(), f.subject)))
            ++recognitions;
    EXPECT_LE(recognitions, 1u);
    sim::ChronicleQuery byep;
    byep.episode = f.id;
    EXPECT_GE(all(s, byep).size(), 2u);
    sim::ChronicleQuery bystate;
    bystate.state = f.subject;
    EXPECT_GE(all(s, bystate).size(), 2u);
    expect_invariants(s);
}

// A war: declaration, a battle that counts (a skirmish does not), an occupation, the peace with its cession, the end;
// all in one episode, the peace linked to the cession and the end linked to the peace.
TEST(Chronicle37, AWarIsAnEpisodeFromDeclarationToPeace) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    ASSERT_TRUE(sim::declare_war_on(s, *w.rules.diplomacy, *w.rules.military, "CAS", "POR").ok);
    sim::observe_wars(s);
    const auto declared = of_kind(s, "war_declared");
    ASSERT_FALSE(declared.empty());
    const std::uint64_t war = declared.back()->war;
    EXPECT_EQ(war, declared.back()->id);
    const std::string p = not_capital(s, "POR");
    sim::Battle big;
    big.id = 900001;
    big.province = p;
    big.attacker = "CAS";
    big.defender = "POR";
    big.attacker_losses = 1200;
    big.defender_losses = 2400;
    sim::chronicle_battle(s, big, true, 9000, 7000);
    sim::Battle small = big;
    small.id = 900002;
    sim::chronicle_battle(s, small, true, 300, 200);
    const auto battles = of_kind(s, "battle");
    ASSERT_EQ(battles.size(), 1u) << "a skirmish is not history";
    EXPECT_EQ(battles.front()->war, war);
    EXPECT_NE(sim::chronicle_title(s, *battles.front()).find("vince"), std::string::npos);
    world::ProvinceState& ps = s.campaign.provinces.at(p);
    ps.controller = "CAS";
    s.taken_from[p] = "POR";
    sim::record_province_change(s, p, {s.today, "controller", 0, 0, "", "CAS"});
    EXPECT_FALSE(of_kind(s, "occupation").empty());
    ASSERT_TRUE(sim::apply_treaty(s, *w.rules.military, "CAS", "POR", {{"cede_province", p, "CAS"}}).ok);
    const auto peace = of_kind(s, "peace_signed");
    ASSERT_FALSE(peace.empty());
    EXPECT_EQ(peace.back()->war, war);
    const auto cession = of_kind(s, "cession");
    ASSERT_FALSE(cession.empty());
    const bool linked = std::count(peace.back()->related.begin(), peace.back()->related.end(), cession.back()->id) > 0 ||
                        std::count(cession.back()->related.begin(), cession.back()->related.end(), peace.back()->id) > 0;
    EXPECT_TRUE(linked) << "the cession and its peace are linked";
    sim::observe_wars(s);
    const auto ended = of_kind(s, "war_ended");
    ASSERT_FALSE(ended.empty());
    EXPECT_EQ(ended.back()->war, war);
    EXPECT_EQ(ended.back()->treaty, peace.back()->treaty);
    sim::ChronicleQuery q;
    q.war = war;
    const auto story = all(s, q);
    std::set<std::string> kinds;
    for (const sim::ChronicleEvent* e : story) kinds.insert(e->kind);
    for (const char* k : {"war_declared", "battle", "peace_signed", "war_ended"}) EXPECT_TRUE(kinds.count(k)) << k;
    sim::ChronicleQuery t;
    t.treaty = peace.back()->treaty;
    EXPECT_FALSE(all(s, t).empty());
    expect_invariants(s);
}

// An operation undone leaves no history; a refused transfer neither.
TEST(Chronicle37, AnOperationUndoneLeavesNoHistory) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::size_t before = s.chronicle.events.size();
    const std::string p = not_capital(s, "POR");
    {
        sim::TerritorialEvent header;
        header.kind = "transfer";
        header.category = "political";
        header.cause = "prova annullata";
        sim::TerritoryScope scope(s, header);
        sim::record_province_change(s, p, {s.today, "owner", 0, 0, "POR", "CAS"});
        sim::record_province_change(s, p, {s.today, "owner", 0, 0, "CAS", "POR"});  // back where it was
    }
    EXPECT_EQ(s.chronicle.events.size(), before);
    sim::TransferRequest q;
    q.provinces = {"provincia_che_non_esiste"};
    q.to = "CAS";
    q.kind = "cession";
    q.cause = "prova";
    EXPECT_FALSE(sim::transfer_provinces(s, q).ok);
    EXPECT_EQ(s.chronicle.events.size(), before);
    expect_invariants(s);
}

// Diplomacy: treaties signed and ended, a violation, recognitions; an ended treaty stays readable by its id.
TEST(Chronicle37, TreatiesViolationsAndRecognitionsAreRemembered) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::DiplomacyRules& d = *w.rules.diplomacy;
    sim::form_alliance(s, "CAS", "POR", "prova");
    ASSERT_TRUE(sim::end_alliance(s, "CAS", "POR", "terminated", "prova"));
    ASSERT_TRUE(sim::grant_access(s, d, "POR", "CAS", d.treaties.access_months.front()).ok);
    ASSERT_TRUE(sim::revoke_access(s, d, "POR", "CAS").ok);
    ASSERT_TRUE(sim::withdraw_recognition(s, d, "FRA", "COR").ok);
    EXPECT_EQ(of_kind(s, "alliance_signed").size(), 1u);
    EXPECT_EQ(of_kind(s, "alliance_terminated").size(), 1u);
    EXPECT_FALSE(of_kind(s, "military_access_signed").empty());
    EXPECT_EQ(of_kind(s, "violation").size(), s.diplomacy.violations.size());
    bool withdrawn = false;  // a state of the scenario: the political event of ED-3.3, joined by the record of ED-3.6
    for (const sim::ChronicleEvent* e : of_kind(s, "recognition_refused")) withdrawn = withdrawn || (e->subject == "COR" && !e->others.empty() && e->others[0] == "FRA");
    EXPECT_TRUE(withdrawn);
    EXPECT_TRUE(of_kind(s, "recognition_revoked").empty()) << "one fact, one event";
    const std::uint64_t ended = of_kind(s, "alliance_terminated").front()->treaty;
    EXPECT_EQ(sim::treaty_in_force(s, "alliance", "CAS", "POR"), nullptr);
    sim::ChronicleQuery q;
    q.treaty = ended;
    EXPECT_EQ(all(s, q).size(), 2u) << "signed and ended, after the treaty left the registry of treaties in force";
    expect_invariants(s);
}

// A dissolved state keeps its history and its name; the past map gives its provinces back to it, without touching the world.
TEST(Chronicle37, ADissolvedStateKeepsItsHistoryAndThePastMapShowsIt) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::string name = s.campaign.nation("POR")->name;
    g->advance(3);
    const int before = s.today;
    g->advance(2);
    const std::vector<std::string> por = owned(s, "POR");
    sim::TransferRequest q;
    q.provinces = por;
    q.to = "CAS";
    q.kind = "annexation";
    q.category = "diplomatic";
    q.cause = "prova";
    q.source = "treaty";
    ASSERT_TRUE(sim::transfer_provinces(s, q).ok);
    ASSERT_TRUE(sim::dissolve_state(s, "POR", {"prova", "dissolution", {"CAS"}, "CAS", {}}).ok);
    sim::ChronicleQuery byp;
    byp.state = "POR";
    const auto story = all(s, byp);
    ASSERT_FALSE(story.empty());
    bool dissolved = false;
    for (const sim::ChronicleEvent* e : story) {
        dissolved = dissolved || e->kind == "state_dissolved";
        EXPECT_EQ(sim::chronicle_name(*e, "POR"), name);
    }
    EXPECT_TRUE(dissolved);
    const std::uint64_t checksum = g->checksum();
    const sim::PastMap past = sim::past_map(s, before);
    EXPECT_TRUE(past.complete) << past.note;
    for (const std::string& p : por) {
        const auto it = past.owner.find(p);
        ASSERT_NE(it, past.owner.end()) << p;
        EXPECT_EQ(it->second, "POR");
        EXPECT_EQ(s.campaign.state(p)->owner, "CAS") << "the past is read, the world stays";
    }
    EXPECT_EQ(g->checksum(), checksum);
    sim::ChronicleQuery byprov;
    byprov.province = por.front();
    EXPECT_FALSE(all(s, byprov).empty());
    expect_invariants(s);
}

// Queries: filters combine, the text search finds names, pages put together are the whole list, newest first reverses.
TEST(Chronicle37, QueriesFilterSearchAndPageConsistently) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    g->advance(400);
    const std::size_t n = s.chronicle.events.size();
    ASSERT_GT(n, 10u);
    sim::ChronicleQuery any;
    const auto everything = all(s, any);
    ASSERT_EQ(everything.size(), n);
    std::vector<const sim::ChronicleEvent*> paged;
    for (std::size_t off = 0;; off += 7) {
        const sim::ChroniclePage page = sim::query_chronicle(s, any, off, 7);
        EXPECT_EQ(page.total, n);
        if (page.events.empty()) break;
        paged.insert(paged.end(), page.events.begin(), page.events.end());
    }
    EXPECT_EQ(paged, everything);
    sim::ChronicleQuery newest;
    newest.newest_first = true;
    auto reversed = all(s, newest);
    std::reverse(reversed.begin(), reversed.end());
    EXPECT_EQ(reversed, everything);
    sim::ChronicleQuery period;
    period.from = s.start_day + 30;
    period.to = s.start_day + 200;
    for (const sim::ChronicleEvent* e : all(s, period)) {
        EXPECT_GE(e->day, period.from);
        EXPECT_LE(e->day, period.to);
    }
    sim::ChronicleQuery combined;
    combined.categories = {"diplomacy", "war"};
    combined.min_importance = sim::kNormal;
    for (const sim::ChronicleEvent* e : all(s, combined)) {
        EXPECT_TRUE(e->category == "diplomacy" || e->category == "war");
        EXPECT_GE(e->importance, sim::kNormal);
    }
    sim::ChronicleQuery text;
    text.text = "PORTOGALLO";
    const auto found = all(s, text);
    EXPECT_FALSE(found.empty()) << "the name of Portugal is found whatever its case";
    sim::ChronicleQuery none;
    none.state = "ZZZ";
    EXPECT_TRUE(all(s, none).empty());
    expect_invariants(s);
}

// Recording changes nothing: the same campaign with the chronicle turned off reaches the same checksum. Since ED-3.8 the
// chronicle is also the source of the states' memory (sim/strategy.hpp), an input by design: the invariant holds for the
// engine without strategy, and with strategy a game without chronicle has no memory at all.
TEST(Chronicle37, RecordingTheHistoryChangesNothingInTheSimulation) {
    NEED_WORLD();
    {
        auto with = make_game(w, 7);
        auto without = make_game(w, 7);
        without->state().chronicle = sim::ChronicleState{};
        with->advance(365);
        without->advance(365);
        EXPECT_FALSE(sim::strategic_memory(with->state()).pairs.empty()) << "ED-3.8: the states remember what the chronicle recorded";
        EXPECT_TRUE(sim::strategic_memory(without->state()).pairs.empty());
    }
    sim::EngineRules rules = w.rules;
    auto off = std::make_shared<sim::StrategyRules>(rules.strategy ? *rules.strategy : sim::StrategyRules{});
    off->enabled = false;
    rules.strategy = off;
    auto a = make_game(w, 7, &rules);
    auto b = make_game(w, 7, &rules);
    b->state().chronicle = sim::ChronicleState{};  // never built: records nothing
    a->advance(365);
    b->advance(365);
    EXPECT_EQ(a->checksum(), b->checksum());
    EXPECT_GT(a->state().chronicle.events.size(), 300u);
    EXPECT_TRUE(b->state().chronicle.events.empty());
    EXPECT_EQ(a->state().political_events.size(), b->state().political_events.size());
    EXPECT_EQ(a->state().territory.events.size(), b->state().territory.events.size());
    EXPECT_EQ(a->state().treaties.size(), b->state().treaties.size());
}

// Determinism: the same seed gives the same history, event by event; the indices rebuilt agree with those kept.
TEST(Chronicle37, TheSameSeedGivesTheSameHistoryAndTheIndicesRebuildAlike) {
    NEED_WORLD();
    auto a = make_game(w, 7);
    auto b = make_game(w, 7);
    a->advance(365 * 2);
    b->advance(365 * 2);
    const auto& x = a->state().chronicle.events;
    const auto& y = b->state().chronicle.events;
    ASSERT_EQ(x.size(), y.size());
    for (std::size_t i = 0; i < x.size(); ++i) {
        EXPECT_EQ(x[i].day, y[i].day);
        EXPECT_EQ(x[i].kind, y[i].kind);
        EXPECT_EQ(x[i].subject, y[i].subject);
        EXPECT_EQ(x[i].importance, y[i].importance);
        EXPECT_EQ(sim::chronicle_title(a->state(), x[i]), sim::chronicle_title(b->state(), y[i]));
    }
    sim::GameState& s = a->state();
    const std::vector<std::string> search = s.chronicle.search;
    const std::size_t keys = s.chronicle.by_key.size(), states = s.chronicle.by_state.size();
    sim::index_chronicle(s);
    EXPECT_EQ(s.chronicle.search, search);
    EXPECT_EQ(s.chronicle.by_key.size(), keys);
    EXPECT_EQ(s.chronicle.by_state.size(), states);
    std::set<std::string> facts;
    for (const sim::ChronicleEvent& e : x)
        if (e.source_id) EXPECT_TRUE(facts.insert(e.source + ":" + std::to_string(e.source_id)).second) << "fact recorded twice: " << e.source << " " << e.source_id;
    expect_invariants(s);
}

// Format 34: the history back as it was, nothing added by loading, saved again the same; a format 33 save rebuilds it as a
// migration (the registries it holds, the gaps declared), and building again adds nothing.
TEST(Chronicle37, Format34KeepsTheHistoryAndFormat33IsRebuiltWithoutInventing) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    g->advance(200);
    ASSERT_TRUE(sim::rename_state(s, "POR", "Regno Unito di Prova", "Prova", "regno", "prova").ok);  // at least one political event
    ASSERT_TRUE(sim::declare_war_on(s, *w.rules.diplomacy, *w.rules.military, "CAS", "POR").ok);
    g->advance(2);
    const auto dir = test::temp_dir("chronicle37_save");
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
    ASSERT_EQ(x.chronicle.events.size(), s.chronicle.events.size()) << "loading adds nothing";
    for (std::size_t i = 0; i < x.chronicle.events.size(); ++i) {
        EXPECT_EQ(x.chronicle.events[i].id, s.chronicle.events[i].id);
        EXPECT_EQ(sim::chronicle_title(x, x.chronicle.events[i]), sim::chronicle_title(s, s.chronicle.events[i]));
        EXPECT_EQ(x.chronicle.events[i].names, s.chronicle.events[i].names);
    }
    EXPECT_EQ(x.chronicle.open_wars, s.chronicle.open_wars);
    EXPECT_EQ(b->checksum(), g->checksum());
    expect_invariants(x);
    // Continued after loading: the history goes on from where it was, without repeating anything. (The same game never
    // saved is not compared: the simulation itself diverges after a load, also with the chronicle off — see the disabled
    // test below and the report.)
    const std::size_t loaded = b->state().chronicle.events.size();
    b->advance(60);
    EXPECT_GE(b->state().chronicle.events.size(), loaded);
    expect_invariants(b->state());
    ASSERT_TRUE(sim::write_save(*b, {}, dir / "b.json", error)) << error;
    auto c = sim::load_save(dir / "b.json", kRepo, error, warnings);
    ASSERT_TRUE(c.has_value()) << error;
    sim::install_core_rules(*c);
    (void)sim::install_engine_systems(*c, const_cast<World&>(w).rules, &*w.map, w.graph);
    EXPECT_EQ(c->state().chronicle.events.size(), b->state().chronicle.events.size()) << "a second cycle adds nothing";
    expect_invariants(c->state());
    // Format 33: no block "chronicle".
    nlohmann::json old;
    {
        std::ifstream in(dir / "a.json");
        in >> old;
    }
    old["meta"]["format"] = 33;
    old["state"].erase("chronicle");
    test::reseal_save(old);
    {
        std::ofstream out(dir / "old.json");
        out << old.dump();
    }
    sim::SaveMeta read;
    auto o = sim::load_save(dir / "old.json", kRepo, error, warnings, &read);
    ASSERT_TRUE(o.has_value()) << error;
    EXPECT_EQ(read.migrated_from, 33);
    EXPECT_FALSE(o->state().chronicle.built);
    sim::install_core_rules(*o);
    (void)sim::install_engine_systems(*o, const_cast<World&>(w).rules, &*w.map, w.graph);
    sim::GameState& m = o->state();
    ASSERT_TRUE(m.chronicle.built);
    EXPECT_EQ(m.chronicle.migrated_from, 33);
    EXPECT_EQ(m.chronicle.events.front().kind, "campaign_start");
    EXPECT_EQ(m.chronicle.events.front().reliability, "incomplete");
    std::size_t political = 0;
    for (const sim::ChronicleEvent& e : m.chronicle.events) {
        if (e.source == "political") ++political;
        if (e.kind != "campaign_start") EXPECT_EQ(e.provenance, "migration") << e.kind;
        EXPECT_NE(e.kind, "battle") << "no battle is invented: they had no registry";
    }
    EXPECT_EQ(political, m.political_events.size()) << "every political event of the save, once";
    EXPECT_GT(political, 0u);
    bool war_gap = false;
    for (const sim::ChronicleGap& gap : m.chronicle.gaps) war_gap = war_gap || gap.source == "war";
    EXPECT_TRUE(war_gap) << "the wars of the past are a declared gap";
    EXPECT_FALSE(of_kind(m, "war_in_progress").empty()) << "the open war is known, from the migration";
    const std::size_t built = m.chronicle.events.size();
    sim::build_chronicle(m, 33);
    EXPECT_EQ(m.chronicle.events.size(), built) << "building again adds nothing";
    expect_invariants(m);
    fs::remove_all(dir);
}

// Found during ED-3.7, fixed in ED-3.7B (format 35, the route of each march saved; tests/test_continuity.cpp): a game
// saved, loaded and continued is the same game as the one never saved, with its chronicle, with and without a war.
TEST(Chronicle37, AGameContinuedAfterLoadingIsTheSameGameWithItsChronicle) {
    NEED_WORLD();
    for (const bool war : {true, false}) {
        auto g = make_game(w);
        sim::GameState& s = g->state();
        g->advance(200);
        if (war) ASSERT_TRUE(sim::declare_war_on(s, *w.rules.diplomacy, *w.rules.military, "CAS", "POR").ok);
        g->advance(2);
        const auto dir = test::temp_dir("chronicle37_probe");
        fs::remove_all(dir);
        fs::create_directories(dir);
        std::string error;
        ASSERT_TRUE(sim::write_save(*g, {}, dir / "a.json", error)) << error;
        std::vector<std::string> warnings;
        auto b = sim::load_save(dir / "a.json", kRepo, error, warnings);
        ASSERT_TRUE(b.has_value()) << error;
        sim::install_core_rules(*b);
        (void)sim::install_engine_systems(*b, const_cast<World&>(w).rules, &*w.map, w.graph);
        g->advance(60);
        b->advance(60);
        EXPECT_EQ(b->checksum(), g->checksum()) << "war " << war;
        ASSERT_EQ(b->state().chronicle.events.size(), g->state().chronicle.events.size()) << "war " << war;
        for (std::size_t i = 0; i < g->state().chronicle.events.size(); ++i) {
            const sim::ChronicleEvent &x = g->state().chronicle.events[i], &y = b->state().chronicle.events[i];
            EXPECT_TRUE(x.id == y.id && x.day == y.day && x.kind == y.kind && x.importance == y.importance && x.related == y.related) << "war " << war << ", event " << x.id;
        }
        fs::remove_all(dir);
    }
}

// Found by the stress benchmark: a title is made for any kind of any category, never an exception (an economic event
// that is not a crisis took a substring past its end).
TEST(Chronicle37, EveryKindOfEveryCategoryHasATitle) {
    sim::GameState s;
    for (const std::string& cat : sim::chronicle_categories())
        for (const char* kind : {"", "x", "stress", "crisis_", "crisis_end", "_end", "war_declared", "cession"}) {
            sim::ChronicleEvent e;
            e.category = cat;
            e.kind = kind;
            e.subject = "CAS";
            for (const char* source : {"", "political", "territorial", "treaty", "treaty_end", "violation", "recognition", "heraldry"}) {
                e.source = source;
                EXPECT_NO_THROW({ EXPECT_FALSE(sim::chronicle_title(s, e).empty()) << cat << " " << kind << " " << source; });
            }
        }
}

// ED-3.7B.5: a war declared and ended before the daily observer looked is told, declared and ended, once; looking again
// adds nothing.
TEST(Chronicle37, AWarOpenedAndClosedTheSameDayIsToldOnce) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    g->advance(3);
    const std::size_t declared_before = of_kind(s, "war_declared").size(), ended_before = of_kind(s, "war_ended").size();
    ASSERT_TRUE(sim::declare_war_on(s, *w.rules.diplomacy, *w.rules.military, "CAS", "POR").ok);
    ASSERT_TRUE(sim::apply_treaty(s, *w.rules.military, "CAS", "POR", {{"status_quo", "", ""}}).ok);
    sim::observe_wars(s);
    const auto declared = of_kind(s, "war_declared");
    const auto ended = of_kind(s, "war_ended");
    ASSERT_EQ(declared.size(), declared_before + 1);
    ASSERT_EQ(ended.size(), ended_before + 1);
    EXPECT_EQ(declared.back()->subject, "CAS");
    EXPECT_EQ(ended.back()->war, declared.back()->id);
    EXPECT_EQ(ended.back()->episode, declared.back()->id);
    EXPECT_NE(std::find(ended.back()->related.begin(), ended.back()->related.end(), declared.back()->id), ended.back()->related.end());
    sim::observe_wars(s);
    g->advance(2);
    std::size_t cas_por = 0;
    for (const sim::ChronicleEvent* e : of_kind(s, "war_declared"))
        if (e->subject == "CAS" && !e->others.empty() && e->others[0] == "POR") ++cas_por;
    EXPECT_EQ(cas_por, 1u) << "told once";
    expect_invariants(s);
}

// ED-3.7B.5: the text search ignores case and accents of Latin letters ("Ō" finds "ō", "citta" finds "Città"); only the
// index is folded, the event keeps its words.
TEST(Chronicle37, TheSearchIgnoresCaseAndAccents) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    sim::ChronicleEvent e;
    e.day = s.today;
    e.category = "other";
    e.kind = "test";
    e.subject = "CAS";
    e.cause = "rivolta di ōuchi nella Città";
    const std::uint64_t id = sim::publish(s, e);
    ASSERT_NE(id, 0u);
    for (const char* text : {"Ōuchi", "OUCHI", "ouchi", "citta", "CITTÀ", "Città"}) {
        sim::ChronicleQuery q;
        q.text = text;
        const sim::ChroniclePage p = sim::query_chronicle(s, q, 0, 10);
        bool found = false;
        for (const sim::ChronicleEvent* x : p.events) found = found || x->id == id;
        EXPECT_TRUE(found) << text;
    }
    EXPECT_EQ(sim::chronicle_event(s, id)->cause, "rivolta di ōuchi nella Città");
}

// --- ED-3.7B.3: importance by scope. Forced cases: events built by the test, not by the simulation, so that each scope
// is met exactly; the shares are computed here as the chronicle computes them (development of the provinces).
namespace {
long long dev_of(const sim::GameState& s, const std::string& p) {
    const auto e = s.provinces.find(p);
    return e != s.provinces.end() ? e->second.development : 1;
}
// Provinces of `tag` until their share of the world's development reaches `permille` thousandths.
std::vector<std::string> provinces_worth(const sim::GameState& s, const std::string& tag, long long permille) {
    long long world = 0, sum = 0;
    for (const auto& [id, p] : s.campaign.provinces) world += dev_of(s, id);
    std::vector<std::string> out;
    for (const auto& [id, p] : s.campaign.provinces) {
        if (p.owner != tag) continue;
        if (!out.empty() && sum * 1000 / world >= permille) break;
        out.push_back(id);
        sum += dev_of(s, id);
    }
    EXPECT_GE(sum * 1000 / world, permille) << tag << " holds too little for the forced case";
    return out;
}
int forced_cession(sim::GameState& s, std::uint64_t id, const std::vector<std::string>& provinces) {
    sim::TerritorialEvent t;
    t.id = id;
    t.day = s.today;
    t.kind = "cession";
    t.state = "OTT";
    t.recipient = "FRA";
    t.source = "simulation";
    for (const std::string& p : provinces) t.changes.push_back({p, "OTT", "FRA", "", ""});
    sim::chronicle_territorial(s, t);
    return s.chronicle.events.back().importance;
}
int forced_political(sim::GameState& s, std::uint64_t id, const std::string& kind, const std::string& state, const std::vector<std::string>& provinces) {
    sim::PoliticalEvent p;
    p.id = id;
    p.day = s.today;
    p.kind = kind;
    p.state = state;
    p.provinces = provinces;
    sim::chronicle_political(s, p);
    EXPECT_EQ(s.chronicle.events.back().source_id, id);
    return s.chronicle.events.back().importance;
}
}  // namespace

TEST(Chronicle37B, ForcedCessionsWeighByTheTerritoryTheyMove) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::ChronicleRules& r = sim::chronicle_rules(s);
    const auto small = provinces_worth(s, "OTT", 0);
    EXPECT_EQ(forced_cession(s, 990001, {small.front()}), sim::kNormal) << "one province";
    EXPECT_EQ(forced_cession(s, 990002, provinces_worth(s, "OTT", r.major_transfer_permille)), sim::kMajor);
    EXPECT_EQ(forced_cession(s, 990003, provinces_worth(s, "OTT", r.epochal_transfer_permille)), sim::kEpochal);
    // The same cession recorded again is the same event, with the same importance.
    const std::size_t n = s.chronicle.events.size();
    (void)forced_cession(s, 990003, provinces_worth(s, "OTT", r.epochal_transfer_permille));
    EXPECT_EQ(s.chronicle.events.size(), n);
}

TEST(Chronicle37B, ForcedStatesBornAndEndedWeighByTheirSize) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::ChronicleRules& r = sim::chronicle_rules(s);
    const std::vector<std::string> one = {provinces_worth(s, "OTT", 0).front()};
    EXPECT_EQ(forced_political(s, 990101, "state_founded", "XFA", one), sim::kImportant) << "a founding of one province";
    EXPECT_EQ(forced_political(s, 990102, "independence", "XFB", provinces_worth(s, "OTT", r.major_state_permille)), sim::kMajor);
    EXPECT_EQ(forced_political(s, 990103, "unification", "XFC", provinces_worth(s, "OTT", r.epochal_state_permille)), sim::kEpochal);
    EXPECT_EQ(forced_political(s, 990104, "state_dissolved", "XFD", one), sim::kImportant) << "a small state ends";
    EXPECT_EQ(forced_political(s, 990105, "state_dissolved", "XFE", provinces_worth(s, "OTT", r.epochal_state_permille)), sim::kEpochal);
    // A revolution: important; in a great power one level more.
    EXPECT_EQ(forced_political(s, 990106, "regime", "XFF", {}), sim::kImportant);
    EXPECT_EQ(forced_political(s, 990107, "regime", "OTT", {}), sim::kMajor);
}

TEST(Chronicle37B, ForcedWarsWeighByTheirWholeEpisodeAndPeacesNeverCountTheTerritoryTwice) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::ChronicleRules& r = sim::chronicle_rules(s);
    // A minor war: two states, short, no territory: its end is as its declaration.
    ASSERT_TRUE(sim::declare_war_on(s, *w.rules.diplomacy, *w.rules.military, "CAS", "POR").ok);
    sim::observe_wars(s);
    const sim::ChronicleEvent declared = *of_kind(s, "war_declared").back();
    ASSERT_TRUE(sim::apply_treaty(s, *w.rules.military, "CAS", "POR", {{"status_quo", "", ""}}).ok);
    g->advance(1);
    ASSERT_FALSE(of_kind(s, "war_ended").empty());
    EXPECT_EQ(of_kind(s, "war_ended").back()->importance, declared.importance) << "a minor war";
    // A great war: the states of its episode reach great_war_states.
    std::string x, y;  // two states free to fight
    for (const auto& [p, q] : {std::make_pair("FRA", "NAV"), std::make_pair("MOL", "LIT"), std::make_pair("SVE", "NOR"), std::make_pair("MAM", "QAR")})
        if (sim::declare_war_on(s, *w.rules.diplomacy, *w.rules.military, p, q).ok) {
            x = p;
            y = q;
            break;
        }
    ASSERT_FALSE(x.empty());
    sim::observe_wars(s);
    const std::uint64_t root = of_kind(s, "war_declared").back()->id;
    const char* joiners[] = {"XJA", "XJB", "XJC", "XJD", "XJE"};  // only the chronicle's record of who joined
    for (int i = 0; i + 2 < r.great_war_states; ++i) {
        sim::ChronicleEvent j;
        j.day = s.today;
        j.category = "war";
        j.kind = "war_joined";
        j.subject = joiners[i];
        j.others = {y};
        j.war = root;
        j.episode = root;
        j.source = "war";
        (void)sim::publish(s, j);
    }
    ASSERT_TRUE(sim::apply_treaty(s, *w.rules.military, x, y, {{"status_quo", "", ""}}).ok);
    g->advance(1);
    EXPECT_GE(of_kind(s, "war_ended").back()->importance, sim::kImportant) << "a war of " << r.great_war_states << " states";
    EXPECT_LE(of_kind(s, "war_ended").back()->importance, sim::kMajor) << "the end of a war is never epochal";
    // A peace that moves a large territory is major, never epochal: its cession carries the territory.
    sim::Treaty t;
    t.id = 990201;
    t.type = "peace";
    t.a = "FRA";
    t.b = "OTT";
    t.since = s.today;
    t.source = "simulation";
    sim::TreatyClause c;
    c.kind = "cede_province";
    c.provinces = provinces_worth(s, "OTT", r.epochal_transfer_permille);
    t.clauses.push_back(c);
    sim::chronicle_treaty_signed(s, t);
    EXPECT_EQ(s.chronicle.events.back().kind, "peace_signed");
    EXPECT_EQ(s.chronicle.events.back().importance, sim::kMajor);
}

TEST(Chronicle37B, ForcedTheEndOfADynastyWeighsByItsState) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    EXPECT_EQ(forced_political(s, 990301, "dynasty_extinct", "XDA", {}), sim::kNormal) << "a state that holds nothing";
    EXPECT_EQ(forced_political(s, 990302, "dynasty_extinct", "OTT", {}), sim::kMajor) << "a great power";
}

// A war of several pairs is one episode: its scope is counted once, at the end of its last pair; the others end as they
// began (forced: two pairs, the second declared the same day, so it joins the first).
TEST(Chronicle37B, ForcedTheScopeOfAWarOfSeveralPairsIsCountedOnce) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    std::vector<std::pair<std::string, std::string>> pairs;
    for (const auto& [p, q] : {std::make_pair("MOL", "LIT"), std::make_pair("SVE", "LIT"), std::make_pair("NOR", "LIT"), std::make_pair("FRA", "NAV"), std::make_pair("POR", "NAV")})
        if (pairs.size() < 2 && (pairs.empty() || pairs[0].second == q) && sim::declare_war_on(s, *w.rules.diplomacy, *w.rules.military, p, q).ok) pairs.push_back({p, q});
    ASSERT_EQ(pairs.size(), 2u);
    sim::observe_wars(s);
    ASSERT_EQ(of_kind(s, "war_joined").size(), 1u);
    const std::uint64_t root = of_kind(s, "war_declared").back()->id;
    EXPECT_EQ(of_kind(s, "war_joined").back()->war, root);
    // Make the episode a great war: the states recorded in it reach great_war_states.
    for (int i = 0; i + 3 < sim::chronicle_rules(s).great_war_states; ++i) {
        sim::ChronicleEvent j;
        j.day = s.today;
        j.category = "war";
        j.kind = "war_joined";
        j.subject = "XK" + std::string(1, static_cast<char>('A' + i));
        j.others = {pairs[0].second};
        j.war = root;
        j.episode = root;
        j.source = "war";
        (void)sim::publish(s, j);
    }
    const int begun = sim::chronicle_event(s, root)->importance;
    ASSERT_TRUE(sim::apply_treaty(s, *w.rules.military, pairs[0].first, pairs[0].second, {{"status_quo", "", ""}}).ok);
    sim::observe_wars(s);
    EXPECT_EQ(of_kind(s, "war_ended").back()->importance, begun) << "not the last pair: as it began";
    ASSERT_TRUE(sim::apply_treaty(s, *w.rules.military, pairs[1].first, pairs[1].second, {{"status_quo", "", ""}}).ok);
    sim::observe_wars(s);
    EXPECT_GE(of_kind(s, "war_ended").back()->importance, std::max<int>(begun, sim::kImportant)) << "the last pair: the scope of the episode";
}

// Found by the test of the interface (ED-3.7B.4): a peace signed after the observer of wars looked (between two days) was
// not linked to the end of its war, told the day after as "without a recorded treaty".
TEST(Chronicle37B, AWarEndedTheDayAfterItsPeaceIsLinkedToIt) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    ASSERT_TRUE(sim::declare_war_on(s, *w.rules.diplomacy, *w.rules.military, "CAS", "POR").ok);
    g->advance(3);
    ASSERT_TRUE(sim::apply_treaty(s, *w.rules.military, "CAS", "POR", {{"status_quo", "", ""}}).ok);
    const auto peace = of_kind(s, "peace_signed");
    ASSERT_FALSE(peace.empty());
    g->advance(1);
    const auto ended = of_kind(s, "war_ended");
    ASSERT_FALSE(ended.empty());
    EXPECT_EQ(ended.back()->day, peace.back()->day + 1);
    EXPECT_EQ(ended.back()->treaty, peace.back()->treaty);
    EXPECT_NE(std::find(ended.back()->related.begin(), ended.back()->related.end(), peace.back()->id), ended.back()->related.end());
    EXPECT_EQ(ended.back()->cause, "trattato di pace");
}
