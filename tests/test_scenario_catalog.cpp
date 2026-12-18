// Phase 4.6 (docs/reports/PHASE_4_6_SCENARIO_CATALOG_REPORT.md): the catalog of the historical scenarios and the new
// start date. world::ScenarioCatalog lists the manifests (no module read); validate_entry reads and checks one scenario
// when its card is opened; select_scenario hands the choice on. Tests 1-37 of the brief, by name (P46_NN_...).
// Historical results use the real scenarios (world_1444, demo_1444, italia_1492). The synthetic scenarios are TEST
// FIXTURES (id "fixture_*", names "Fixture ...", temporary folders), for the structure only: their data are not history.
// The interface is driven in the real game by artifacts/phase-4.6/scripts/s46_catalog.txt; here its logic.
// The benchmark (AETERNUM_P46_BENCH=<file.json>) is at the end.

#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>

#include <nlohmann/json.hpp>

#include "provinces/sha256.hpp"
#include "sim/engine.hpp"
#include "sim/invariants.hpp"
#include "sim/save.hpp"
#include "test_support.hpp"
#include "world/scenario.hpp"
#include "world/world_map_io.hpp"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#endif

using namespace aeternum;
namespace fs = std::filesystem;
using nlohmann::json;
using world::CatalogFilter;
using world::CatalogSort;
using world::Playability;
using world::ScenarioSeverity;
using world::TechnicalStatus;

namespace {

const fs::path kRepo = test::source_dir();

struct World {
    sim::EngineRules rules;
    std::optional<world::WorldMap> map;
    std::shared_ptr<sim::MovementGraph> graph;
    std::vector<std::string> units;
};
World* world_or_null() {
    static const std::unique_ptr<World> w = []() -> std::unique_ptr<World> {
        if (!fs::exists(kRepo / "data/geo/build/world.aegeo")) return nullptr;
        auto x = std::make_unique<World>();
        x->rules = sim::load_engine_rules(kRepo);
        std::string error;
        x->map = world::read_world_map(kRepo / "data/geo/build/world.aegeo", error);
        if (!x->map || !x->rules.military || !x->rules.economy || !x->rules.diplomacy) return nullptr;
        x->graph = sim::build_engine_graph(*x->map, kRepo, x->rules);
        x->units = sim::unit_type_ids(x->rules);
        return x->graph ? std::move(x) : nullptr;
    }();
    return w.get();
}
#define NEED_WORLD()                                                   \
    World* W = world_or_null();                                        \
    if (!W) GTEST_SKIP() << "world map not imported or rules missing"; \
    World& w = *W

std::string read_all(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}
void write_all(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}
std::string sha_of(const fs::path& p) { return provinces::sha256_hex(read_all(p)); }

sim::Setup setup_for(std::uint64_t seed = 1444) {
    sim::Setup s;
    s.seed = seed;
    return s;
}

world::Scenario real(const std::string& id, world::ScenarioReport* out = nullptr) {
    world::ScenarioReport report;
    auto s = world::load_scenario(kRepo, id, report);
    EXPECT_TRUE(s.has_value()) << (report.first_error() ? report.first_error()->message : "");
    if (out) *out = report;
    return s ? std::move(*s) : world::Scenario{};
}

std::unique_ptr<sim::Simulation> start(World& w, const world::Scenario& sc, std::uint64_t seed = 1444) {
    std::string error;
    auto s = sim::start_scenario(sc, setup_for(seed), w.rules, &*w.map, w.graph, error);
    EXPECT_TRUE(s.has_value()) << error;
    return s ? std::make_unique<sim::Simulation>(std::move(*s)) : nullptr;
}

std::string ids(const std::vector<const world::CatalogEntry*>& rows) {
    std::string out;
    for (const auto* e : rows) out += (out.empty() ? "" : ",") + e->id;
    return out;
}
std::string all_findings(const world::ScenarioReport& r) {
    std::string s;
    for (const auto& f : r.findings) s += f.code + ": " + f.message + "\n";
    return s;
}

// --- test fixtures: synthetic scenarios in a temporary repository root ------------------------------------------
// States on real provinces of the map, so the references can be checked. Not history: structure.
json fixture_manifest(const std::string& id, const std::string& name, const std::string& date) {
    const std::string file = "data/campaigns/" + id + "/campaign.json";
    return {{"schema", 1},
            {"id", id},
            {"name", name},
            {"start_date", date},
            {"data_version", 1},
            {"status", "draft"},
            {"geography", "data/geo/world.aegeo"},
            {"modules", {{"politics", {{"file", file}, {"section", "nations"}}}, {"territory", {{"file", file}, {"section", "provinces"}}}}}};
}
json fixture_campaign(const std::string& id, const std::string& date) {
    const auto nation = [](const char* tag, const char* name, const char* capital) {
        return json{{"tag", tag}, {"name", name}, {"color", "#806040"}, {"government", "fixture"}, {"capital", capital}};
    };
    return {{"id", id},
            {"name", "Fixture"},
            {"status", "demo"},
            {"start_date", date},
            {"nations", {nation("AAA", "Alfa", "venezia"), nation("BBB", "Beta", "milano")}},
            {"provinces", {{"venezia", {{"owner", "AAA"}}}, {"padova", {{"owner", "AAA"}}}, {"milano", {{"owner", "BBB"}}}}}};
}
struct Root {
    fs::path dir;
    explicit Root(const std::string& name) : dir(test::temp_dir("catalog4_6_" + name)) {
        std::error_code ec;
        fs::remove_all(dir, ec);
        write_all(dir / "data/geo/world.aegeo", "fixture: only its presence is checked by the loader");
    }
    void add_manifest(const std::string& id, json manifest, const std::string& date) const {
        write_all(dir / "data/campaigns" / id / "scenario.json", manifest.dump(1, '\t'));
        write_all(dir / "data/campaigns" / id / "campaign.json", fixture_campaign(id, date).dump(1, '\t'));
    }
    void add(const std::string& id, const std::string& name, const std::string& date, const json& extra = json::object()) const {
        json m = fixture_manifest(id, name, date);
        for (const auto& [k, v] : extra.items()) m[k] = v;
        add_manifest(id, m, date);
    }
};

const json kHistoricalFields = {{"kind", "historical"}, {"historical_status", "draft"}, {"limitations", {"Fixture: dati non storici."}}};

double working_set_mb() {
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS pmc{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof pmc)) return static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0);
#endif
    return 0.0;
}

}  // namespace

// --- catalog ------------------------------------------------------------------------------------------------------

TEST(Catalog46, P46_01_ListsTheScenarios) {
    const auto cat = world::ScenarioCatalog::scan(kRepo);
    std::set<std::string> found;
    for (const auto& e : cat.entries) found.insert(e.id);
    EXPECT_EQ(found, (std::set<std::string>{"demo_1444", "italia_1492", "world_1444"}));
    for (const auto& f : cat.findings) EXPECT_NE(f.severity, ScenarioSeverity::Error) << f.message;
    for (const auto& e : cat.entries) {
        ASSERT_TRUE(e.manifest) << e.id;
        EXPECT_EQ(e.technical, TechnicalStatus::Unchecked) << "the list reads manifests only: " << e.id;
        EXPECT_FALSE(e.validation) << e.id;
    }
}

TEST(Catalog46, P46_02_IdsAreUniqueAndStable) {
    Root r("ids");
    r.add("fixture_a", "Fixture A", "1500-01-01");
    json copy = fixture_manifest("fixture_a", "Fixture copia", "1500-01-01");  // a second folder declaring the same id
    r.add_manifest("fixture_b", copy, "1500-01-01");
    auto cat = world::ScenarioCatalog::scan(r.dir);
    ASSERT_EQ(cat.entries.size(), 2u);
    std::size_t dup = 0;
    for (const auto& f : cat.findings) dup += f.code == "scenario.duplicate_id" ? 1u : 0u;
    EXPECT_EQ(dup, 1u);
    for (const auto& e : cat.entries) EXPECT_EQ(e.playability(), Playability::Unavailable) << e.id << ": a duplicate is never offered";
    // The id is the folder's: renaming the scenario does not change it.
    Root r2("rename");
    r2.add("fixture_a", "Fixture, primo nome", "1500-01-01");
    const auto before = world::ScenarioCatalog::scan(r2.dir);
    r2.add("fixture_a", "Fixture, nome cambiato", "1500-01-01");
    const auto after = world::ScenarioCatalog::scan(r2.dir);
    ASSERT_TRUE(before.find("fixture_a") && after.find("fixture_a"));
    EXPECT_NE(before.find("fixture_a")->name(), after.find("fixture_a")->name());
    EXPECT_TRUE(after.by_name("primo nome").empty());
    EXPECT_EQ(after.by_name("cambiato").size(), 1u);
    // The real ids are unique.
    const auto real_cat = world::ScenarioCatalog::scan(kRepo);
    std::set<std::string> seen;
    for (const auto& e : real_cat.entries) EXPECT_TRUE(seen.insert(e.manifest->id).second) << e.id;
}

TEST(Catalog46, P46_03_ChronologicalOrderUsesRealDates) {
    Root r("dates");
    // The names say other years on purpose: the order follows the dates, never the titles' text.
    r.add("fixture_c", "Anno 1300 (fixture)", "1500-12-31");
    r.add("fixture_a", "Anno 1900 (fixture)", "1499-11-30");
    r.add("fixture_b", "Anno 1000 (fixture)", "1500-02-01");
    r.add("fixture_d", "Anno 1400 (fixture)", "1500-02-01");  // same day as b: by name, so "Anno 1000" first
    json bad = fixture_manifest("fixture_e", "Data illeggibile (fixture)", "1500-13-01");
    r.add_manifest("fixture_e", bad, "1500-01-01");
    const auto cat = world::ScenarioCatalog::scan(r.dir);
    EXPECT_EQ(ids(cat.query({})), "fixture_a,fixture_b,fixture_d,fixture_c,fixture_e") << "an unreadable date goes last";
    const auto real_cat = world::ScenarioCatalog::scan(kRepo);  // the rows point into it: keep it alive
    const auto real_rows = real_cat.query({});
    EXPECT_EQ(ids(real_rows), "demo_1444,world_1444,italia_1492");
}

TEST(Catalog46, P46_04_AlphabeticalOrder) {
    Root r("names");
    r.add("fixture_z", "alfa (fixture)", "1600-01-01");
    r.add("fixture_y", "Beta (fixture)", "1450-01-01");
    r.add("fixture_x", "ALFINE (fixture)", "1700-01-01");
    world::CatalogQuery q;
    q.sort = CatalogSort::Name;
    EXPECT_EQ(ids(world::ScenarioCatalog::scan(r.dir).query(q)), "fixture_z,fixture_x,fixture_y") << "without regard to case";
    EXPECT_EQ(ids(world::ScenarioCatalog::scan(kRepo).query(q)), "demo_1444,italia_1492,world_1444");
}

TEST(Catalog46, P46_05_Search) {
    const auto cat = world::ScenarioCatalog::scan(kRepo);
    EXPECT_EQ(ids(cat.by_name("ITALIA")), "demo_1444,italia_1492") << "the demo's name says Italia too";
    EXPECT_EQ(ids(cat.by_name("1492")), "italia_1492");
    EXPECT_EQ(ids(cat.by_name("world_")), "world_1444") << "the id is searched as well";
    EXPECT_EQ(ids(cat.by_name("guerre d'italia")), "italia_1492") << "and the subtitle";
    EXPECT_TRUE(cat.by_name("Cartagine").empty());
    EXPECT_EQ(cat.find("italia_1492")->id, "italia_1492");
    EXPECT_EQ(cat.find("nessuno"), nullptr);
    EXPECT_EQ(ids(cat.on_date("1444-01-01")), "demo_1444,world_1444");
    EXPECT_EQ(ids(cat.on_date("1492-01-01")), "italia_1492");
}

TEST(Catalog46, P46_06_Filters) {
    const auto cat = world::ScenarioCatalog::scan(kRepo);
    world::CatalogQuery q;
    q.filter = CatalogFilter::Playable;
    EXPECT_EQ(ids(cat.query(q)), "world_1444,italia_1492");
    q.filter = CatalogFilter::Historical;
    EXPECT_EQ(ids(cat.query(q)), "world_1444,italia_1492");
    q.filter = CatalogFilter::NotHistorical;
    EXPECT_EQ(ids(cat.query(q)), "demo_1444");
    q = {};
    q.from_year = 1450;
    EXPECT_EQ(ids(cat.query(q)), "italia_1492");
    q.from_year = 1500;
    q.to_year = 1599;
    EXPECT_TRUE(cat.query(q).empty());
    q.from_year = 1400;
    q.to_year = 1499;
    q.text = "mondo";
    EXPECT_EQ(ids(cat.query(q)), "world_1444") << "search and period together";
}

TEST(Catalog46, P46_07_MissingManifest) {
    Root r("nomanifest");
    r.add("fixture_ok", "Fixture valida", "1500-01-01", kHistoricalFields);
    write_all(r.dir / "data/campaigns/fixture_lonely/campaign.json", fixture_campaign("fixture_lonely", "1500-01-01").dump());
    const auto cat = world::ScenarioCatalog::scan(r.dir);
    EXPECT_EQ(ids(cat.query({})), "fixture_ok") << "a folder without a manifest is not a scenario";
    std::size_t missing = 0;
    for (const auto& f : cat.findings) missing += f.code == "scenario.manifest_missing" ? 1u : 0u;
    EXPECT_EQ(missing, 1u);
}

TEST(Catalog46, P46_08_UnavailableScenario) {
    NEED_WORLD();
    Root r("unavailable");
    r.add("fixture_off", "Fixture disattivata", "1500-01-01", json{{"kind", "historical"}, {"historical_status", "draft"}, {"limitations", {"x"}}, {"enabled", false}});
    r.add("fixture_hole", "Fixture senza file", "1500-01-01", kHistoricalFields);
    fs::remove(r.dir / "data/campaigns/fixture_hole/campaign.json");
    auto cat = world::ScenarioCatalog::scan(r.dir);
    EXPECT_EQ(cat.find("fixture_hole")->technical, TechnicalStatus::Incomplete) << "a module's file is missing: seen without reading anything";
    EXPECT_EQ(cat.find("fixture_hole")->playability(), Playability::Unavailable);
    for (const char* id : {"fixture_off", "fixture_hole"}) {
        world::validate_entry(*cat.find(id), r.dir, *w.map, &w.units);
        std::string why;
        EXPECT_FALSE(world::select_scenario(*cat.find(id), why)) << id;
        EXPECT_FALSE(why.empty()) << id;
        EXPECT_EQ(cat.find(id)->playability(), Playability::Unavailable) << id;
    }
    EXPECT_EQ(cat.find("fixture_off")->technical, TechnicalStatus::Loadable) << "disabled is not broken";
    world::CatalogQuery q;
    q.filter = CatalogFilter::Playable;
    EXPECT_TRUE(cat.query(q).empty());
}

TEST(Catalog46, P46_09_DemoScenarioStaysADemo) {
    NEED_WORLD();
    auto cat = world::ScenarioCatalog::scan(kRepo);
    world::CatalogEntry* demo = cat.find("demo_1444");
    ASSERT_TRUE(demo);
    world::validate_entry(*demo, kRepo, *w.map, &w.units);
    EXPECT_EQ(demo->manifest->kind, "demo");
    EXPECT_EQ(world::kind_label(demo->manifest->kind), "dimostrativo");
    EXPECT_EQ(demo->technical, TechnicalStatus::Loadable);
    EXPECT_EQ(demo->playability(), Playability::Experimental) << "loadable, but never offered as history";
    EXPECT_EQ(demo->historical(), world::HistoricalStatus::Unverified);
    world::CatalogQuery q;
    q.filter = CatalogFilter::Historical;
    for (const auto* e : cat.query(q)) EXPECT_NE(e->id, "demo_1444");
    std::string why;
    EXPECT_TRUE(world::select_scenario(*demo, why)) << "still selectable for tests and development: " << why;
}

TEST(Catalog46, P46_10_UnsupportedVersion) {
    Root r("schema");
    json m = fixture_manifest("fixture_next", "Fixture schema 2", "1500-01-01");
    m["schema"] = 2;
    r.add_manifest("fixture_next", m, "1500-01-01");
    auto cat = world::ScenarioCatalog::scan(r.dir);
    ASSERT_EQ(cat.entries.size(), 1u) << "listed, so the player sees why it cannot be used";
    const auto& e = cat.entries.front();
    EXPECT_EQ(e.technical, TechnicalStatus::Unsupported);
    EXPECT_EQ(e.playability(), Playability::Unavailable);
    EXPECT_FALSE(e.manifest) << "another schema is not read as this one";
    EXPECT_EQ(e.name(), "fixture_next");
}

// --- metadata -----------------------------------------------------------------------------------------------------

TEST(Catalog46, P46_11_ReadsTheDateAtItsPrecision) {
    NEED_WORLD();
    world::ScenarioManifest m;
    m.start_date = "1492-04-09";
    EXPECT_EQ(world::start_date_label(m), "9 aprile 1492");
    m.date_precision = "month";
    EXPECT_EQ(world::start_date_label(m), "aprile 1492") << "the day is not shown when the sources do not give it";
    m.date_precision = "year";
    EXPECT_EQ(world::start_date_label(m), "1492");
    m.start_date = "1492-01-01";
    m.date_precision = "day";
    EXPECT_EQ(world::start_date_label(m), "1º gennaio 1492");
    // A start that is not 1 January runs in the engine on its own day.
    Root r("april");
    r.add("fixture_april", "Fixture al 9 aprile", "1492-04-09", kHistoricalFields);
    world::ScenarioReport report;
    auto sc = world::load_scenario(r.dir, "fixture_april", report);
    ASSERT_TRUE(sc) << all_findings(report);
    auto s = start(w, *sc);
    ASSERT_TRUE(s);
    EXPECT_EQ(sim::format_iso(s->state().date()), "1492-04-09");
    s->run(30);
    EXPECT_EQ(sim::format_iso(s->state().date()), "1492-05-09");
    EXPECT_TRUE(sim::check_invariants(s->state(), 5).empty());
    json bad = fixture_manifest("fixture_prec", "Fixture", "1492-04-09");
    bad["date_precision"] = "season";
    world::ScenarioReport r2;
    (void)world::parse_scenario_manifest(bad.dump(), "fixture", r2);
    EXPECT_EQ(r2.count("scenario.field_value"), 1u);
}

TEST(Catalog46, P46_12_ReadsTheDescriptions) {
    const auto cat = world::ScenarioCatalog::scan(kRepo);
    for (const char* id : {"world_1444", "demo_1444", "italia_1492"}) {
        const auto& m = *cat.find(id)->manifest;
        EXPECT_FALSE(m.name.empty()) << id;
        EXPECT_FALSE(m.subtitle.empty()) << id;
        EXPECT_FALSE(m.summary.empty()) << id;
        EXPECT_FALSE(m.description.empty()) << id;
        EXPECT_FALSE(m.limitations.empty()) << id;
    }
    EXPECT_NE(cat.find("italia_1492")->manifest->summary.find("Lorenzo de' Medici"), std::string::npos);
}

TEST(Catalog46, P46_13_ReadsTheGeography) {
    const auto cat = world::ScenarioCatalog::scan(kRepo);
    EXPECT_EQ(cat.find("world_1444")->manifest->region, "Mondo intero");
    EXPECT_EQ(cat.find("italia_1492")->manifest->region, "Penisola italiana e isole");
    EXPECT_NE(cat.find("italia_1492")->manifest->coverage.find("50 province"), std::string::npos);
    EXPECT_EQ(cat.find("italia_1492")->manifest->declared_states, 19);
    EXPECT_EQ(cat.find("italia_1492")->manifest->declared_provinces, 50);
    EXPECT_EQ(cat.find("world_1444")->manifest->declared_provinces, 2934);
}

TEST(Catalog46, P46_14_MissingMetadataIsNotInvented) {
    Root r("bare");
    r.add("fixture_bare", "Fixture senza metadati", "1500-01-01");
    const auto cat = world::ScenarioCatalog::scan(r.dir);
    const auto& e = *cat.find("fixture_bare");
    EXPECT_TRUE(e.manifest_findings.empty()) << "the 4.6 fields are optional";
    EXPECT_EQ(e.manifest->kind, "");
    EXPECT_EQ(world::kind_label(e.manifest->kind), "non dichiarato");
    EXPECT_EQ(e.historical(), world::HistoricalStatus::Unverified) << "not declared is not verified";
    EXPECT_EQ(e.playability(), Playability::Experimental) << "an undeclared kind is not offered as history";
    EXPECT_TRUE(e.manifest->region.empty());
    EXPECT_TRUE(e.manifest->sources.empty());
    EXPECT_FALSE(e.manifest->declared_states);
    json bad = fixture_manifest("fixture_x", "Fixture", "1500-01-01");
    bad["kind"] = "fantasy";
    bad["historical_status"] = "certain";
    bad["counts"] = {{"states", -3}};
    world::ScenarioReport rep;
    (void)world::parse_scenario_manifest(bad.dump(), "fixture", rep);
    EXPECT_EQ(rep.count("scenario.field_value"), 2u) << all_findings(rep);
    EXPECT_EQ(rep.count("scenario.field_type"), 1u) << all_findings(rep);
}

TEST(Catalog46, P46_15_Provenance) {
    NEED_WORLD();
    world::ScenarioReport report;
    const auto sc = real("italia_1492", &report);
    ASSERT_TRUE(sc.provenance.present);
    EXPECT_EQ(sc.provenance.reviewed, 0u) << "nothing reviewed by a person";
    EXPECT_GT(sc.provenance.claims[static_cast<std::size_t>(world::DataOrigin::Documented)], 0u);
    EXPECT_GT(sc.provenance.claims[static_cast<std::size_t>(world::DataOrigin::Reconstruction)], 0u);
    // Claiming "verified" without a review is said, and the catalog does not believe it.
    Root r("verified");
    r.add("fixture_claim", "Fixture che si dice verificata", "1500-01-01", json{{"kind", "historical"}, {"historical_status", "verified"}, {"limitations", {"x"}}});
    auto cat = world::ScenarioCatalog::scan(r.dir);
    world::CatalogEntry& e = *cat.find("fixture_claim");
    EXPECT_EQ(e.historical(), world::HistoricalStatus::Verified) << "before the check, the manifest's word";
    world::validate_entry(e, r.dir, *w.map, &w.units);
    EXPECT_EQ(e.validation->count("scenario.historical_status_unsupported"), 1u);
    EXPECT_EQ(e.historical(), world::HistoricalStatus::Unverified);
    EXPECT_EQ(e.playability(), Playability::InDevelopment);
}

TEST(Catalog46, P46_16_ValidationStatus) {
    NEED_WORLD();
    auto cat = world::ScenarioCatalog::scan(kRepo);
    for (const char* id : {"world_1444", "demo_1444", "italia_1492"}) {
        world::CatalogEntry& e = *cat.find(id);
        EXPECT_EQ(e.technical, TechnicalStatus::Unchecked);
        world::validate_entry(e, kRepo, *w.map, &w.units);
        ASSERT_TRUE(e.validation) << id;
        EXPECT_EQ(e.technical, TechnicalStatus::Loadable) << id << "\n" << all_findings(*e.validation);
        EXPECT_EQ(e.validation->count(ScenarioSeverity::Error), 0u) << id;
        EXPECT_EQ(e.validation->count("scenario.counts_mismatch"), 0u) << id << ": the manifest's counts agree with the data";
    }
    EXPECT_EQ(cat.find("world_1444")->validation->count(ScenarioSeverity::Warning), 4u) << "the four capitals of phase 4.5";
    EXPECT_EQ(cat.find("italia_1492")->validation->count(ScenarioSeverity::Warning), 0u);
    // Wrong counts are a warning, not a correction.
    Root r("counts");
    r.add("fixture_counts", "Fixture", "1500-01-01", json{{"counts", {{"states", 5}, {"provinces", 3}}}});
    auto fc = world::ScenarioCatalog::scan(r.dir);
    world::validate_entry(*fc.find("fixture_counts"), r.dir, *w.map, &w.units);
    EXPECT_EQ(fc.find("fixture_counts")->validation->count("scenario.counts_mismatch"), 1u);
    EXPECT_EQ(fc.find("fixture_counts")->manifest->declared_states, 5) << "the manifest is reported, never corrected";
}

TEST(Catalog46, P46_17_TechnicalAndHistoricalApart) {
    NEED_WORLD();
    Root r("apart");
    r.add("fixture_draft", "Fixture bozza con limiti", "1500-01-01", kHistoricalFields);
    r.add("fixture_nolimits", "Fixture bozza senza limiti", "1500-01-01", json{{"kind", "historical"}, {"historical_status", "draft"}});
    r.add("fixture_unverified", "Fixture non verificata", "1500-01-01", json{{"kind", "historical"}, {"historical_status", "unverified"}, {"limitations", {"x"}}});
    auto cat = world::ScenarioCatalog::scan(r.dir);
    for (auto& e : cat.entries) {
        world::validate_entry(e, r.dir, *w.map, &w.units);
        EXPECT_EQ(e.technical, TechnicalStatus::Loadable) << e.id << ": every one loads";
    }
    EXPECT_EQ(cat.find("fixture_draft")->playability(), Playability::AvailableWithWarnings);
    EXPECT_EQ(cat.find("fixture_nolimits")->playability(), Playability::InDevelopment) << "partial history needs its limits declared";
    EXPECT_EQ(cat.find("fixture_unverified")->playability(), Playability::InDevelopment);
    EXPECT_NE(world::technical_label(TechnicalStatus::Loadable), world::historical_label(world::HistoricalStatus::Verified));
}

// --- the new scenario: Italy, 1 January 1492 ------------------------------------------------------------------------

TEST(Catalog46, P46_18_LoadsItalia1492) {
    world::ScenarioReport report;
    const auto sc = real("italia_1492", &report);
    EXPECT_EQ(sc.manifest.start_date, "1492-01-01");
    EXPECT_EQ(sc.world.start_date, "1492-01-01");
    EXPECT_EQ(sc.world.nations.size(), 19u);
    EXPECT_EQ(sc.world.provinces.size(), 50u);
    EXPECT_EQ(sc.manifest.kind, "historical");
    EXPECT_FALSE(sc.content_sha256.empty());
}

TEST(Catalog46, P46_19_ValidatesItalia1492) {
    NEED_WORLD();
    world::ScenarioReport report;
    const auto sc = real("italia_1492", &report);
    world::validate_scenario(sc, *w.map, report, &w.units);
    EXPECT_EQ(report.count(ScenarioSeverity::Error), 0u) << all_findings(report);
    EXPECT_EQ(report.count(ScenarioSeverity::Warning), 0u) << all_findings(report);
    EXPECT_EQ(report.count("scenario.nation_not_yet"), 0u);
    EXPECT_EQ(report.count("scenario.ruler_dead"), 0u);
    EXPECT_EQ(report.count("scenario.ruler_generated"), 0u) << "every state has a documented head or a declared government";
}

TEST(Catalog46, P46_20_StartsAndRunsItalia1492) {
    NEED_WORLD();
    auto s = start(w, real("italia_1492"));
    ASSERT_TRUE(s);
    EXPECT_EQ(sim::format_iso(s->state().date()), "1492-01-01");
    EXPECT_TRUE(sim::check_invariants(s->state(), 5).empty());
    s->run(30);
    EXPECT_EQ(sim::format_iso(s->state().date()), "1492-01-31");
    EXPECT_TRUE(sim::check_invariants(s->state(), 5).empty());
}

TEST(Catalog46, P46_21_TerritorialCoherence) {
    NEED_WORLD();
    const auto sc = real("italia_1492");
    const std::set<std::string> extra{"san_marino", "vatican", "malta", "monaco"};
    for (const auto& [id, p] : sc.world.provinces) {
        const world::ProvinceRecord* rec = w.map->province(id);
        ASSERT_TRUE(rec) << id;
        EXPECT_TRUE(rec->set_id == "italia_pilota" || extra.contains(id)) << id << ": outside the scenario's area";
        EXPECT_FALSE(p.owner.empty()) << id;
        EXPECT_TRUE(sc.world.nation(p.owner)) << id;
    }
    const std::map<std::string, std::string> holders{{"genova", "GEN"}, {"corsica", "GEN"}, {"milano", "MIL"},      {"venezia", "VEN"},
                                                     {"ferrara", "FER"}, {"modena", "FER"},  {"roma", "STA"},        {"vatican", "STA"},
                                                     {"napoli", "NAP"},  {"val_di_mazara", "SIC"}, {"malta", "SIC"}, {"cagliari", "SAR"},
                                                     {"urbino", "URB"},  {"firenze", "FIR"}, {"san_marino", "SAN"}};
    for (const auto& [id, tag] : holders) EXPECT_EQ(sc.world.state(id)->owner, tag) << id;
    for (const auto& n : sc.world.nations)
        if (!n.capital.empty() && sc.world.state(n.capital)) EXPECT_EQ(sc.world.state(n.capital)->owner, n.tag) << n.tag << ": capital " << n.capital;
}

TEST(Catalog46, P46_22_PoliticalCoherence) {
    const auto sc = real("italia_1492");
    const auto old = real("world_1444");
    // Who rules on 1 January 1492, from the cited sources.
    const std::map<std::string, std::string> heads{{"VEN", "Agostino Barbarigo"}, {"STA", "Innocenzo VIII"},     {"FIR", "Lorenzo de' Medici"},
                                                   {"MIL", "Gian Galeazzo Maria Sforza"}, {"FER", "Ercole I d'Este"}, {"SAV", "Carlo II di Savoia"},
                                                   {"SIC", "Ferdinando II d'Aragona"},     {"SAR", "Ferdinando II d'Aragona"}};
    for (const auto& [tag, name] : heads) EXPECT_EQ(sc.world.nation(tag)->head.name, name) << tag;
    EXPECT_TRUE(sc.world.nation("FIR")->head.de_facto);
    for (const char* tag : {"GEN", "LUC", "SIE", "SAN"}) {
        EXPECT_TRUE(sc.world.nation(tag)->head.name.empty()) << tag << ": no ruler invented";
        EXPECT_FALSE(sc.world.nation(tag)->government_kind.empty()) << tag;
    }
    for (const auto& n : sc.world.nations) {
        if (n.head.name.empty()) continue;
        EXPECT_LE(n.head.reign_start.substr(0, 4), std::string("1492")) << n.tag;
        if (!n.head.death.empty()) EXPECT_GE(n.head.death.substr(0, 4), std::string("1492")) << n.tag;
    }
    // Not the 1444 world with another date: polities and heads changed.
    EXPECT_FALSE(sc.world.nation("SFO")) << "Francesco Sforza's March is gone";
    EXPECT_TRUE(old.world.nation("SFO"));
    EXPECT_NE(sc.world.nation("VEN")->head.name, old.world.nation("VEN")->head.name);
    EXPECT_NE(sc.world.nation("FER")->name, old.world.nation("FER")->name) << "a duchy since 1471";
}

TEST(Catalog46, P46_23_DiplomaticCoherence) {
    const auto sc = real("italia_1492");
    ASSERT_EQ(sc.world.relations.size(), 1u) << "only what the sources document";
    EXPECT_EQ(sc.world.relations[0].type, "personal_union");
    EXPECT_EQ(sc.world.nation("GEN")->overlord, "MIL") << "Genoa held by the Sforza (1488-1499)";
    EXPECT_EQ(sc.world.nation("URB")->overlord, "STA");
    EXPECT_EQ(sc.world.nation("BOL")->overlord, "STA");
    // No alliance of 1444 copied over.
    for (const auto& r : sc.world.relations) EXPECT_NE(r.type, "alliance");
    for (const auto& r : sc.world.relations) EXPECT_NE(r.type, "war");
}

TEST(Catalog46, P46_24_SystemsRebuilt) {
    NEED_WORLD();
    world::ScenarioReport report;
    const auto sc = real("italia_1492", &report);
    std::string error;
    sim::ScenarioStart started;
    auto s = sim::start_scenario(sc, setup_for(), w.rules, &*w.map, w.graph, error, &started);
    ASSERT_TRUE(s) << error;
    const auto& st = s->state();
    EXPECT_EQ(st.courts.size(), 19u);
    EXPECT_EQ(st.countries.size(), 19u);
    EXPECT_GT(st.armies.size(), 0u) << "raised by the rules (AETERNUM data, not history)";
    EXPECT_GT(started.events.scheduled, 0) << "documented deaths and reign ends of 1492 and after";
    for (const auto& [tag, c] : st.courts)
        if (!sc.world.nation(tag)->head.name.empty()) EXPECT_TRUE(st.characters.contains(c.ruler)) << tag;
    EXPECT_EQ(st.characters.at(st.courts.at("VEN").ruler).note, "sovrano documentato nello scenario del 1492") << "the start year, not 1444";
}

TEST(Catalog46, P46_25_Determinism) {
    NEED_WORLD();
    const auto sc = real("italia_1492");
    auto a = start(w, sc, 1492), b = start(w, sc, 1492);
    ASSERT_TRUE(a && b);
    EXPECT_EQ(a->checksum(), b->checksum());
    a->run(60);
    b->run(60);
    EXPECT_EQ(a->checksum(), b->checksum());
}

TEST(Catalog46, P46_26_StartDatesCompared) {
    NEED_WORLD();
    auto a = start(w, real("world_1444")), b = start(w, real("italia_1492"));
    ASSERT_TRUE(a && b);
    EXPECT_EQ(a->state().date().year, 1444);
    EXPECT_EQ(b->state().date().year, 1492);
    EXPECT_EQ(b->state().start_day - a->state().start_day, sim::to_serial({1492, 1, 1}) - sim::to_serial({1444, 1, 1}));
    const auto cat = world::ScenarioCatalog::scan(kRepo);
    EXPECT_LT(*cat.find("world_1444")->start(), *cat.find("italia_1492")->start());
}

// --- compatibility ------------------------------------------------------------------------------------------------

TEST(Catalog46, P46_27_World1444Unchanged) {
    NEED_WORLD();
    auto s = start(w, real("world_1444"));
    ASSERT_TRUE(s);
    const auto hex = [](std::uint64_t v) { std::ostringstream o; o << std::hex << std::setw(16) << std::setfill('0') << v; return o.str(); };
    EXPECT_EQ(hex(s->checksum()), "d5b24f7e4a9fe56a") << "the baseline of phase 4.5";
    s->run(1);
    EXPECT_EQ(hex(s->checksum()), "9a530d9265590f75");
    s->run(29);
    EXPECT_EQ(hex(s->checksum()), "efdfc5e8af20cb39");
}

TEST(Catalog46, P46_28_Demo1444Unchanged) {
    NEED_WORLD();
    auto s = start(w, real("demo_1444"));
    ASSERT_TRUE(s);
    const auto hex = [](std::uint64_t v) { std::ostringstream o; o << std::hex << std::setw(16) << std::setfill('0') << v; return o.str(); };
    EXPECT_EQ(hex(s->checksum()), "4b31d1f10b5b4d7d");
    s->run(1);
    EXPECT_EQ(hex(s->checksum()), "699544a1ba8590e3");
    s->run(29);
    EXPECT_EQ(hex(s->checksum()), "4a4d79aeb7a23a9d");
}

namespace {
struct SavedItaly {
    std::unique_ptr<sim::Simulation> sim;
    fs::path dir;
};
SavedItaly start_and_save(World& w) {
    SavedItaly out;
    const auto sc = real("italia_1492");
    out.sim = start(w, sc);
    if (!out.sim) return out;
    out.sim->run(30);
    out.dir = test::temp_dir("catalog4_6_save");
    std::error_code ec;
    fs::remove_all(out.dir, ec);
    fs::create_directories(out.dir);
    std::string error;
    sim::SaveMeta meta;
    meta.scenario_sha256 = sc.campaign_sha256;  // what the game records (Application::save_meta)
    EXPECT_TRUE(sim::write_save(*out.sim, meta, out.dir / "italia.json", error)) << error;
    return out;
}
}  // namespace

TEST(Catalog46, P46_29_SaveAfterStartingTheNewScenario) {
    NEED_WORLD();
    auto saved = start_and_save(w);
    ASSERT_TRUE(saved.sim);
    const json root = json::parse(read_all(saved.dir / "italia.json"));
    EXPECT_EQ(root["meta"]["format"].get<int>(), 36) << "the save format stays 36";
    EXPECT_EQ(root["meta"]["scenario"].get<std::string>(), "italia_1492");
    EXPECT_EQ(root["meta"]["game_date"].get<std::string>(), "1492-01-31");
    EXPECT_EQ(root["meta"]["scenario_sha256"].get<std::string>(), sha_of(kRepo / "data/campaigns/italia_1492/campaign.json"));
}

TEST(Catalog46, P46_30_LoadsTheSave) {
    NEED_WORLD();
    auto saved = start_and_save(w);
    ASSERT_TRUE(saved.sim);
    std::string error;
    std::vector<std::string> warnings;
    sim::SaveMeta meta;
    auto loaded = sim::load_save(saved.dir / "italia.json", kRepo, error, warnings, &meta);
    ASSERT_TRUE(loaded) << error;
    ASSERT_TRUE(sim::complete_load(*loaded, w.rules, &*w.map, w.graph, error)) << error;
    EXPECT_EQ(loaded->checksum(), saved.sim->checksum());
    loaded->run(30);
    saved.sim->run(30);
    EXPECT_EQ(loaded->checksum(), saved.sim->checksum()) << "30 more days after loading, as without the save";
    EXPECT_TRUE(sim::check_invariants(loaded->state(), 5).empty());
}

TEST(Catalog46, P46_31_ScenarioAndCampaignApart) {
    NEED_WORLD();
    const std::vector<fs::path> files{kRepo / "data/campaigns/italia_1492/scenario.json", kRepo / "data/campaigns/italia_1492/campaign.json",
                                      kRepo / "data/provenance/campaigns/italia_1492.json"};
    std::vector<std::string> before;
    for (const auto& f : files) before.push_back(sha_of(f));
    auto cat = world::ScenarioCatalog::scan(kRepo);
    world::validate_entry(*cat.find("italia_1492"), kRepo, *w.map, &w.units);
    const auto sc = real("italia_1492");
    auto saved = start_and_save(w);
    ASSERT_TRUE(saved.sim);
    EXPECT_EQ(sc.world.start_date, "1492-01-01") << "the scenario stays at its start while the campaign moves";
    EXPECT_EQ(saved.sim->state().campaign.start_date, "1492-01-01");
    EXPECT_NE(sim::format_iso(saved.sim->state().date()), "1492-01-01");
    for (std::size_t i = 0; i < files.size(); ++i) EXPECT_EQ(sha_of(files[i]), before[i]) << files[i] << ": catalog, start and save never write the scenario";
}

// --- the interface's logic (the page itself: artifacts/phase-4.6/scripts/s46_catalog.txt in the real game) ----------

TEST(Catalog46, P46_32_TheListReadsManifestsOnly) {
    NEED_WORLD();
    Root r("light");
    r.add("fixture_broken", "Fixture con dati rotti", "1500-01-01", kHistoricalFields);
    write_all(r.dir / "data/campaigns/fixture_broken/campaign.json", "{ non è JSON");
    auto cat = world::ScenarioCatalog::scan(r.dir);
    EXPECT_EQ(cat.find("fixture_broken")->technical, TechnicalStatus::Unchecked) << "the list did not open the data";
    world::validate_entry(*cat.find("fixture_broken"), r.dir, *w.map, &w.units);
    EXPECT_EQ(cat.find("fixture_broken")->technical, TechnicalStatus::NotLoadable) << "the card did";
}

TEST(Catalog46, P46_33_SelectingAScenario) {
    NEED_WORLD();
    auto cat = world::ScenarioCatalog::scan(kRepo);
    world::CatalogEntry& e = *cat.find("italia_1492");
    std::string why;
    EXPECT_FALSE(world::select_scenario(e, why)) << "not before its data were checked";
    EXPECT_NE(why.find("verificato"), std::string::npos) << why;
    world::validate_entry(e, kRepo, *w.map, &w.units);
    const auto sel = world::select_scenario(e, why);
    ASSERT_TRUE(sel) << why;
    EXPECT_EQ(sel->id, "italia_1492");
    EXPECT_EQ(sel->data_version, 1);
    EXPECT_EQ(sel->start_date, "1492-01-01");
    EXPECT_EQ(sel->content_sha256, real("italia_1492").content_sha256);
}

TEST(Catalog46, P46_34_DetailCardData) {
    NEED_WORLD();
    auto cat = world::ScenarioCatalog::scan(kRepo);
    for (const char* id : {"world_1444", "demo_1444", "italia_1492"}) {
        world::CatalogEntry& e = *cat.find(id);
        world::validate_entry(e, kRepo, *w.map, &w.units);
        EXPECT_EQ(e.states, static_cast<std::size_t>(*e.manifest->declared_states)) << id;
        EXPECT_EQ(e.provinces, static_cast<std::size_t>(*e.manifest->declared_provinces)) << id;
        EXPECT_EQ(e.content_sha256.size(), 64u) << id;
        EXPECT_FALSE(e.manifest->sources.empty()) << id;
        EXPECT_FALSE(e.manifest->coverage.empty()) << id;
    }
    EXPECT_EQ(world::playability_label(cat.find("italia_1492")->playability()), "disponibile con avvisi storici");
    EXPECT_EQ(world::historical_label(cat.find("italia_1492")->historical()), "bozza");
}

TEST(Catalog46, P46_35_SearchAndSortTogether) {
    const auto cat = world::ScenarioCatalog::scan(kRepo);
    world::CatalogQuery q;
    q.text = "italia";
    q.sort = CatalogSort::Name;
    EXPECT_EQ(ids(cat.query(q)), "demo_1444,italia_1492");
    q.filter = CatalogFilter::Historical;
    EXPECT_EQ(ids(cat.query(q)), "italia_1492");
    q.text = "";
    q.filter = CatalogFilter::All;
    q.sort = CatalogSort::Date;
    EXPECT_EQ(ids(cat.query(q)), "demo_1444,world_1444,italia_1492");
}

TEST(Catalog46, P46_36_UnavailableScenarioIsExplained) {
    NEED_WORLD();
    Root r("explain");
    r.add("fixture_bad", "Fixture con uno Stato inesistente", "1500-01-01", kHistoricalFields);
    json c = fixture_campaign("fixture_bad", "1500-01-01");
    c["provinces"]["milano"]["owner"] = "ZZZ";
    write_all(r.dir / "data/campaigns/fixture_bad/campaign.json", c.dump());
    auto cat = world::ScenarioCatalog::scan(r.dir);
    world::validate_entry(*cat.find("fixture_bad"), r.dir, *w.map, &w.units);
    EXPECT_EQ(cat.find("fixture_bad")->technical, TechnicalStatus::NotLoadable);
    EXPECT_EQ(cat.find("fixture_bad")->playability(), Playability::Unavailable);
    std::string why;
    EXPECT_FALSE(world::select_scenario(*cat.find("fixture_bad"), why));
    EXPECT_NE(why.find("ZZZ"), std::string::npos) << "the reason names the problem: " << why;
}

TEST(Catalog46, P46_37_ContextForTheNextStep) {
    NEED_WORLD();
    Root r("context");
    r.add("fixture_ctx", "Fixture per il contesto", "1500-01-01", kHistoricalFields);
    auto cat = world::ScenarioCatalog::scan(r.dir);
    world::validate_entry(*cat.find("fixture_ctx"), r.dir, *w.map, &w.units);
    std::string why;
    const auto sel = world::select_scenario(*cat.find("fixture_ctx"), why);
    ASSERT_TRUE(sel) << why;
    // The next step loads by id and finds the same data...
    world::ScenarioReport report;
    auto sc = world::load_scenario(r.dir, sel->id, report);
    ASSERT_TRUE(sc);
    EXPECT_EQ(sc->content_sha256, sel->content_sha256);
    EXPECT_EQ(sc->manifest.data_version, sel->data_version);
    auto s = start(w, *sc);
    ASSERT_TRUE(s);
    EXPECT_EQ(sim::format_iso(s->state().date()), sel->start_date);
    EXPECT_TRUE(s->state().player.empty()) << "no nation is chosen in this phase";
    // ...or sees that they changed since the choice (the game then refuses to start them: load_campaign_data).
    json c = fixture_campaign("fixture_ctx", "1500-01-01");
    c["provinces"]["padova"]["owner"] = "BBB";
    write_all(r.dir / "data/campaigns/fixture_ctx/campaign.json", c.dump());
    world::ScenarioReport again;
    auto changed = world::load_scenario(r.dir, sel->id, again);
    ASSERT_TRUE(changed);
    EXPECT_NE(changed->content_sha256, sel->content_sha256);
}

// --- benchmark ----------------------------------------------------------------------------------------------------

TEST(Catalog46, Benchmark) {
    const char* out_file = std::getenv("AETERNUM_P46_BENCH");
    if (!out_file) GTEST_SKIP() << "AETERNUM_P46_BENCH not set";
    NEED_WORLD();
    using clock = std::chrono::steady_clock;
    const auto ms = [](clock::time_point a, clock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
    const auto stats = [](std::vector<double> v) {
        std::vector<double> sorted = v;
        std::sort(sorted.begin(), sorted.end());
        return json{{"median", sorted[sorted.size() / 2]}, {"min", sorted.front()}, {"max", sorted.back()}, {"runs", v}};
    };
    json result = json::object();
    std::vector<double> scan;
    for (int run = 0; run < 5; ++run) {
        const auto t0 = clock::now();
        const auto cat = world::ScenarioCatalog::scan(kRepo);
        const auto t1 = clock::now();
        (void)cat.query({});
        scan.push_back(ms(t0, t1));
    }
    result["catalog_scan_ms"] = stats(scan);
    for (const char* id : {"world_1444", "demo_1444", "italia_1492"}) {
        std::map<std::string, std::vector<double>> t;
        std::vector<double> mem;
        for (int run = 0; run < 5; ++run) {
            auto cat = world::ScenarioCatalog::scan(kRepo);
            const auto t0 = clock::now();
            world::validate_entry(*cat.find(id), kRepo, *w.map, &w.units);  // what opening the card does
            const auto t1 = clock::now();
            world::ScenarioReport r;
            (void)world::parse_scenario_manifest(read_all(kRepo / "data/campaigns" / id / "scenario.json"), id, r);
            const auto t2 = clock::now();
            world::ScenarioReport report;
            auto sc = world::load_scenario(kRepo, id, report);
            const auto t3 = clock::now();
            ASSERT_TRUE(sc);
            world::validate_scenario(*sc, *w.map, report, &w.units);
            const auto t4 = clock::now();
            const double before = working_set_mb();
            sim::Setup setup = setup_for();
            setup.scenario = id;
            auto s = std::make_unique<sim::Simulation>(world::Campaign(sc->world), setup);
            const auto t5 = clock::now();
            std::string error;
            auto whole = sim::start_scenario(*sc, setup_for(), w.rules, &*w.map, w.graph, error);
            const auto t6 = clock::now();
            ASSERT_TRUE(whole) << error;
            mem.push_back(working_set_mb() - before);
            t["open_card_ms"].push_back(ms(t0, t1));
            t["manifest_ms"].push_back(ms(t1, t2));
            t["load_modules_ms"].push_back(ms(t2, t3));
            t["validate_ms"].push_back(ms(t3, t4));
            t["build_state_ms"].push_back(ms(t4, t5));
            t["start_scenario_total_ms"].push_back(ms(t5, t6));
        }
        json entry = json::object();
        for (auto& [k, v] : t) entry[k] = stats(v);
        entry["working_set_added_mb"] = stats(mem);
        result[id] = entry;
    }
    write_all(out_file, result.dump(2));
    std::cout << result.dump(2) << "\n";
}
