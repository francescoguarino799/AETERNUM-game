// Phase 4.5 (docs/reports/PHASE_4_5_SCENARIO_ARCHITECTURE_REPORT.md): the architecture of the historical scenarios.
// world/scenario.hpp reads and checks a scenario (manifest data/campaigns/<id>/scenario.json and its modules);
// sim::start_scenario builds a new campaign from it as a candidate. Tests 1-38 of the brief, by name (P45_NN_...).
// The real scenarios (world_1444, demo_1444) are used for every historical result; the synthetic scenarios below are
// TEST FIXTURES (id "fixture_*", written in temporary folders), for the structure only: their data are not history.
// The benchmark (AETERNUM_P45_BENCH=<file.json>) is at the end.

#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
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
using world::ScenarioSeverity;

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

sim::Setup setup_for(std::uint64_t seed = 1444) {
    sim::Setup s;
    s.seed = seed;
    return s;
}

// The sequence the game ran before phase 4.5 (Application::load_campaign_data, aeternum_sim run): the baseline.
std::unique_ptr<sim::Simulation> legacy_start(World& w, const std::string& id, std::uint64_t seed = 1444) {
    geo::IssueLog log;
    auto c = world::load_campaign(kRepo / "data/campaigns" / id / "campaign.json", log);
    EXPECT_TRUE(c.has_value());
    sim::Setup setup = setup_for(seed);
    setup.scenario = id;
    auto s = std::make_unique<sim::Simulation>(std::move(*c), setup);
    sim::install_core_rules(*s);
    (void)sim::schedule_documented_events(*s);
    (void)sim::install_engine_systems(*s, w.rules, &*w.map, w.graph);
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

// --- test fixtures: a synthetic scenario in a temporary repository root ---------------------------------------
// Three states on real provinces of the map, so the references can be checked against it. Not history: structure.
struct Fixture {
    fs::path root;
    json manifest, campaign;
    std::optional<json> military, economy;
    std::string id = "fixture_ok";
    void write() const {
        write_all(root / "data/campaigns" / id / "scenario.json", manifest.dump(1, '\t'));
        write_all(root / "data/campaigns" / id / "campaign.json", campaign.dump(1, '\t'));
        if (military) write_all(root / "data/campaigns" / id / "military.json", military->dump());
        if (economy) write_all(root / "data/campaigns" / id / "economy.json", economy->dump());
        write_all(root / "data/geo/world.aegeo", "fixture: only its presence is checked by the loader");
    }
};
Fixture fixture(const std::string& name) {
    Fixture f;
    f.root = test::temp_dir("scenario4_5_" + name);
    std::error_code ec;
    fs::remove_all(f.root, ec);
    const std::string file = "data/campaigns/" + f.id + "/campaign.json";
    f.manifest = {{"schema", 1},
                  {"id", f.id},
                  {"name", "Fixture di test (non storica)"},
                  {"start_date", "1444-01-01"},
                  {"data_version", 1},
                  {"status", "draft"},
                  {"geography", "data/geo/world.aegeo"},
                  {"modules",
                   {{"politics", {{"file", file}, {"section", "nations"}}},
                    {"territory", {{"file", file}, {"section", "provinces"}}},
                    {"diplomacy", {{"file", file}, {"section", "relations"}}}}}};
    const auto nation = [](const char* tag, const char* name, const char* capital) {
        return json{{"tag", tag}, {"name", name}, {"color", "#806040"}, {"government", "fixture"}, {"capital", capital}};
    };
    f.campaign = {{"id", f.id},
                  {"name", "Fixture"},
                  {"status", "demo"},
                  {"start_date", "1444-01-01"},
                  {"nations", {nation("AAA", "Alfa", "venezia"), nation("BBB", "Beta", "milano"), nation("CCC", "Gamma", "torino")}},
                  {"provinces",
                   {{"venezia", {{"owner", "AAA"}}}, {"padova", {{"owner", "AAA"}}}, {"milano", {{"owner", "BBB"}}}, {"torino", {{"owner", "CCC"}}}}},
                  {"relations", json::array({{{"type", "alliance"}, {"a", "AAA"}, {"b", "BBB"}}})}};
    return f;
}

struct Checked {
    std::optional<world::Scenario> scenario;
    world::ScenarioReport report;
};
Checked check(const Fixture& f, World* w) {
    f.write();
    Checked out;
    out.scenario = world::load_scenario(f.root, f.id, out.report);
    if (out.scenario && w) world::validate_scenario(*out.scenario, *w->map, out.report, &w->units);
    return out;
}

std::string all_findings(const world::ScenarioReport& r) {
    std::string s;
    for (const auto& f : r.findings) s += f.code + ": " + f.message + "\n";
    return s;
}

// What a starting world is made of, in numbers (the baseline of phase 4.5 §12.2).
std::map<std::string, std::string> indicators(const sim::GameState& s) {
    std::map<std::string, std::string> out;
    out["date"] = sim::format_iso(s.date());
    out["nations"] = std::to_string(s.campaign.nations.size());
    out["provinces"] = std::to_string(s.campaign.provinces.size());
    std::string owners, capitals, rulers, armies, treasuries, relations;
    for (const auto& [id, p] : s.campaign.provinces) owners += id + "=" + p.owner + "/" + p.controller + ";";
    for (const auto& n : s.campaign.nations) capitals += n.tag + "=" + n.capital + "/" + n.government + ";";
    for (const auto& [tag, c] : s.courts) rulers += tag + "=" + (c.ruler && s.characters.contains(c.ruler) ? s.characters.at(c.ruler).name : std::string("-")) + ";";
    std::size_t regiments = 0;
    for (const auto& [id, a] : s.armies) {
        armies += std::to_string(id) + ":" + a.owner + "@" + a.province + "x" + std::to_string(a.regiments.size()) + ";";
        regiments += a.regiments.size();
    }
    for (const auto& [tag, c] : s.countries) treasuries += tag + "=" + std::to_string(c.treasury) + ";";
    for (const auto& r : s.campaign.relations) relations += r.type + ":" + r.a + "-" + r.b + ";";
    out["owners"] = provinces::sha256_hex(owners);
    out["capitals_governments"] = provinces::sha256_hex(capitals);
    out["rulers"] = provinces::sha256_hex(rulers);
    out["armies"] = std::to_string(s.armies.size()) + " armies, " + std::to_string(regiments) + " regiments, " + provinces::sha256_hex(armies).substr(0, 16);
    out["treasuries"] = provinces::sha256_hex(treasuries);
    out["relations"] = std::to_string(s.campaign.relations.size()) + " " + provinces::sha256_hex(relations).substr(0, 16);
    out["countries"] = std::to_string(s.countries.size());
    out["courts"] = std::to_string(s.courts.size());
    out["characters"] = std::to_string(s.characters.size());
    out["dynasties"] = std::to_string(s.dynasties.size());
    out["schedule"] = std::to_string(s.schedule.size());
    return out;
}

}  // namespace

// --- manifest ---------------------------------------------------------------------------------------------------

TEST(Scenario45, P45_01_ValidManifest) {
    world::ScenarioReport report;
    const auto m = world::parse_scenario_manifest(read_all(kRepo / "data/campaigns/world_1444/scenario.json"), "world_1444", report);
    ASSERT_TRUE(m.has_value());
    EXPECT_FALSE(report.blocked()) << all_findings(report);
    EXPECT_EQ(m->schema, world::kScenarioSchema);
    EXPECT_EQ(m->id, "world_1444");
    EXPECT_EQ(m->start_date, "1444-01-01");
    EXPECT_EQ(m->data_version, 1);
    EXPECT_TRUE(m->enabled);
    ASSERT_NE(m->module("politics"), nullptr);
    EXPECT_EQ(m->module("military")->source, "rules");
    EXPECT_FALSE(m->limitations.empty());
}

TEST(Scenario45, P45_02_DuplicateId) {
    Fixture f = fixture("dup");
    f.write();
    Fixture g = f;
    g.id = "fixture_copy";
    g.write();  // a second directory whose manifest still says "fixture_ok"
    world::ScenarioReport report;
    const auto entries = world::scan_scenarios(f.root, report);
    EXPECT_EQ(entries.size(), 2u);
    EXPECT_EQ(report.count("scenario.duplicate_id"), 1u) << all_findings(report);
    EXPECT_EQ(report.count("scenario.id_mismatch"), 1u);  // the copy does not carry its directory's name
    // The real catalog has no duplicate and no mismatch.
    world::ScenarioReport repo;
    const auto real_entries = world::scan_scenarios(kRepo, repo);
    EXPECT_EQ(repo.count(ScenarioSeverity::Error), 0u) << all_findings(repo);
    EXPECT_EQ(real_entries.size(), 3u);  // world_1444, demo_1444 and, since phase 4.6, italia_1492
}

TEST(Scenario45, P45_03_MissingId) {
    Fixture f = fixture("noid");
    f.manifest.erase("id");
    const Checked c = check(f, nullptr);
    EXPECT_EQ(c.report.count("scenario.id_missing"), 1u) << all_findings(c.report);
    EXPECT_TRUE(c.report.blocked());
    world::ScenarioReport bad;
    (void)world::parse_scenario_manifest(R"({"schema":1,"id":"Mondo 1444","name":"x","start_date":"1444-01-01","data_version":1,"status":"draft","geography":"g","modules":{}})", "x", bad);
    EXPECT_EQ(bad.count("scenario.id_invalid"), 1u);
}

TEST(Scenario45, P45_04_InvalidDate) {
    for (const char* date : {"1444-02-30", "1444-13-01", "1444-1-1", "domani", "1443-02-29"}) {
        Fixture f = fixture("date");
        f.manifest["start_date"] = date;
        const Checked c = check(f, nullptr);
        EXPECT_EQ(c.report.count("scenario.date_invalid"), 1u) << date;
        EXPECT_TRUE(c.report.blocked()) << date;
    }
    Fixture leap = fixture("leap");  // 1444 is a leap year: 29 February exists
    leap.manifest["start_date"] = "1444-02-29";
    leap.campaign["start_date"] = "1444-02-29";
    EXPECT_EQ(check(leap, nullptr).report.count("scenario.date_invalid"), 0u);
    Fixture differ = fixture("datediff");  // manifest and data must agree
    differ.campaign["start_date"] = "1453-05-29";
    EXPECT_EQ(check(differ, nullptr).report.count("scenario.date_mismatch"), 1u);
}

TEST(Scenario45, P45_05_UnsupportedSchema) {
    Fixture f = fixture("schema");
    f.manifest["schema"] = 2;
    const Checked c = check(f, nullptr);
    EXPECT_FALSE(c.scenario.has_value());  // never read with the rules of another schema
    EXPECT_EQ(c.report.count("scenario.schema_unsupported"), 1u);
    f.manifest.erase("schema");
    const Checked d = check(f, nullptr);
    EXPECT_FALSE(d.scenario.has_value());
    EXPECT_EQ(d.report.count("scenario.schema_missing"), 1u);
}

TEST(Scenario45, P45_06_RequiredModuleMissing) {
    Fixture f = fixture("module");
    f.manifest["modules"].erase("territory");
    const Checked c = check(f, nullptr);
    EXPECT_FALSE(c.scenario.has_value());
    EXPECT_EQ(c.report.count("scenario.module_missing"), 1u);
    Fixture g = fixture("module_file");
    g.manifest["modules"]["provenance"] = {{"file", "data/provenance/assente.json"}};
    const Checked d = check(g, nullptr);
    EXPECT_EQ(d.report.count("scenario.module_unreadable"), 1u);
    Fixture h = fixture("module_path");
    h.manifest["modules"]["provenance"] = {{"file", "../../fuori.json"}};
    EXPECT_EQ(check(h, nullptr).report.count("scenario.module_path"), 1u);
}

// --- data ---------------------------------------------------------------------------------------------------------

TEST(Scenario45, P45_07_ValidState) {
    NEED_WORLD();
    const Checked c = check(fixture("valid"), &w);
    ASSERT_TRUE(c.scenario.has_value());
    EXPECT_FALSE(c.report.blocked()) << all_findings(c.report);
    // The one warning: a fixture has no provenance, so none of its data says what it is.
    EXPECT_EQ(c.report.count(ScenarioSeverity::Warning), 1u) << all_findings(c.report);
    EXPECT_EQ(c.report.count("scenario.provenance_missing"), 1u);
    EXPECT_EQ(c.scenario->world.nations.size(), 3u);
    auto s = start(w, *c.scenario);
    ASSERT_TRUE(s);
    EXPECT_EQ(s->state().campaign.state("venezia")->owner, "AAA");
}

TEST(Scenario45, P45_08_UnidentifiedState) {
    NEED_WORLD();
    Fixture f = fixture("notag");
    f.campaign["nations"][0].erase("tag");
    const Checked c = check(f, &w);
    EXPECT_TRUE(c.report.blocked());
    EXPECT_GE(c.report.count("campaign.nation"), 1u) << all_findings(c.report);
    Fixture g = fixture("badtag");
    g.campaign["nations"][0]["tag"] = "aa1";
    g.campaign["provinces"]["venezia"]["owner"] = "aa1";
    g.campaign["provinces"]["padova"]["owner"] = "aa1";
    g.campaign["relations"] = json::array();
    EXPECT_EQ(check(g, &w).report.count("campaign.bad_tag"), 1u);
    Fixture h = fixture("duptag");
    h.campaign["nations"][2]["tag"] = "AAA";
    EXPECT_EQ(check(h, &w).report.count("campaign.duplicate_tag"), 1u);
}

TEST(Scenario45, P45_09_ProvinceNotOnTheMap) {
    NEED_WORLD();
    Fixture f = fixture("province");
    f.campaign["provinces"]["atlantide"] = {{"owner", "AAA"}};
    const Checked c = check(f, &w);
    EXPECT_TRUE(c.report.blocked());
    EXPECT_EQ(c.report.count("campaign.unknown_province"), 1u);
}

TEST(Scenario45, P45_10_InvalidOwner) {
    NEED_WORLD();
    Fixture f = fixture("owner");
    f.campaign["provinces"]["padova"]["owner"] = "ZZZ";
    f.campaign["provinces"]["milano"]["controller"] = "YYY";
    const Checked c = check(f, &w);
    EXPECT_TRUE(c.report.blocked());
    EXPECT_EQ(c.report.count("campaign.unknown_owner"), 1u);
    EXPECT_EQ(c.report.count("campaign.unknown_nation"), 1u);  // the controller
}

TEST(Scenario45, P45_11_IncoherentCapital) {
    NEED_WORLD();
    Fixture f = fixture("capital");
    f.campaign["nations"][0]["capital"] = "atlantide";
    const Checked c = check(f, &w);
    EXPECT_EQ(c.report.count("campaign.unknown_capital"), 1u);
    EXPECT_TRUE(c.report.blocked());
    Fixture g = fixture("capital_other");  // a capital held by another state: said, not refused (as in world_1444)
    g.campaign["nations"][2]["capital"] = "milano";
    const Checked d = check(g, &w);
    EXPECT_EQ(d.report.count("scenario.capital_not_owned"), 1u);
    EXPECT_FALSE(d.report.blocked());
}

TEST(Scenario45, P45_12_DynastyNotAvailable) {
    NEED_WORLD();
    // The fixture documents no ruler: the scenario stays valid, the game generates one and says so (AETERNUM data).
    const Checked c = check(fixture("dynasty"), &w);
    ASSERT_TRUE(c.scenario.has_value());
    EXPECT_FALSE(c.report.blocked());
    EXPECT_EQ(c.report.count("scenario.ruler_generated"), 1u);
    auto s = start(w, *c.scenario);
    ASSERT_TRUE(s);
    const sim::Court& court = s->state().courts.at("AAA");
    ASSERT_NE(court.ruler, 0u);
    EXPECT_TRUE(s->state().dynasties.at(s->state().characters.at(court.ruler).dynasty).generated);
    // A documented ruler dead before the start is a contradiction, not a gap.
    Fixture f = fixture("dead");
    f.campaign["nations"][0]["head"] = {{"name", "Sovrano di prova"}, {"death", "1440-05-01"}};
    EXPECT_EQ(check(f, &w).report.count("scenario.ruler_dead"), 1u);
    Fixture g = fixture("same_year");  // known to the year only: 1444 is not before 1 January 1444
    g.campaign["nations"][0]["head"] = {{"name", "Sovrano di prova"}, {"death", "1444"}};
    EXPECT_EQ(check(g, &w).report.count("scenario.ruler_dead"), 0u);
}

TEST(Scenario45, P45_13_TreatyWithMissingCounterpart) {
    NEED_WORLD();
    Fixture f = fixture("treaty");
    f.campaign["relations"].push_back({{"type", "alliance"}, {"a", "AAA"}, {"b", "ZZZ"}});
    f.campaign["relations"].push_back({{"type", "alliance"}, {"a", "BBB"}, {"b", "AAA"}});  // the first one again, the other way round
    f.campaign["relations"].push_back({{"type", "vassal"}, {"a", "CCC"}, {"b", "CCC"}});
    const Checked c = check(f, &w);
    EXPECT_TRUE(c.report.blocked());
    EXPECT_EQ(c.report.count("campaign.unknown_nation"), 1u);
    EXPECT_EQ(c.report.count("scenario.relation_duplicate"), 1u);
    EXPECT_EQ(c.report.count("scenario.relation_self"), 1u);
}

TEST(Scenario45, P45_14_ArmyWithInvalidPosition) {
    NEED_WORLD();
    Fixture f = fixture("army");
    f.manifest["modules"]["military"] = {{"file", "data/campaigns/fixture_ok/military.json"}};
    f.military = json{{"armies",
                       {{{"owner", "AAA"}, {"province", "atlantide"}, {"regiments", {{"infantry", 2}}}},
                        {{"owner", "AAA"}, {"province", "venezia"}, {"regiments", {{"elefanti", 1}}}},
                        {{"owner", "AAA"}, {"province", "venezia"}, {"regiments", {{"infantry", 0}}}}}}};
    const Checked c = check(f, &w);
    EXPECT_TRUE(c.report.blocked());
    EXPECT_EQ(c.report.count("scenario.army_position"), 1u) << all_findings(c.report);
    EXPECT_EQ(c.report.count("scenario.army_unit"), 1u);
    EXPECT_EQ(c.report.count("scenario.army_structure"), 1u);
    // A valid army replaces the armies of the rules, where the data put it.
    Fixture g = fixture("army_ok");
    g.manifest["modules"]["military"] = {{"file", "data/campaigns/fixture_ok/military.json"}};
    g.military = json{{"armies", {{{"owner", "AAA"}, {"province", "padova"}, {"regiments", {{"infantry", 2}}}}}}};
    const Checked d = check(g, &w);
    ASSERT_FALSE(d.report.blocked()) << all_findings(d.report);
    auto s = start(w, *d.scenario);
    ASSERT_TRUE(s);
    ASSERT_EQ(s->state().armies.size(), 1u);
    EXPECT_EQ(s->state().armies.begin()->second.province, "padova");
    EXPECT_EQ(s->state().armies.begin()->second.regiments.size(), 2u);
}

TEST(Scenario45, P45_15_WarWithMissingParticipants) {
    NEED_WORLD();
    Fixture f = fixture("war");
    f.campaign["relations"].push_back({{"type", "war"}, {"a", "AAA"}});  // no 'b'
    const Checked c = check(f, &w);
    EXPECT_TRUE(c.report.blocked());
    EXPECT_EQ(c.report.count("campaign.relation"), 1u);
    Fixture g = fixture("war_empty");
    g.campaign["relations"].push_back({{"type", "war"}, {"a", "AAA"}, {"b", ""}});
    EXPECT_EQ(check(g, &w).report.count("campaign.unknown_nation"), 1u);
}

TEST(Scenario45, P45_16_TreasuryNotNumericOrOutOfRange) {
    NEED_WORLD();
    Fixture f = fixture("treasury");
    f.manifest["modules"]["economy"] = {{"file", "data/campaigns/fixture_ok/economy.json"}};
    f.economy = json{{"treasuries", {{"AAA", "molto"}, {"BBB", -5}, {"CCC", 1.5}, {"DDD", 10}}}};
    const Checked c = check(f, &w);
    EXPECT_TRUE(c.report.blocked());
    EXPECT_EQ(c.report.count("scenario.treasury_type"), 2u) << all_findings(c.report);
    EXPECT_EQ(c.report.count("scenario.treasury_range"), 1u);
    EXPECT_EQ(c.report.count("scenario.treasury_unknown_state"), 1u);
    Fixture g = fixture("treasury_big");
    g.manifest["modules"]["economy"] = {{"file", "data/campaigns/fixture_ok/economy.json"}};
    g.economy = json{{"treasuries", {{"AAA", 10'000'000'000'000LL}}}};
    EXPECT_EQ(check(g, &w).report.count("scenario.treasury_range"), 1u);
    // A valid treasury is the state's on the first day.
    Fixture h = fixture("treasury_ok");
    h.manifest["modules"]["economy"] = {{"file", "data/campaigns/fixture_ok/economy.json"}};
    h.economy = json{{"treasuries", {{"BBB", 123456}}}};
    const Checked d = check(h, &w);
    ASSERT_FALSE(d.report.blocked()) << all_findings(d.report);
    auto s = start(w, *d.scenario);
    ASSERT_TRUE(s);
    EXPECT_EQ(s->state().countries.at("BBB").treasury, 123456);
}

// --- validation -----------------------------------------------------------------------------------------------------

TEST(Scenario45, P45_17_BlockingErrors) {
    NEED_WORLD();
    Fixture f = fixture("blocking");
    f.campaign["provinces"]["padova"]["owner"] = "ZZZ";
    const Checked c = check(f, &w);
    ASSERT_TRUE(c.report.blocked());
    ASSERT_NE(c.report.first_error(), nullptr);
    EXPECT_EQ(c.report.first_error()->code, "campaign.unknown_owner");
}

TEST(Scenario45, P45_18_WarningsDoNotBlock) {
    NEED_WORLD();
    world::ScenarioReport report;
    const world::Scenario sc = real("world_1444", &report);
    world::validate_scenario(sc, *w.map, report, &w.units);
    EXPECT_FALSE(report.blocked()) << all_findings(report);
    EXPECT_EQ(report.count("scenario.capital_not_owned"), 4u);  // SIG, PAL, NAS, BAH: capitals in a province held by another state
    EXPECT_EQ(report.count(ScenarioSeverity::Warning), 4u) << all_findings(report);
    EXPECT_TRUE(start(w, sc));
}

TEST(Scenario45, P45_19_Information) {
    NEED_WORLD();
    world::ScenarioReport report;
    const world::Scenario sc = real("world_1444", &report);
    world::validate_scenario(sc, *w.map, report, &w.units);
    for (const char* code : {"scenario.module_rules", "scenario.nation_without_land", "scenario.ruler_not_identified", "scenario.control_without_war",
                             "scenario.uncertain_attribution", "scenario.provenance", "scenario.status", "scenario.limitation"})
        EXPECT_GE(report.count(code), 1u) << code;
    for (const auto& f : report.findings)
        if (f.code == "scenario.provenance" || f.code == "scenario.ruler_not_identified" || f.code == "scenario.limitation") EXPECT_EQ(f.severity, ScenarioSeverity::Info);
}

TEST(Scenario45, P45_20_ManyErrorsInOneScenario) {
    NEED_WORLD();
    Fixture f = fixture("many");
    f.campaign["provinces"]["atlantide"] = {{"owner", "AAA"}};
    f.campaign["provinces"]["padova"]["owner"] = "ZZZ";
    f.campaign["nations"][1]["capital"] = "lemuria";
    f.campaign["relations"].push_back({{"type", "war"}, {"a", "AAA"}, {"b", "QQQ"}});
    const Checked c = check(f, &w);
    for (const char* code : {"campaign.unknown_province", "campaign.unknown_owner", "campaign.unknown_capital", "campaign.unknown_nation"})
        EXPECT_EQ(c.report.count(code), 1u) << code << "\n" << all_findings(c.report);
    EXPECT_GE(c.report.count(ScenarioSeverity::Error), 4u);  // every error, not the first only
}

TEST(Scenario45, P45_21_ValidationIsDeterministic) {
    NEED_WORLD();
    const auto run = [&] {
        world::ScenarioReport r;
        const world::Scenario sc = real("world_1444", &r);
        world::validate_scenario(sc, *w.map, r, &w.units);
        std::string out;
        for (const auto& f : r.findings) out += std::to_string(static_cast<int>(f.severity)) + f.code + f.message + "\n";
        return out;
    };
    const std::string a = run();
    EXPECT_FALSE(a.empty());
    EXPECT_EQ(a, run());
}

TEST(Scenario45, P45_22_NoSilentCorrection) {
    NEED_WORLD();
    Fixture f = fixture("nocorrect");
    f.campaign["provinces"]["padova"]["owner"] = "ZZZ";
    f.campaign["nations"][0]["capital"] = "atlantide";
    f.write();
    const std::string before = read_all(f.root / "data/campaigns/fixture_ok/campaign.json");
    world::ScenarioReport report;
    auto sc = world::load_scenario(f.root, f.id, report);
    ASSERT_TRUE(sc.has_value());
    world::validate_scenario(*sc, *w.map, report, &w.units);
    EXPECT_TRUE(report.blocked());
    EXPECT_EQ(sc->world.state("padova")->owner, "ZZZ");    // left as the data say
    EXPECT_EQ(sc->world.nation("AAA")->capital, "atlantide");
    EXPECT_EQ(read_all(f.root / "data/campaigns/fixture_ok/campaign.json"), before);
}

// --- loader ---------------------------------------------------------------------------------------------------------

TEST(Scenario45, P45_23_LoadScenario) {
    world::ScenarioReport report;
    const world::Scenario sc = real("world_1444", &report);
    EXPECT_FALSE(report.blocked()) << all_findings(report);
    EXPECT_EQ(sc.manifest.id, "world_1444");
    EXPECT_EQ(sc.world.id, "world_1444");
    EXPECT_EQ(sc.world.nations.size(), 300u);
    EXPECT_EQ(sc.world.provinces.size(), 2934u);
    EXPECT_EQ(sc.world.relations.size(), 101u);
    EXPECT_TRUE(sc.provenance.present);
    EXPECT_EQ(sc.provenance.claims[static_cast<std::size_t>(world::DataOrigin::Documented)], 470u);
    EXPECT_EQ(sc.provenance.claims[static_cast<std::size_t>(world::DataOrigin::Reconstruction)], 4930u);
    EXPECT_EQ(sc.provenance.reviewed, 0u);
    EXPECT_EQ(sc.provenance.of("nation:SAV", "name"), world::DataOrigin::Documented);
    EXPECT_EQ(sc.provenance.of("nation:SAV", "capital"), world::DataOrigin::Reconstruction);
    EXPECT_EQ(sc.provenance.of("nation:SAV", "color"), world::DataOrigin::Original);  // the file's default: a design choice
    EXPECT_EQ(sc.campaign_sha256, provinces::sha256_hex(read_all(kRepo / "data/campaigns/world_1444/campaign.json")));
    EXPECT_EQ(sc.content_sha256.size(), 64u);
    EXPECT_TRUE(sc.armies.empty());
    EXPECT_TRUE(sc.treasuries.empty());
    // The demonstration scenario says it is not history.
    const world::Scenario demo = real("demo_1444");
    EXPECT_EQ(demo.provenance.of("nation:VEN", "color"), world::DataOrigin::Original);
    EXPECT_EQ(demo.provenance.claims[static_cast<std::size_t>(world::DataOrigin::Documented)], 0u);
}

TEST(Scenario45, P45_24_CandidateState) {
    NEED_WORLD();
    const world::Scenario sc = real("world_1444");
    const std::size_t nations = sc.world.nations.size();
    std::string error;
    sim::ScenarioStart report;
    auto s = sim::start_scenario(sc, setup_for(), w.rules, &*w.map, w.graph, error, &report);
    ASSERT_TRUE(s.has_value()) << error;
    EXPECT_EQ(s->state().scenario, "world_1444");
    EXPECT_EQ(sim::format_iso(s->state().date()), "1444-01-01");
    EXPECT_EQ(s->state().months_run, 0u);
    EXPECT_GT(report.events.scheduled, 0);
    EXPECT_GT(report.installed.regiments_raised, 0);
    EXPECT_EQ(sc.world.nations.size(), nations);           // the scenario is not the campaign: unchanged
    s->state().campaign.provinces["venezia"].owner = "MIL";  // and the campaign is not the scenario
    EXPECT_EQ(sc.world.state("venezia")->owner, "VEN");
}

TEST(Scenario45, P45_25_FailureLeavesTheActiveGame) {
    NEED_WORLD();
    auto active = start(w, real("demo_1444"));
    ASSERT_TRUE(active);
    active->run(20);
    const std::uint64_t before = active->checksum();
    world::Scenario broken = real("world_1444");
    broken.armies.push_back({"VEN", "venezia", {{"elefanti", 1}}});  // passes no validation: the builder refuses it too
    std::string error;
    EXPECT_FALSE(sim::start_scenario(broken, setup_for(), w.rules, &*w.map, w.graph, error).has_value());
    EXPECT_NE(error.find("elefanti"), std::string::npos);
    world::Scenario bad_date = real("demo_1444");
    bad_date.manifest.start_date = "1444-02-30";
    EXPECT_FALSE(sim::start_scenario(bad_date, setup_for(), w.rules, &*w.map, w.graph, error).has_value());
    EXPECT_EQ(active->checksum(), before);
    EXPECT_EQ(active->state().today, active->state().start_day + 20);
}

TEST(Scenario45, P45_26_DerivedDataRebuilt) {
    NEED_WORLD();
    auto s = start(w, real("world_1444"));
    ASSERT_TRUE(s);
    const sim::GameState& g = s->state();
    ASSERT_TRUE(g.place_names);
    EXPECT_EQ(g.place_names->at("venezia"), w.map->province("venezia")->name);
    EXPECT_EQ(g.geography, &*w.map);
    EXPECT_EQ(g.countries.size(), g.campaign.nations.size());
    EXPECT_EQ(g.courts.size(), g.campaign.nations.size());
    EXPECT_FALSE(g.armies.empty());
    EXPECT_TRUE(g.starting_armies_raised);
    EXPECT_TRUE(sim::check_invariants(g, 5).empty());
}

TEST(Scenario45, P45_27_RepeatableLoad) {
    NEED_WORLD();
    const world::Scenario sc = real("world_1444");
    auto a = start(w, sc), b = start(w, sc);
    ASSERT_TRUE(a && b);
    EXPECT_EQ(a->checksum(), b->checksum());
    EXPECT_EQ(indicators(a->state()), indicators(b->state()));
    a->run(31);
    b->run(31);
    EXPECT_EQ(a->checksum(), b->checksum());
    auto c = start(w, real("world_1444"));  // read again from disk
    ASSERT_TRUE(c);
    c->run(31);
    EXPECT_EQ(c->checksum(), a->checksum());
}

TEST(Scenario45, P45_28_OriginalFilesUntouched) {
    NEED_WORLD();
    const std::vector<fs::path> files{kRepo / "data/campaigns/world_1444/scenario.json", kRepo / "data/campaigns/world_1444/campaign.json",
                                      kRepo / "data/provenance/campaigns/world_1444.json"};
    std::vector<std::pair<std::string, fs::file_time_type>> before;
    for (const auto& f : files) before.emplace_back(provinces::sha256_hex(read_all(f)), fs::last_write_time(f));
    {
        auto s = start(w, real("world_1444"));
        ASSERT_TRUE(s);
        s->run(40);  // the campaign changes; its scenario does not
        s->state().campaign.nations.front().name = "cambiato nella partita";
    }
    for (std::size_t i = 0; i < files.size(); ++i) {
        EXPECT_EQ(provinces::sha256_hex(read_all(files[i])), before[i].first) << files[i];
        EXPECT_EQ(fs::last_write_time(files[i]), before[i].second) << files[i];
    }
}

// --- integration with the world that existed before ------------------------------------------------------------

TEST(Scenario45, P45_29_PreviousStartStillWorks) {
    NEED_WORLD();
    for (const char* id : {"world_1444", "demo_1444"}) {
        auto old_way = legacy_start(w, id);
        auto new_way = start(w, real(id));
        ASSERT_TRUE(old_way && new_way) << id;
        EXPECT_EQ(new_way->checksum(), old_way->checksum()) << id;
    }
}

TEST(Scenario45, P45_30_BaselineComparison) {
    NEED_WORLD();
    for (const char* id : {"world_1444", "demo_1444"}) {
        auto old_way = legacy_start(w, id, 2026);
        auto new_way = start(w, real(id), 2026);
        ASSERT_TRUE(old_way && new_way);
        const auto a = indicators(old_way->state()), b = indicators(new_way->state());
        EXPECT_EQ(a, b) << id;
        std::cout << "[baseline " << id << "] checksum " << std::hex << new_way->checksum() << std::dec;
        for (const auto& [k, v] : b) std::cout << " | " << k << " " << v.substr(0, 40);
        std::cout << "\n";
        for (int day = 0; day < 60; ++day) {  // and the days after, one by one
            old_way->run(1);
            new_way->run(1);
            ASSERT_EQ(old_way->checksum(), new_way->checksum()) << id << " day " << day + 1;
        }
    }
}

TEST(Scenario45, P45_31_SystemsInitialised) {
    NEED_WORLD();
    auto old_way = legacy_start(w, "world_1444");
    auto s = start(w, real("world_1444"));
    ASSERT_TRUE(s);
    EXPECT_EQ(s->system_names(), old_way->system_names());
    EXPECT_EQ(s->system_names().size(), sim::canonical_system_names().size());
}

TEST(Scenario45, P45_32_TerritorialCoherence) {
    NEED_WORLD();
    auto s = start(w, real("world_1444"));
    ASSERT_TRUE(s);
    const sim::GameState& g = s->state();
    std::size_t owned = 0;
    for (const auto& [id, p] : g.campaign.provinces) {
        EXPECT_NE(w.map->province(id), nullptr) << id;
        if (p.owner.empty()) continue;
        ++owned;
        EXPECT_NE(g.campaign.nation(p.owner), nullptr) << id;
    }
    EXPECT_EQ(owned, 1717u);
    for (const auto& [id, a] : g.armies) {
        EXPECT_NE(w.map->province(a.province), nullptr);
        EXPECT_EQ(g.campaign.state(a.province)->owner, a.owner);  // raised at home
    }
}

TEST(Scenario45, P45_33_DiplomaticCoherence) {
    NEED_WORLD();
    const world::Scenario sc = real("world_1444");
    auto s = start(w, sc);
    ASSERT_TRUE(s);
    ASSERT_EQ(s->state().campaign.relations.size(), sc.world.relations.size());
    for (std::size_t i = 0; i < sc.world.relations.size(); ++i) {
        const auto& a = sc.world.relations[i];
        const auto& b = s->state().campaign.relations[i];
        EXPECT_EQ(std::tie(a.type, a.a, a.b), std::tie(b.type, b.a, b.b));
        EXPECT_NE(s->state().campaign.nation(b.a), nullptr);
        EXPECT_NE(s->state().campaign.nation(b.b), nullptr);
    }
    EXPECT_TRUE(sim::check_invariants(s->state(), 5).empty());  // the treaties' registry included
}

TEST(Scenario45, P45_34_PoliticalCoherence) {
    NEED_WORLD();
    const world::Scenario sc = real("world_1444");
    auto s = start(w, sc);
    ASSERT_TRUE(s);
    const sim::GameState& g = s->state();
    std::size_t documented = 0, governed = 0;
    for (const world::Nation& n : sc.world.nations) {
        ASSERT_TRUE(g.courts.contains(n.tag)) << n.tag;
        const sim::Court& c = g.courts.at(n.tag);
        if (n.head.empty() && !n.government_kind.empty()) {
            ++governed;  // a council, a vacancy, a contest, no one identified: nobody is invented (docs/rulers.md)
            EXPECT_EQ(c.ruler, 0u) << n.tag;
            EXPECT_EQ(c.title, n.government_office) << n.tag;
            continue;
        }
        ASSERT_NE(c.ruler, 0u) << n.tag;
        const sim::Character& r = g.characters.at(c.ruler);
        const sim::Dynasty& d = g.dynasties.at(r.dynasty);
        if (n.head.empty()) {
            EXPECT_TRUE(d.generated) << n.tag;  // an AETERNUM character, said so
        } else {
            ++documented;
            EXPECT_FALSE(d.generated) << n.tag;
            EXPECT_EQ(r.person, n.head.wikidata) << n.tag;
        }
    }
    EXPECT_EQ(documented, 170u);
    EXPECT_EQ(governed, 130u);
}

TEST(Scenario45, P45_35_SaveContinuityAfterStart) {
    NEED_WORLD();
    auto s = start(w, real("world_1444"));
    ASSERT_TRUE(s);
    s->run(5);
    const fs::path dir = test::temp_dir("scenario4_5_save");
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    std::string error;
    ASSERT_TRUE(sim::write_save(*s, {}, dir / "start.json", error)) << error;
    const std::string text = read_all(dir / "start.json");
    EXPECT_EQ(json::parse(text)["meta"]["format"].get<int>(), sim::kSaveFormat);
    std::vector<std::string> warnings;
    sim::SaveMeta meta;
    auto loaded = sim::load_save(dir / "start.json", kRepo, error, warnings, &meta);
    ASSERT_TRUE(loaded) << error;
    ASSERT_TRUE(sim::complete_load(*loaded, w.rules, &*w.map, w.graph, error)) << error;  // restored, not rebuilt from the scenario
    EXPECT_EQ(meta.scenario, "world_1444");
    EXPECT_EQ(loaded->checksum(), s->checksum());
    s->run(20);
    loaded->run(20);
    EXPECT_EQ(loaded->checksum(), s->checksum());
    fs::remove_all(dir, ec);
}

// --- isolation --------------------------------------------------------------------------------------------------

TEST(Scenario45, P45_36_TwoIndependentStartsInSequence) {
    NEED_WORLD();
    auto first = start(w, real("world_1444"));
    ASSERT_TRUE(first);
    const std::uint64_t world_sum = first->checksum();
    first.reset();
    auto demo = start(w, real("demo_1444"));
    ASSERT_TRUE(demo);
    EXPECT_EQ(demo->state().campaign.nations.size(), 13u);
    EXPECT_EQ(demo->checksum(), legacy_start(w, "demo_1444")->checksum());
    auto again = start(w, real("world_1444"));
    ASSERT_TRUE(again);
    EXPECT_EQ(again->checksum(), world_sum);
}

TEST(Scenario45, P45_37_NoTemporaryDataInherited) {
    NEED_WORLD();
    const world::Scenario sc = real("world_1444");
    auto fresh = start(w, sc);
    ASSERT_TRUE(fresh);
    const std::uint64_t at_start = fresh->checksum();
    const auto shape = indicators(fresh->state());
    {
        auto played = start(w, sc);
        ASSERT_TRUE(played);
        played->run(120);  // wars, deaths, money, ids: everything a game changes
        ASSERT_NE(played->checksum(), at_start);
        auto second = start(w, sc);  // while the first one is still alive
        ASSERT_TRUE(second);
        EXPECT_EQ(second->checksum(), at_start);
        EXPECT_EQ(indicators(second->state()), shape);
    }
    auto third = start(w, sc);
    ASSERT_TRUE(third);
    EXPECT_EQ(third->checksum(), at_start);
}

TEST(Scenario45, P45_38_FailureLeavesNoPartialData) {
    NEED_WORLD();
    const world::Scenario good = real("world_1444");
    const std::uint64_t clean = start(w, good)->checksum();
    world::Scenario broken = good;
    broken.treasuries["XYZ"] = 100;  // a state without accounts: refused after the systems were installed on the candidate
    std::string error;
    EXPECT_FALSE(sim::start_scenario(broken, setup_for(), w.rules, &*w.map, w.graph, error).has_value());
    EXPECT_NE(error.find("XYZ"), std::string::npos);
    EXPECT_EQ(start(w, good)->checksum(), clean);
    // A scenario that does not read leaves nothing either.
    Fixture f = fixture("partial");
    f.manifest["modules"].erase("politics");
    const Checked c = check(f, &w);
    EXPECT_FALSE(c.scenario.has_value());
    EXPECT_EQ(start(w, good)->checksum(), clean);
}

// --- benchmark --------------------------------------------------------------------------------------------------
// AETERNUM_P45_BENCH=<file.json>: each phase of a start of world_1444 and demo_1444, 5 runs each. The steps are the ones
// start_scenario runs, timed one by one (the function itself runs them without clocks).

namespace {
double working_set_mb() {
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS pmc{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) return static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0);
#endif
    return 0.0;
}
}  // namespace

TEST(Scenario45, Benchmark) {
    const char* out_file = std::getenv("AETERNUM_P45_BENCH");
    if (!out_file) GTEST_SKIP() << "AETERNUM_P45_BENCH not set";
    NEED_WORLD();
    using clock = std::chrono::steady_clock;
    const auto ms = [](clock::time_point a, clock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
    json result = json::object();
    for (const char* id : {"world_1444", "demo_1444"}) {
        std::map<std::string, std::vector<double>> t;
        std::vector<double> mem_before, mem_after;
        for (int run = 0; run < 5; ++run) {
            const auto t0 = clock::now();
            world::ScenarioReport r;
            (void)world::parse_scenario_manifest(read_all(kRepo / "data/campaigns" / id / "scenario.json"), id, r);
            const auto t1 = clock::now();
            world::ScenarioReport report;
            auto sc = world::load_scenario(kRepo, id, report);  // manifest again + every module
            const auto t2 = clock::now();
            ASSERT_TRUE(sc);
            world::validate_scenario(*sc, *w.map, report, &w.units);
            const auto t3 = clock::now();
            mem_before.push_back(working_set_mb());
            sim::Setup setup = setup_for();
            setup.scenario = id;
            auto s = std::make_unique<sim::Simulation>(world::Campaign(sc->world), setup);
            sim::install_core_rules(*s);
            (void)sim::schedule_documented_events(*s);
            const auto t4 = clock::now();
            (void)sim::install_engine_systems(*s, w.rules, &*w.map, w.graph);
            const auto t5 = clock::now();
            const bool ok = sim::check_invariants(s->state(), 5).empty();
            const auto t6 = clock::now();
            mem_after.push_back(working_set_mb());
            EXPECT_TRUE(ok);
            std::string error;
            const auto t7 = clock::now();
            auto whole = sim::start_scenario(*sc, setup_for(), w.rules, &*w.map, w.graph, error);
            const auto t8 = clock::now();
            ASSERT_TRUE(whole) << error;
            EXPECT_EQ(whole->checksum(), s->checksum());
            t["manifest_ms"].push_back(ms(t0, t1));
            t["load_modules_ms"].push_back(ms(t1, t2));
            t["validate_ms"].push_back(ms(t2, t3));
            t["build_state_ms"].push_back(ms(t3, t4));
            t["install_systems_ms"].push_back(ms(t4, t5));
            t["invariants_ms"].push_back(ms(t5, t6));
            t["start_scenario_total_ms"].push_back(ms(t7, t8));
        }
        json entry = json::object();
        for (auto& [k, v] : t) {
            std::vector<double> sorted = v;
            std::sort(sorted.begin(), sorted.end());
            entry[k] = {{"median", sorted[2]}, {"min", sorted.front()}, {"max", sorted.back()}, {"runs", v}};
        }
        entry["working_set_mb"] = {{"before_build", mem_before}, {"after_build", mem_after}};
        std::uintmax_t bytes = 0;
        world::ScenarioReport r;
        if (const auto m = world::parse_scenario_manifest(read_all(kRepo / "data/campaigns" / id / "scenario.json"), id, r))
            for (const auto& mod : m->modules)
                if (mod.source == "scenario" && (mod.role == "politics" || mod.role == "provenance")) bytes += fs::file_size(kRepo / mod.file);
        entry["module_bytes"] = bytes;
        result[id] = entry;
    }
    write_all(out_file, result.dump(2));
    std::cout << result.dump(2) << "\n";
}
