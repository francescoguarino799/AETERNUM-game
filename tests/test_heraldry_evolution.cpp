// ED-3.4 (docs/reports/phase-ed-3.4/ED_3_4_REPORT.md): the dynamic heraldry. The 38 scenarios of the brief, numbered
// as there, on the 1444 campaign with the real rules (data/rules/heraldry.json), the real catalogue
// (data/heraldry/catalog.json) and the real registry (data/heraldry/heraldry.json), plus regressions.
#include <gtest/gtest.h>

#include <algorithm>
#include <deque>
#include <fstream>
#include <set>

#include "game/emblems.hpp"
#include "game/state_card.hpp"
#include "heraldry/composition.hpp"
#include "heraldry/heraldry.hpp"
#include "save_test_support.hpp"
#include "sim/engine.hpp"
#include "sim/heraldry_evolution.hpp"
#include "sim/journal.hpp"
#include "sim/political_events.hpp"
#include "sim/politics.hpp"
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
const std::string kTag = "CAS";

struct World {
    sim::EngineRules rules;
    std::optional<world::WorldMap> map;
    std::shared_ptr<sim::MovementGraph> graph;
    std::optional<heraldry::Registry> registry;
};
const World* world_or_null() {
    static const std::unique_ptr<World> w = []() -> std::unique_ptr<World> {
        if (!fs::exists(kRepo / "data/geo/build/world.aegeo")) return nullptr;
        auto x = std::make_unique<World>();
        x->rules = sim::load_engine_rules(kRepo);
        std::string error;
        x->map = world::read_world_map(kRepo / "data/geo/build/world.aegeo", error);
        if (!x->map || !x->rules.heraldry || !x->rules.military || !x->rules.politics || !x->rules.statehood || !x->rules.states || !x->rules.diplomacy)
            return nullptr;
        x->graph = sim::build_engine_graph(*x->map, kRepo, x->rules);
        geo::IssueLog log;
        x->registry = heraldry::load_registry(kRepo / "data/heraldry/heraldry.json", log);
        return x->graph && x->registry ? std::move(x) : nullptr;
    }();
    return w.get();
}
#define NEED_WORLD()                                                   \
    const World* W = world_or_null();                                  \
    if (!W) GTEST_SKIP() << "world map not imported or rules missing"; \
    const World& w = *W

const heraldry::Catalog& catalog() {
    static const heraldry::Catalog c = [] {
        geo::IssueLog log;
        auto x = heraldry::load_catalog(kRepo / "data/heraldry/catalog.json", log);
        EXPECT_TRUE(x.has_value());
        return x ? *x : heraldry::Catalog{};
    }();
    return c;
}

sim::StateContext sctx(const World& w) {
    return {&*w.rules.states, w.rules.statehood.get(), &*w.rules.politics, w.rules.dynasty.get(), w.rules.economy ? &*w.rules.economy : nullptr,
            &*w.rules.military, w.graph.get(), &*w.rules.rebellion, &*w.rules.diplomacy};
}

std::unique_ptr<sim::Simulation> make_game(const World& w) {
    geo::IssueLog log;
    auto c = world::load_campaign(kRepo / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    setup.seed = 1444;
    auto s = std::make_unique<sim::Simulation>(std::move(*c), setup);
    sim::install_core_rules(*s);
    if (w.rules.economy) sim::install_economy(*s, *w.rules.economy, &*w.map);
    sim::install_military(*s, *w.rules.military, w.graph);
    sim::install_dynasties(*s, *w.rules.dynasty);
    sim::install_politics(*s, *w.rules.politics, *w.rules.dynasty);
    sim::install_statehood(*s, w.rules.statehood);
    sim::build_heraldry(s->state(), *w.rules.heraldry, w.rules.statehood.get());
    return s;
}

std::unique_ptr<sim::Simulation> make_engine_game(const World& w, bool heraldry = true) {
    geo::IssueLog log;
    auto camp = world::load_campaign(kRepo / "data/campaigns/world_1444/campaign.json", log);
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    setup.seed = 1444;
    auto s = std::make_unique<sim::Simulation>(std::move(*camp), setup);
    sim::install_core_rules(*s);
    sim::schedule_documented_events(*s);
    sim::EngineRules rules = w.rules;
    if (!heraldry) rules.heraldry.reset();
    (void)sim::install_engine_systems(*s, rules, &*w.map, w.graph);
    return s;
}

int update(const World& w, sim::GameState& s) { return sim::heraldry_update(s, *w.rules.heraldry, w.rules.statehood.get()); }

std::vector<std::string> neighbours(const World& w, const std::string& p) {
    std::vector<std::string> out;
    const int v = w.graph->index(p);
    if (v < 0) return out;
    for (const int n : w.graph->neighbours(v)) out.push_back(w.graph->id(n));
    return out;
}

// `n` connected provinces of `tag`, away from its capital and from `avoid`.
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

std::uint64_t free_character(const sim::GameState& s, const std::string& tag) {
    std::set<std::uint64_t> rulers;
    for (const auto& [t, c] : s.courts) rulers.insert(c.ruler);
    for (const auto& [id, ch] : s.characters)
        if (ch.alive() && ch.nation == tag && !rulers.count(id) && !ch.dynasty.empty()) return id;
    return 0;
}

sim::ChangeResult secede(sim::GameState& s, const sim::StateContext& c, const std::string& from, const std::vector<std::string>& provinces, std::uint64_t leader = 0,
                         const std::string& origin = "secession", const std::string& continuity = "new") {
    sim::FoundingRequest q;
    q.from = from;
    q.provinces = provinces;
    q.origin = origin;
    q.source = "agreement";
    q.cause = "prova";
    q.leader = leader;
    q.continuity = continuity;
    q.continuity_of = continuity == "new" ? std::string() : from;
    q.recognized_by_predecessor = true;
    return sim::found_state(s, c, q);
}

void annex_by_treaty(sim::GameState& s, const std::string& tag, const std::string& to) {
    for (auto& [id, p] : s.campaign.provinces)
        if (p.owner == tag) {
            sim::record_province_change(s, id, {s.today, "owner", 0, 0, tag, to});
            p.owner = to;
            p.controller.clear();
        }
}

std::size_t versions_of(const sim::GameState& s, const std::string& tag) { return sim::heraldic_history(s, tag).size(); }

// A state of the scenario with one province and a symbol in the registry (to dissolve and restore).
std::string small_state(const World& w, const sim::GameState& s, int provinces = 1) {
    std::map<std::string, int> held;
    for (const auto& [id, p] : s.campaign.provinces) ++held[p.owner];
    for (const world::Nation& n : s.campaign.nations) {
        if (held[n.tag] != provinces || n.tag == "VEN" || n.tag == kTag) continue;
        const auto b = w.rules.heraldry->base.find(n.entity_id);
        if (b == w.rules.heraldry->base.end()) continue;
        if (w.graph->index(n.capital) < 0) continue;
        return n.tag;
    }
    return "";
}

}  // namespace

TEST(HeraldryEvolution, RulesAndCatalogueLoad) {
    NEED_WORLD();
    const sim::HeraldryRules& r = *w.rules.heraldry;
    EXPECT_FALSE(r.regime_change.empty());
    EXPECT_EQ(r.founding.at("independence"), "movement");
    EXPECT_GE(r.catalog.tinctures.size(), 6u);
    EXPECT_NE(r.catalog.element("mullet"), nullptr);
    EXPECT_GT(r.base.size(), 290u) << "what the registry says of the scenario's symbols";
}

// --- identity ---------------------------------------------------------------------------------------------------------
// 1. Every active state has a valid heraldic identity.
TEST(HeraldryEvolution, I01_EveryActiveStateHasAValidIdentity) {
    NEED_WORLD();
    auto g = make_game(w);
    const sim::GameState& s = g->state();
    for (const world::Nation& n : s.campaign.nations) {
        const sim::HeraldicVersion* v = sim::current_heraldry(s, n.tag);
        ASSERT_NE(v, nullptr) << n.tag;
        EXPECT_FALSE(v->provenance.empty()) << n.tag;
        if (!v->asset.empty()) {
            const heraldry::Record* rec = w.registry->find(v->asset);
            ASSERT_NE(rec, nullptr) << n.tag;
            const heraldry::Symbol* p = heraldry::primary_symbol(*rec);
            ASSERT_NE(p, nullptr) << n.tag;
            EXPECT_TRUE(fs::exists(kRepo / p->file)) << p->file;
        }
        if (!v->composition.empty()) {
            const auto c = heraldry::Composition::from_key(v->composition);
            ASSERT_TRUE(c.has_value());
            EXPECT_TRUE(heraldry::validate(catalog(), *c, {c->partition, c->ordinary, c->charge}).ok) << n.tag;
        }
    }
}

// 2. Every identity has a stable id; 3. a change of emblem does not change the state's id.
TEST(HeraldryEvolution, I02_I03_StableIdsAndTheTagStays) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::HeraldicIdentity* before = sim::heraldic_identity(s, kTag);
    ASSERT_NE(before, nullptr);
    const std::uint64_t id = before->id, first = before->versions.front();
    const std::size_t nations = s.campaign.nations.size();
    sim::change_regime(s, *w.rules.politics, *w.rules.dynasty, kTag, "revolutionary_republic", "prova di rivoluzione");
    EXPECT_GE(update(w, s), 1);
    const sim::HeraldicIdentity* after = sim::heraldic_identity(s, kTag);
    ASSERT_NE(after, nullptr);
    EXPECT_EQ(after->id, id) << "the identity is the same";
    EXPECT_EQ(after->versions.front(), first) << "the first version is kept";
    EXPECT_EQ(after->versions.size(), 2u);
    EXPECT_EQ(s.campaign.nations.size(), nations) << "a new emblem is no new nation";
    EXPECT_NE(s.campaign.nation(kTag), nullptr);
    // Ids are never reused.
    std::set<std::uint64_t> ids;
    for (const auto& [vid, v] : s.heraldry.versions) EXPECT_TRUE(ids.insert(vid).second);
    EXPECT_GT(s.heraldry.next_version, *ids.rbegin());
}

// 4. Two states do not receive the same original identity by accident.
TEST(HeraldryEvolution, I04_NoUnintendedDuplicateOriginals) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::StateContext c = sctx(w);
    std::set<std::string> used;
    std::vector<std::string> made;
    for (int i = 0; i < 5; ++i) {
        const auto ps = cluster(w, s, kTag, 2, used);
        ASSERT_EQ(ps.size(), 2u);
        used.insert(ps.begin(), ps.end());
        const sim::ChangeResult r = secede(s, c, kTag, ps, free_character(s, kTag));
        ASSERT_TRUE(r.ok) << r.reason;
        made.push_back(r.tag);
        s.today += 1;
        update(w, s);
    }
    std::set<std::string> keys;
    for (const std::string& t : made) {
        const sim::HeraldicVersion* v = sim::current_heraldry(s, t);
        ASSERT_NE(v, nullptr);
        ASSERT_FALSE(v->composition.empty()) << t;
        EXPECT_TRUE(keys.insert(v->composition).second) << "duplicate identity for " << t;
    }
    EXPECT_TRUE(sim::similar_identities(s, w.rules.heraldry->max_global + 1e-9).empty());
}

// 5. Provisional identities are recognisable as such.
TEST(HeraldryEvolution, I05_ProvisionalIdentitiesAreRecognisable) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::ChangeResult r = secede(s, sctx(w), kTag, cluster(w, s, kTag, 2));  // no leader: a provisional government
    ASSERT_TRUE(r.ok) << r.reason;
    update(w, s);
    const sim::HeraldicVersion* v = sim::current_heraldry(s, r.tag);
    ASSERT_NE(v, nullptr);
    EXPECT_EQ(v->provenance, "provisional");
    const game::CardSymbol sym = game::state_symbol(&*w.registry, &s, r.tag, "");
    EXPECT_FALSE(sym.present) << "the provisional mark, never a symbol";
    EXPECT_NE(sym.caption.find("provvisoria"), std::string::npos);
    // Its time passes: the definitive identity comes, the provisional one stays in the chronology.
    for (int m = 0; m < w.rules.heraldry->provisional_months + 1; ++m) {
        s.today += 31;
        ++s.months_run;
        update(w, s);
    }
    const sim::HeraldicVersion* d = sim::current_heraldry(s, r.tag);
    ASSERT_NE(d, nullptr);
    EXPECT_EQ(d->change, "provisional_end");
    EXPECT_FALSE(d->composition.empty());
    EXPECT_EQ(versions_of(s, r.tag), 2u);
}

// --- provenance -------------------------------------------------------------------------------------------------------
// 6. Historical emblems are told from originals; 7. reconstructions have an explicit provenance; 8. originals are
// identified as such.
TEST(HeraldryEvolution, P06_P07_P08_ProvenanceCategories) {
    NEED_WORLD();
    auto g = make_game(w);
    const sim::GameState& s = g->state();
    std::map<std::string, int> by;
    for (const world::Nation& n : s.campaign.nations) {
        const sim::HeraldicVersion* v = sim::current_heraldry(s, n.tag);
        ASSERT_NE(v, nullptr);
        ++by[v->provenance];
        const heraldry::Record* rec = w.registry->find(n.entity_id);
        if (!rec) continue;
        const heraldry::Symbol* p = heraldry::primary_symbol(*rec);
        if (!p) continue;
        if (p->design == heraldry::DesignType::AiOriginal) {
            EXPECT_EQ(v->provenance, "original") << n.tag;
            EXPECT_NE(game::state_symbol(&*w.registry, &s, n.tag, n.entity_id).caption.find("originale AETERNUM"), std::string::npos) << n.tag;
        }
        if (p->design == heraldry::DesignType::HistoricalReconstruction) {
            EXPECT_EQ(v->provenance, "reconstruction") << n.tag;
            EXPECT_FALSE(p->source.repository.empty() && p->source.commons_title.empty() && p->source.design_file.empty()) << n.tag << ": no stated source";
        }
        if (p->design == heraldry::DesignType::Historical) EXPECT_EQ(v->provenance, "historical") << n.tag;
    }
    EXPECT_GT(by["original"], 0);
    EXPECT_GT(by["reconstruction"], 0);
    EXPECT_GT(by["historical"], 0);
    EXPECT_NE(sim::provenance_label("historical"), sim::provenance_label("original"));
    EXPECT_NE(sim::provenance_label("reconstruction"), sim::provenance_label("original"));
}

// ED-3.9: a save made before it calls the Figma AI drawings "reconstruction"; on load (heraldry already built) the
// registry's "generated" wins, and only for those: the true reconstructions keep their label.
TEST(HeraldryEvolution, ED39_AnOldSaveRelabelsTheAiDrawingsAsGenerated) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    int ai = 0, kept = 0;
    for (auto& [vid, v] : s.heraldry.versions) {
        if (!v.initial) continue;
        if (v.provenance == "generated") { v.provenance = "reconstruction"; ++ai; }  // as a pre-ED-3.9 save wrote it
        else if (v.provenance == "reconstruction") ++kept;
    }
    ASSERT_GT(ai, 0) << "no Figma AI drawing in the registry";
    ASSERT_GT(kept, 0);
    sim::build_heraldry(s, *w.rules.heraldry, w.rules.statehood.get());
    int generated = 0, reconstruction = 0;
    for (const auto& [vid, v] : s.heraldry.versions) {
        if (!v.initial) continue;
        generated += v.provenance == "generated";
        reconstruction += v.provenance == "reconstruction";
    }
    EXPECT_EQ(generated, ai);
    EXPECT_EQ(reconstruction, kept);
}

// 9. Assets with an uncertain licence are never declared free.
TEST(HeraldryEvolution, P09_UncertainLicencesAreNotDeclaredFree) {
    NEED_WORLD();
    int project = 0;
    for (const auto& [entity, rec] : w.registry->records)
        for (const heraldry::Symbol& sym : rec.symbols) {
            if (!sym.source.from_project()) continue;
            ++project;
            EXPECT_FALSE(heraldry::licence_ok(sym.source.license)) << entity << ": a project's drawing is not a free licence of others";
            EXPECT_NE(sym.source.license_status, "free") << entity;
        }
    EXPECT_GT(project, 0);
    // The register of provenance and licences (scripts/heraldry/provenance_register.js) says the same.
    std::ifstream in(kRepo / "data/heraldry/provenance_register.json");
    ASSERT_TRUE(in.good()) << "provenance register missing";
    nlohmann::json reg;
    in >> reg;
    int to_verify = 0;
    for (const auto& e : reg.at("assets")) {
        const std::string licence_class = e.at("licence_class");
        if (e.value("origin_class", "") == "original" || e.value("origin_class", "") == "generated") {
            EXPECT_NE(licence_class, "documented") << e.value("file", "");
            ++to_verify;
        }
    }
    EXPECT_GT(to_verify, 0);
}

// 10. The provenance survives a save (and 36, 38: the identities survive a load, nothing invalid).
TEST(HeraldryEvolution, P10_I36_ProvenanceSurvivesASave) {
    NEED_WORLD();
    auto g = make_engine_game(w);
    sim::GameState& s = g->state();
    const sim::StateContext c = sctx(w);
    const sim::ChangeResult r = secede(s, c, kTag, cluster(w, s, kTag, 3), free_character(s, kTag));
    ASSERT_TRUE(r.ok) << r.reason;
    g->advance(5);
    sim::change_regime(s, *w.rules.politics, *w.rules.dynasty, "COR", "revolutionary_republic", "prova");
    g->advance(5);
    const auto dir = test::temp_dir("heraldry_save");
    fs::remove_all(dir);
    fs::create_directories(dir);
    std::string error;
    ASSERT_TRUE(sim::write_save(*g, {}, dir / "a.json", error)) << error;
    std::vector<std::string> warnings;
    auto b = sim::load_save(dir / "a.json", kRepo, error, warnings);
    ASSERT_TRUE(b.has_value()) << error;
    EXPECT_EQ(sim::heraldry_digest(b->state()), sim::heraldry_digest(s));
    const sim::HeraldicVersion* v0 = sim::current_heraldry(s, r.tag);
    const sim::HeraldicVersion* v1 = sim::current_heraldry(b->state(), r.tag);
    ASSERT_NE(v0, nullptr);
    ASSERT_NE(v1, nullptr);
    EXPECT_EQ(v1->provenance, v0->provenance);
    EXPECT_EQ(v1->composition, v0->composition);
    EXPECT_EQ(v1->cause, v0->cause);
    ASSERT_NE(sim::current_heraldry(b->state(), "COR"), nullptr);
    EXPECT_EQ(sim::current_heraldry(b->state(), "COR")->change, "new_emblem");
    EXPECT_EQ(b->checksum(), g->checksum());
    // Installed again, the loaded game goes on the same way.
    sim::install_core_rules(*b);
    (void)sim::install_engine_systems(*b, const_cast<World&>(w).rules, &*w.map, w.graph);
    g->advance(60);
    b->advance(60);
    EXPECT_EQ(sim::heraldry_digest(b->state()), sim::heraldry_digest(g->state()));
    fs::remove_all(dir);
}

// --- houses and regimes -----------------------------------------------------------------------------------------------
// 11. A change of house updates the dynastic symbols (an original composition of a monarchy).
TEST(HeraldryEvolution, D11_AChangeOfHouseUpdatesTheDynasticSymbols) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::uint64_t leader = free_character(s, kTag);
    ASSERT_NE(leader, 0u);
    const sim::ChangeResult r = secede(s, sctx(w), kTag, cluster(w, s, kTag, 2), leader);
    ASSERT_TRUE(r.ok) << r.reason;
    update(w, s);
    const sim::HeraldicVersion* v = sim::current_heraldry(s, r.tag);
    ASSERT_NE(v, nullptr);
    const auto c0 = sim::composition_of(*v);
    ASSERT_TRUE(c0.has_value());
    ASSERT_FALSE(c0->inescutcheon.empty()) << "a monarchy founded by a leader carries the arms of his house";
    const std::string old_house = s.characters.at(leader).dynasty;
    // Another house takes the throne.
    std::uint64_t other = 0;
    for (const auto& [id, ch] : s.characters)
        if (ch.alive() && !ch.dynasty.empty() && ch.dynasty != old_house && id != leader) {
            other = id;
            break;
        }
    ASSERT_NE(other, 0u);
    s.courts.at(r.tag).ruler = other;
    sim::PoliticalEvent e;
    e.state = r.tag;
    e.kind = "succession";
    e.ruler_before = leader;
    e.ruler_after = other;
    e.dynasty_before = old_house;
    e.dynasty_after = s.characters.at(other).dynasty;
    sim::record_political_event(s, e);
    s.today += 1;
    EXPECT_EQ(update(w, s), 1);
    const sim::HeraldicVersion* d = sim::current_heraldry(s, r.tag);
    ASSERT_NE(d, nullptr);
    EXPECT_EQ(d->change, "dynastic");
    const auto c1 = sim::composition_of(*d);
    ASSERT_TRUE(c1.has_value());
    EXPECT_NE(c1->inescutcheon, c0->inescutcheon);
    // The national arms are the same apart from the house's.
    heraldry::Composition a = *c0, b = *c1;
    a.inescutcheon.clear();
    b.inescutcheon.clear();
    EXPECT_EQ(a, b);
    EXPECT_TRUE(s.heraldry.houses.count(e.dynasty_after));
}

// 12. The national identity can stay the same; 13. extinction keeps the chronology.
TEST(HeraldryEvolution, D12_D13_NationalIdentityStaysAndExtinctionKeepsTheRecord) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::HeraldicVersion* v0 = sim::current_heraldry(s, kTag);
    ASSERT_NE(v0, nullptr);
    ASSERT_FALSE(v0->asset.empty()) << "Castile shows the registry's symbol";
    const std::uint64_t first = v0->id;
    const std::string old_house = v0->dynasty;
    std::uint64_t other = 0;
    for (const auto& [id, ch] : s.characters)
        if (ch.alive() && !ch.dynasty.empty() && ch.dynasty != old_house) {
            other = id;
            break;
        }
    ASSERT_NE(other, 0u);
    const std::uint64_t ruler = s.courts.at(kTag).ruler;
    s.courts.at(kTag).ruler = other;
    sim::PoliticalEvent e;
    e.state = kTag;
    e.kind = "succession";
    e.ruler_before = ruler;
    e.ruler_after = other;
    e.dynasty_before = old_house;
    e.dynasty_after = s.characters.at(other).dynasty;
    sim::record_political_event(s, e);
    sim::PoliticalEvent x = e;
    x.kind = "dynasty_extinct";
    sim::record_political_event(s, x);
    update(w, s);
    EXPECT_EQ(sim::current_heraldry(s, kTag)->id, first) << "the national symbol does not change with the house";
    const auto houses = sim::dynastic_history(s, kTag);
    ASSERT_EQ(houses.size(), 2u);
    EXPECT_EQ(houses[0]->dynasty, old_house);
    EXPECT_TRUE(houses[0]->closed);
    EXPECT_EQ(houses[1]->dynasty, e.dynasty_after);
    ASSERT_TRUE(s.heraldry.houses.count(old_house));
    EXPECT_NE(s.heraldry.houses.at(old_house).extinct, 0) << "the extinct house stays in the archive";
}

// 14. A change of regime can give an institutional variant; 16. an ordinary change of government changes nothing.
TEST(HeraldryEvolution, D14_D16_RegimeVariantAndOrdinaryGovernment) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::HeraldicVersion before = *sim::current_heraldry(s, kTag);
    // 16: a new government in the same regime.
    sim::PoliticalEvent gov;
    gov.state = kTag;
    gov.kind = "government";
    gov.government_before = 1;
    gov.government_after = 2;
    sim::record_political_event(s, gov);
    EXPECT_EQ(update(w, s), 0);
    EXPECT_EQ(sim::current_heraldry(s, kTag)->id, before.id);
    // A change inside the same family: nothing either.
    sim::change_regime(s, *w.rules.politics, *w.rules.dynasty, kTag, "absolute_monarchy", "prova");
    EXPECT_EQ(update(w, s), 0);
    // 14: the monarchy is abolished.
    sim::change_regime(s, *w.rules.politics, *w.rules.dynasty, kTag, "oligarchic_republic", "prova");
    EXPECT_EQ(update(w, s), 1);
    const sim::HeraldicVersion* v = sim::current_heraldry(s, kTag);
    EXPECT_EQ(v->change, "institutional_variant");
    EXPECT_EQ(v->asset, before.asset) << "the historical symbol is kept";
    EXPECT_EQ(before.ornament, "crown");
    EXPECT_EQ(v->ornament, "wreath");
}

// 15. A revolution can give a new identity; 20 (regime). a monarchic restoration takes back the right version.
TEST(HeraldryEvolution, D15_D20_RevolutionThenRestoration) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::HeraldicVersion before = *sim::current_heraldry(s, kTag);
    sim::change_regime(s, *w.rules.politics, *w.rules.dynasty, kTag, "revolutionary_republic", "rivoluzione di prova");
    update(w, s);
    const sim::HeraldicVersion rev = *sim::current_heraldry(s, kTag);
    EXPECT_EQ(rev.change, "new_emblem");
    EXPECT_TRUE(rev.asset.empty());
    EXPECT_FALSE(rev.composition.empty());
    EXPECT_EQ(rev.provenance, "original");
    EXPECT_TRUE(s.heraldry.versions.at(before.id).closed) << "the historical version is archived, not overwritten";
    EXPECT_EQ(s.heraldry.versions.at(before.id).asset, before.asset);
    s.today += 400;
    sim::change_regime(s, *w.rules.politics, *w.rules.dynasty, kTag, "feudal_monarchy", "restaurazione di prova");
    update(w, s);
    const sim::HeraldicVersion* back = sim::current_heraldry(s, kTag);
    EXPECT_EQ(back->change, "restoration");
    EXPECT_EQ(back->provenance, "restored");
    EXPECT_EQ(back->restored_from, before.id);
    EXPECT_EQ(back->asset, before.asset);
    EXPECT_EQ(versions_of(s, kTag), 3u) << "monarchy -> revolution -> restoration, all kept";
}

// --- states born in play ------------------------------------------------------------------------------------------------
// 17. An independent state gets a valid identity; 19. it can be an original of AETERNUM.
TEST(HeraldryEvolution, S17_S19_AnIndependentStateGetsAValidOriginalIdentity) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::ChangeResult r = secede(s, sctx(w), kTag, cluster(w, s, kTag, 2), free_character(s, kTag));
    ASSERT_TRUE(r.ok) << r.reason;
    update(w, s);
    const sim::HeraldicVersion* v = sim::current_heraldry(s, r.tag);
    ASSERT_NE(v, nullptr);
    const auto c = sim::composition_of(*v);
    ASSERT_TRUE(c.has_value());
    EXPECT_TRUE(heraldry::validate(catalog(), *c, {c->partition, c->ordinary, c->charge}).ok);
    EXPECT_EQ(v->change, "founding");
    // Castile shows a historical image: its figure cannot be decomposed, only its colour is taken (derived, said so).
    EXPECT_EQ(v->provenance, "derived");
    EXPECT_NE(v->cause.find("non la sua figura"), std::string::npos);
    EXPECT_EQ(v->flag, "composition");
    // With a rule "original" the same founding is an original identity.
    sim::HeraldryRules original = *w.rules.heraldry;
    original.founding["secession"] = "original";
    auto g2 = make_game(w);
    sim::GameState& s2 = g2->state();
    const sim::ChangeResult r2 = secede(s2, sctx(w), kTag, cluster(w, s2, kTag, 2), free_character(s2, kTag));
    ASSERT_TRUE(r2.ok);
    sim::heraldry_update(s2, original, w.rules.statehood.get());
    EXPECT_EQ(sim::current_heraldry(s2, r2.tag)->provenance, "original");
}

// 18. The identity can derive from the predecessor; 21. successor states keep their provenance.
TEST(HeraldryEvolution, S18_S21_DerivedFromThePredecessorAndSuccessors) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::StateContext c = sctx(w);
    const auto ps = cluster(w, s, kTag, 6);
    ASSERT_EQ(ps.size(), 6u);
    const sim::ChangeResult a = secede(s, c, kTag, ps, free_character(s, kTag));
    ASSERT_TRUE(a.ok) << a.reason;
    update(w, s);
    const auto ca = sim::composition_of(*sim::current_heraldry(s, a.tag));
    ASSERT_TRUE(ca.has_value());
    s.today += 30;
    // a breaks up: two successors, one claiming its continuity.
    const sim::ChangeResult f = sim::fragment_state(s, c, a.tag, {{ps[0], ps[1], ps[2]}, {ps[3], ps[4], ps[5]}}, -1, "frammentazione di prova");
    ASSERT_TRUE(f.ok) << f.reason;
    update(w, s);
    ASSERT_EQ(f.tags.size(), 2u);
    for (const std::string& t : f.tags) {
        const sim::HeraldicVersion* v = sim::current_heraldry(s, t);
        ASSERT_NE(v, nullptr) << t;
        if (v->provenance == "provisional") continue;  // a successor without a head waits for its order
        EXPECT_EQ(v->provenance, "derived") << t;
        EXPECT_EQ(v->derived_from, a.tag) << t;
        const auto cv = sim::composition_of(*v);
        ASSERT_TRUE(cv.has_value());
        EXPECT_TRUE(cv->field[0] == ca->field[0] || cv->field[0] == ca->field[1] || cv->field[1] == ca->field[0]) << "the predecessor's tinctures";
        EXPECT_LT(heraldry::similarity(*cv, *ca), 1.0) << "recognisable, not a copy";
    }
    // A provisional successor gets its derived identity when its time is up; its provenance says from where.
    for (int m = 0; m <= w.rules.heraldry->provisional_months; ++m) {
        s.today += 31;
        ++s.months_run;
        update(w, s);
    }
    for (const std::string& t : f.tags) {
        const sim::HeraldicVersion* v = sim::current_heraldry(s, t);
        EXPECT_EQ(v->provenance, "derived") << t;
        EXPECT_EQ(v->derived_from, a.tag) << t;
    }
    // The predecessor's identity is closed, not deleted.
    const auto history = sim::heraldic_history(s, a.tag);
    ASSERT_FALSE(history.empty());
    EXPECT_TRUE(history.back()->closed);
}

// 20. A restoration takes back the right historical version.
TEST(HeraldryEvolution, S20_ARestorationTakesBackTheHistoricalVersion) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::string old = small_state(w, s, 2);  // a restoration needs two provinces
    ASSERT_FALSE(old.empty());
    const sim::HeraldicVersion before = *sim::current_heraldry(s, old);
    ASSERT_FALSE(before.asset.empty());
    std::vector<std::string> land;
    for (const auto& [id, p] : s.campaign.provinces)
        if (p.owner == old) land.push_back(id);
    s.today += 30;
    annex_by_treaty(s, old, kTag);
    ASSERT_TRUE(sim::dissolve_state(s, old, {"prova", "dissolution", {kTag}, {}, {}}).ok);
    update(w, s);
    EXPECT_TRUE(sim::current_heraldry(s, old)->closed);
    s.today += 30;
    const sim::ChangeResult back = sim::restore_state(s, sctx(w), old, kTag, land, "restaurazione di prova", "agreement");
    ASSERT_TRUE(back.ok) << back.reason;
    update(w, s);
    const sim::HeraldicVersion* v = sim::current_heraldry(s, back.tag);
    ASSERT_NE(v, nullptr);
    EXPECT_EQ(v->provenance, "restored");
    EXPECT_EQ(v->asset, before.asset) << "the same registry symbol";
    EXPECT_EQ(v->restored_from, before.id);
    EXPECT_EQ(sim::heraldic_identity(s, back.tag)->id, sim::heraldic_identity(s, old)->id) << "the restored state continues the old identity";
    EXPECT_FALSE(s.heraldry.versions.at(before.id).asset.empty()) << "the chronology is not rewritten";
}

// 22. An annexation does not erase the annexed state's identity; 24. dissolution keeps the heraldic history.
TEST(HeraldryEvolution, S22_S24_AnnexationAndDissolutionKeepTheRecord) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::string old = small_state(w, s);
    ASSERT_FALSE(old.empty());
    const auto history = sim::heraldic_history(s, old);
    ASSERT_EQ(history.size(), 1u);
    const std::uint64_t vid = history.front()->id;
    sim::PoliticalEvent e;
    e.state = old;
    e.kind = "annexation";
    e.predecessor = kTag;
    sim::record_political_event(s, e);
    annex_by_treaty(s, old, kTag);
    update(w, s);
    ASSERT_NE(sim::current_heraldry(s, old), nullptr);
    EXPECT_EQ(sim::current_heraldry(s, old)->id, vid) << "annexed, not merged: its identity stays";
    EXPECT_FALSE(sim::current_heraldry(s, old)->closed);
    EXPECT_EQ(sim::current_heraldry(s, kTag)->id, sim::heraldic_history(s, kTag).front()->id) << "the winner keeps its own";
    ASSERT_TRUE(sim::dissolve_state(s, old, {"prova", "dissolution", {kTag}, {}, {}}).ok);
    update(w, s);
    const auto after = sim::heraldic_history(s, old);
    ASSERT_EQ(after.size(), 1u);
    EXPECT_TRUE(after.front()->closed);
    EXPECT_FALSE(after.front()->end_cause.empty());
    EXPECT_FALSE(after.front()->asset.empty());
}

// 23. A unification gives a coherent composition (never every element of both).
TEST(HeraldryEvolution, S23_AUnificationGivesACoherentComposition) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::StateContext c = sctx(w);
    const auto pa = cluster(w, s, kTag, 2);
    const sim::ChangeResult a = secede(s, c, kTag, pa, free_character(s, kTag));
    ASSERT_TRUE(a.ok) << a.reason;
    const auto pb = cluster(w, s, kTag, 2, std::set<std::string>(pa.begin(), pa.end()));
    const sim::ChangeResult b = secede(s, c, kTag, pb, free_character(s, kTag));
    ASSERT_TRUE(b.ok) << b.reason;
    update(w, s);
    const auto ca = *sim::composition_of(*sim::current_heraldry(s, a.tag));
    const auto cb = *sim::composition_of(*sim::current_heraldry(s, b.tag));
    sim::set_recognition(s, a.tag, b.tag, true, "prova");
    // A tie for the union: opinions are enough in the rules (both at least 100).
    s.opinion_events[a.tag + ">" + b.tag] = 300;
    s.opinion_events[b.tag + ">" + a.tag] = 300;
    const sim::ActionResult can = sim::can_unify(s, c, a.tag, b.tag, "new");
    if (!can.ok) GTEST_SKIP() << "no tie for a union in this campaign: " << can.reason;
    s.today += 10;
    const sim::ChangeResult u = sim::unify_states(s, c, a.tag, b.tag, "new", "unione di prova");
    ASSERT_TRUE(u.ok) << u.reason;
    update(w, s);
    const sim::HeraldicVersion* v = sim::current_heraldry(s, u.tag);
    ASSERT_NE(v, nullptr);
    if (v->provenance == "provisional") {
        for (int m = 0; m <= w.rules.heraldry->provisional_months; ++m) {
            s.today += 31;
            ++s.months_run;
            update(w, s);
        }
        v = sim::current_heraldry(s, u.tag);
    }
    const auto cu = sim::composition_of(*v);
    ASSERT_TRUE(cu.has_value());
    EXPECT_TRUE(heraldry::validate(catalog(), *cu, {cu->partition, cu->ordinary, cu->charge}).ok);
    EXPECT_LE(cu->element_count(), catalog().rules.max_elements);
    EXPECT_EQ(cu->partition, "per_pale");
    EXPECT_EQ(cu->field[0], ca.field[0]);
    EXPECT_TRUE(cu->field[1] == cb.field[0] || cu->field[1] == cb.field[1] || catalog().tincture(cu->field[1])->kind == "metal");
    EXPECT_TRUE(sim::current_heraldry(s, a.tag)->closed);
    EXPECT_TRUE(sim::current_heraldry(s, b.tag)->closed);
}

// --- composition ----------------------------------------------------------------------------------------------------
// 25. The colour rules are applied.
TEST(HeraldryEvolution, C25_ColourRules) {
    const heraldry::Catalog& k = catalog();
    heraldry::Composition c;
    c.tradition = "shield";
    c.field = {"azure", "argent"};
    c.charge = "mullet";
    c.charge_tincture = "or";
    EXPECT_TRUE(heraldry::validate(k, c).ok) << "metal on colour";
    c.field[0] = "argent";
    const heraldry::Validation metal = heraldry::validate(k, c);
    EXPECT_FALSE(metal.ok) << "metal on metal breaks the rule of tincture";
    c.field[0] = "azure";
    c.charge_tincture = "sable";
    EXPECT_FALSE(heraldry::validate(k, c).ok) << "dark on dark is not legible";
    // A banner is not European heraldry: the rule of tincture does not apply, the contrast does.
    c.tradition = "banner";
    c.field[0] = "gules";
    c.charge_tincture = "azure";
    EXPECT_FALSE(heraldry::validate(k, c).ok) << "too little contrast";
    c.field[0] = "argent";
    c.charge_tincture = "or";
    const bool or_on_argent = heraldry::validate(k, c).ok;
    EXPECT_FALSE(or_on_argent) << "or on argent has no contrast in any tradition";
    c.charge_tincture = "sable";
    EXPECT_TRUE(heraldry::validate(k, c).ok) << "colour on metal reads";
    EXPECT_GE(heraldry::contrast_ratio({0, 0, 0}, {255, 255, 255}), 20.9);
}

// 26. Incompatible elements are refused.
TEST(HeraldryEvolution, C26_IncompatibleElementsAreRefused) {
    const heraldry::Catalog& k = catalog();
    heraldry::Composition c;
    c.tradition = "shield";
    c.partition = "per_fess";
    c.field = {"gules", "argent"};
    c.ordinary = "fess";
    c.ordinary_tincture = "or";
    EXPECT_FALSE(heraldry::validate(k, c).ok) << "a fess on a field parted per fess";
    c.partition = "plain";
    c.ordinary = "cross";
    c.ordinary_tincture = "argent";
    EXPECT_FALSE(heraldry::validate(k, c).ok) << "a religious symbol is never introduced";
    EXPECT_TRUE(heraldry::validate(k, c, {"cross"}).ok) << "kept from a predecessor it is allowed";
    c.ordinary = "none";
    c.charge = "lion";
    c.charge_tincture = "or";
    EXPECT_FALSE(heraldry::validate(k, c).ok) << "no drawing in the catalogue";
    c.charge = "tower";
    c.charges = 3;
    EXPECT_FALSE(heraldry::validate(k, c).ok) << "one tower at most";
    c.tradition = "seal";
    c.charges = 1;
    c.partition = "per_pale";
    EXPECT_FALSE(heraldry::validate(k, c).ok) << "a seal is one ink: no parted field";
}

// 27. Compositions stay legible at small sizes; 28. variants do not deform the elements.
TEST(HeraldryEvolution, C27_C28_LegibleSmallAndUndeformed) {
    const heraldry::Catalog& k = catalog();
    int legible = 0, total = 0;
    for (int i = 0; i < 120; ++i) {
        heraldry::GenerateInput in;
        in.tradition = i % 4 == 0 ? "banner" : (i % 4 == 1 ? "roundel" : "shield");
        in.colour = {static_cast<std::uint8_t>(i * 37), static_cast<std::uint8_t>(i * 91), static_cast<std::uint8_t>(i * 53)};
        in.seed = heraldry::hash_text("legible:" + std::to_string(i));
        const heraldry::Generated g = heraldry::generate(k, in);
        const heraldry::Raster r = heraldry::render(k, g.composition, heraldry::Variant::Principal, k.rules.small_height);
        ++total;
        const double l = heraldry::small_legibility(r);
        legible += l >= k.rules.min_small_legibility ? 1 : 0;
        if (l < k.rules.min_small_legibility) ADD_FAILURE() << g.composition.key() << " legibility " << l;
        EXPECT_FALSE(g.fallback) << g.composition.key();
    }
    EXPECT_EQ(legible, total) << "every generated composition stays legible at " << k.rules.small_height << " px";
    // A roundel (a circle) stays round in the shield and on the square military banner.
    heraldry::Composition c;
    c.tradition = "shield";
    c.field = {"azure", "argent"};
    c.charge = "bezant";
    c.charge_tincture = "or";
    const auto bbox_ratio = [](const heraldry::Raster& r) {
        int x0 = r.width, x1 = -1, y0 = r.height, y1 = -1;
        for (int y = 0; y < r.height; ++y)
            for (int x = 0; x < r.width; ++x) {
                const std::size_t i = (static_cast<std::size_t>(y) * static_cast<std::size_t>(r.width) + static_cast<std::size_t>(x)) * 4;
                if (r.rgba[i] > 190 && r.rgba[i + 1] > 140 && r.rgba[i + 1] < 190 && r.rgba[i + 2] < 90) {  // or
                    x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
                }
            }
        return x1 < x0 ? 0.0 : static_cast<double>(x1 - x0 + 1) / static_cast<double>(y1 - y0 + 1);
    };
    for (const heraldry::Variant v : {heraldry::Variant::Principal, heraldry::Variant::Reduced, heraldry::Variant::Military}) {
        const double ratio = bbox_ratio(heraldry::render(k, c, v, 120));
        EXPECT_NEAR(ratio, 1.0, 0.08) << heraldry::to_string(v);
    }
    // The shield keeps its proportions in every height.
    for (const int h : {20, 64, 128}) {
        const heraldry::Raster r = heraldry::render(k, c, heraldry::Variant::Principal, h);
        EXPECT_NEAR(static_cast<double>(r.width) / r.height, 5.0 / 6.0, 0.06) << h;
    }
}

// 29. The generation is deterministic; 30. the likeness check finds unintended duplicates.
TEST(HeraldryEvolution, C29_C30_DeterministicAndLikeness) {
    const heraldry::Catalog& k = catalog();
    heraldry::GenerateInput in;
    in.colour = {120, 30, 40};
    in.seed = 42;
    const heraldry::Composition a = heraldry::generate(k, in).composition, b = heraldry::generate(k, in).composition;
    EXPECT_EQ(a.key(), b.key());
    EXPECT_EQ(heraldry::render(k, a, heraldry::Variant::Principal, 64).rgba, heraldry::render(k, b, heraldry::Variant::Principal, 64).rgba);
    in.seed = 43;
    EXPECT_NE(heraldry::generate(k, in).composition.key(), a.key()) << "another seed, another identity";
    EXPECT_DOUBLE_EQ(heraldry::similarity(a, a), 1.0);
    heraldry::Composition other = a;
    other.charge = other.charge == "mullet" ? "bezant" : "mullet";
    other.field[0] = other.field[0] == "gules" ? "vert" : "gules";
    EXPECT_LT(heraldry::similarity(a, other), 0.85);
    // Key round trip, also with the arms of a house on the whole.
    heraldry::Composition withhouse = a;
    withhouse.inescutcheon = other.key();
    const auto back = heraldry::Composition::from_key(withhouse.key());
    ASSERT_TRUE(back.has_value());
    EXPECT_EQ(*back, withhouse);
}

TEST(HeraldryEvolution, C30b_TheCampaignCheckFindsAForcedDuplicate) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::StateContext c = sctx(w);
    const auto pa = cluster(w, s, kTag, 2);
    const sim::ChangeResult a = secede(s, c, kTag, pa, free_character(s, kTag));
    const auto pb = cluster(w, s, kTag, 2, std::set<std::string>(pa.begin(), pa.end()));
    const sim::ChangeResult b = secede(s, c, kTag, pb, free_character(s, kTag));
    ASSERT_TRUE(a.ok && b.ok);
    update(w, s);
    EXPECT_TRUE(sim::similar_identities(s, 0.999).empty());
    // A duplicate made by hand is found.
    s.heraldry.versions.at(sim::current_heraldry(s, b.tag)->id).composition = sim::current_heraldry(s, a.tag)->composition;
    const auto pairs = sim::similar_identities(s, 0.999);
    ASSERT_EQ(pairs.size(), 1u);
}

// --- interface and persistence ----------------------------------------------------------------------------------------
// 31. The national panel shows the right emblem; 32. the flag is distinct from the arms; 33. the archive shows the
// chronology; 35. the map's symbol follows the identity.
TEST(HeraldryEvolution, U31_U32_U33_U35_PanelFlagChronologyAndMapSymbol) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const sim::ChangeResult r = secede(s, sctx(w), kTag, cluster(w, s, kTag, 2), free_character(s, kTag));
    ASSERT_TRUE(r.ok);
    update(w, s);
    const game::CardSymbol before = game::state_symbol(&*w.registry, &s, r.tag, "");
    ASSERT_TRUE(before.present);
    const sim::HeraldicVersion* v = sim::current_heraldry(s, r.tag);
    EXPECT_EQ(before.file, game::composition_key(v->composition, heraldry::Variant::Principal));
    game::StateCard card;
    card.is_state = true;
    card.tag = r.tag;
    game::add_symbol_section(card, &*w.registry, &s, &catalog());
    ASSERT_FALSE(card.tabs.empty());
    const game::CardTab& tab = card.tabs.back();
    EXPECT_EQ(tab.title, "Simbolo");
    const auto section = [&](const std::string& title) -> const game::CardSection* {
        for (const game::CardSection& x : tab.sections)
            if (x.title == title) return &x;
        return nullptr;
    };
    const game::CardSection* id = section("Identità araldica");
    ASSERT_NE(id, nullptr);
    ASSERT_GE(id->images.size(), 2u);
    EXPECT_EQ(id->images[0].key, before.file);
    EXPECT_EQ(id->images[1].key, game::flag_key(v->composition));
    EXPECT_NE(id->images[0].key, id->images[1].key);
    // 32: the flag is another image (3:2, other pixels).
    const auto c = sim::composition_of(*v);
    const heraldry::Raster arms = heraldry::render(catalog(), *c, heraldry::Variant::Principal, 64);
    const heraldry::Raster flag = heraldry::render_flag(catalog(), *c, 64);
    EXPECT_EQ(flag.width * 2, flag.height * 3);
    EXPECT_NE(arms.width, flag.width);
    ASSERT_NE(section("Varianti"), nullptr);
    EXPECT_EQ(section("Varianti")->images.size(), 6u);
    // 33: a revolution later, the chronology lists both versions.
    sim::change_regime(s, *w.rules.politics, *w.rules.dynasty, r.tag, "revolutionary_republic", "prova");
    update(w, s);
    game::StateCard again;
    again.is_state = true;
    again.tag = r.tag;
    game::add_symbol_section(again, &*w.registry, &s, &catalog());
    const game::CardSection* chron = nullptr;
    for (const game::CardSection& x : again.tabs.back().sections)
        if (x.title == "Cronologia araldica") chron = &x;
    ASSERT_NE(chron, nullptr);
    EXPECT_EQ(chron->rows.size(), 2u);
    EXPECT_EQ(chron->images.size(), 2u);
    // 35: the symbol the map and every list show changed with it.
    const game::CardSymbol after = game::state_symbol(&*w.registry, &s, r.tag, "");
    EXPECT_NE(after.file, before.file);
    // Without the campaign's record the old behaviour stays: one section of the registry.
    game::StateCard plain;
    plain.is_state = true;
    plain.tag = kTag;
    plain.entity = s.campaign.nation(kTag)->entity_id;
    game::add_symbol_section(plain, &*w.registry);
    ASSERT_EQ(plain.tabs.back().sections.size(), 1u);
    EXPECT_EQ(plain.tabs.back().sections[0].title, "Simbolo");
}

// 34. Notifications: founding, revolution and restoration are told; purely technical changes are not.
TEST(HeraldryEvolution, U34_Notifications) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const std::size_t from = s.log.size();
    const sim::ChangeResult r = secede(s, sctx(w), kTag, cluster(w, s, kTag, 2), free_character(s, kTag));
    ASSERT_TRUE(r.ok);
    update(w, s);
    sim::change_regime(s, *w.rules.politics, *w.rules.dynasty, "COR", "revolutionary_republic", "prova");
    update(w, s);
    int adopted = 0;
    std::string told;
    for (const sim::Notice& n : sim::notices(s, from)) {
        adopted += n.kind == "heraldry_adopted" ? 1 : 0;
        if (n.kind.rfind("heraldry", 0) == 0) told += n.kind + ": " + n.text + "\n";
    }
    EXPECT_EQ(adopted, 2) << "the founding and the revolution\n" << told;
    // A change of government: no notice.
    const std::size_t from2 = s.log.size();
    sim::PoliticalEvent gov;
    gov.state = "COR";
    gov.kind = "government";
    sim::record_political_event(s, gov);
    update(w, s);
    EXPECT_EQ(s.log.size(), from2);
}

// 37. The migration of a format-30 save keeps the existing identities (and builds those of states born in play).
TEST(HeraldryEvolution, U37_AFormat30SaveIsMigrated) {
    NEED_WORLD();
    auto g = make_engine_game(w);
    sim::GameState& s = g->state();
    const sim::ChangeResult r = secede(s, sctx(w), kTag, cluster(w, s, kTag, 2), free_character(s, kTag));
    ASSERT_TRUE(r.ok);
    g->advance(3);
    const auto dir = test::temp_dir("heraldry_old");
    fs::remove_all(dir);
    fs::create_directories(dir);
    std::string error;
    ASSERT_TRUE(sim::write_save(*g, {}, dir / "a.json", error)) << error;
    nlohmann::json old;
    {
        std::ifstream in(dir / "a.json");
        in >> old;
    }
    old["meta"]["format"] = 30;
    old["state"].erase("heraldry");
    test::reseal_save(old);
    {
        std::ofstream out(dir / "old.json");
        out << old.dump();
    }
    sim::SaveMeta read;
    std::vector<std::string> warnings;
    auto o = sim::load_save(dir / "old.json", kRepo, error, warnings, &read);
    ASSERT_TRUE(o.has_value()) << error;
    EXPECT_EQ(read.migrated_from, 30);
    EXPECT_FALSE(o->state().heraldry.built) << "built on install, from the registry and ED-3.3's fields";
    sim::install_core_rules(*o);
    (void)sim::install_engine_systems(*o, const_cast<World&>(w).rules, &*w.map, w.graph);
    const sim::GameState& y = o->state();
    ASSERT_TRUE(y.heraldry.built);
    for (const world::Nation& n : s.campaign.nations) {
        if (n.tag == r.tag) continue;
        const sim::HeraldicVersion* a = sim::current_heraldry(s, n.tag);
        const sim::HeraldicVersion* b = sim::current_heraldry(y, n.tag);
        ASSERT_NE(b, nullptr) << n.tag;
        EXPECT_EQ(b->asset, a->asset) << n.tag;
        EXPECT_EQ(b->provenance, a->provenance) << n.tag;
    }
    // The state born before ED-3.4 is read from what ED-3.3 recorded: provisional.
    ASSERT_NE(sim::current_heraldry(y, r.tag), nullptr);
    EXPECT_EQ(sim::current_heraldry(y, r.tag)->provenance, "provisional");
    EXPECT_EQ(o->checksum(), g->checksum());
    fs::remove_all(dir);
}

// 38. No missing asset crashes or leaves an invalid reference.
TEST(HeraldryEvolution, U38_MissingAssetsNeverCrash) {
    std::string error;
    EXPECT_FALSE(game::render_heraldic_key(catalog(), kRepo, game::asset_variant_key("assets/heraldry/nessuno/manca.png", heraldry::Variant::Monochrome), error).has_value());
    EXPECT_FALSE(error.empty());
    error.clear();
    EXPECT_FALSE(game::render_heraldic_key(catalog(), kRepo, "heraldry:comp:principal::non|una|chiave", error).has_value());
    EXPECT_FALSE(error.empty());
    error.clear();
    EXPECT_FALSE(game::render_heraldic_key(catalog(), kRepo, "heraldry:boh", error).has_value());
    heraldry::Composition c;
    c.field = {"azure", "argent"};
    c.charge = "mullet";
    c.charge_tincture = "or";
    EXPECT_TRUE(game::render_heraldic_key(catalog(), kRepo, game::composition_key(c.key(), heraldry::Variant::Ceremonial, "crown"), error).has_value()) << error;
    EXPECT_TRUE(game::render_heraldic_key(catalog(), kRepo, game::flag_key(c.key()), error).has_value()) << error;
    // A version pointing to an entity the registry does not know: the provisional mark, no crash.
    const game::CardSymbol none = game::card_symbol(nullptr, "entita_inesistente");
    EXPECT_FALSE(none.present);
}

// --- regressions ------------------------------------------------------------------------------------------------------
// The heraldry never changes the simulation: the same campaign with and without it has the same checksum.
TEST(HeraldryEvolution, R01_TheHeraldryNeverChangesTheSimulation) {
    NEED_WORLD();
    auto with = make_engine_game(w, true);
    auto without = make_engine_game(w, false);
    with->advance(400);
    without->advance(400);
    EXPECT_EQ(with->checksum(), without->checksum());
    EXPECT_TRUE(with->state().heraldry.built);
    EXPECT_FALSE(without->state().heraldry.built);
    // And it is deterministic.
    auto again = make_engine_game(w, true);
    again->advance(400);
    EXPECT_EQ(sim::heraldry_digest(again->state()), sim::heraldry_digest(with->state()));
}

// Movements with a political structure get a symbol of their own; an independence state takes it as its emblem.
TEST(HeraldryEvolution, R02_AMovementSymbolBecomesTheNationalEmblem) {
    NEED_WORLD();
    auto g = make_game(w);
    sim::GameState& s = g->state();
    const auto ps = cluster(w, s, kTag, 3);
    const sim::RebellionContext rc{&*w.rules.rebellion, &*w.rules.military, w.graph.get(), w.rules.economy ? &*w.rules.economy : nullptr, &*w.rules.politics,
                                   w.rules.dynasty.get(), w.rules.statehood.get(), nullptr};
    for (const std::string& p : ps) s.discontent[p].value = 700;
    const std::uint64_t id = sim::found_movement(s, rc, kTag, "independence", ps, {"taxes"});
    update(w, s);
    EXPECT_FALSE(s.heraldry.movements.count(id)) << "no symbol before it has a political structure";
    s.movements.at(id).organization = 700;
    s.movements.at(id).stage = "movement";
    ASSERT_TRUE(sim::start_insurrection(s, rc, id).ok);
    update(w, s);
    ASSERT_TRUE(s.heraldry.movements.count(id));
    const std::string symbol = s.heraldry.movements.at(id).composition;
    sim::start_civil_war(s, rc, id, "prova");
    for (const std::string& p : ps) s.campaign.provinces.at(p).controller = s.movements.at(id).side();
    const sim::ChangeResult r = sim::found_from_movement(s, sctx(w), id);
    ASSERT_TRUE(r.ok) << r.reason;
    update(w, s);
    const sim::HeraldicVersion* v = sim::current_heraldry(s, r.tag);
    ASSERT_NE(v, nullptr);
    if (v->provenance == "provisional") {  // founded without a head: provisional first, then the movement's symbol
        for (int m = 0; m <= w.rules.heraldry->provisional_months; ++m) {
            s.today += 31;
            ++s.months_run;
            update(w, s);
        }
        v = sim::current_heraldry(s, r.tag);
        ASSERT_NE(v, nullptr);
    }
    EXPECT_EQ(v->provenance, "derived");
    EXPECT_EQ(v->derived_from, "movimento " + std::to_string(id));
    auto a = heraldry::Composition::from_key(symbol), b = sim::composition_of(*v);
    ASSERT_TRUE(a && b);
    a->inescutcheon.clear();
    b->inescutcheon.clear();
    a->tradition = b->tradition;
    EXPECT_EQ(*a, *b);
}
