// Phase 1.2: the one way of building the engine, the identity of an experiment, its errors, what it records.
#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "sim/ai.hpp"
#include "sim/court_events.hpp"
#include "sim/economy.hpp"
#include "sim/engine.hpp"
#include "sim/experiment.hpp"
#include "sim/lab.hpp"
#include "sim/save.hpp"
#include "sim/war_stats.hpp"
#include "sim/simulation.hpp"
#include "sim/world_activity.hpp"
#include "test_support.hpp"
#include "world/world_map_io.hpp"

namespace fs = std::filesystem;
namespace sim = aeternum::sim;
namespace world = aeternum::world;
namespace test = aeternum::test;
using json = nlohmann::json;

namespace {

const fs::path kRepo = test::source_dir();

std::string read_all(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::stringstream out;
    out << in.rdbuf();
    return out.str();
}

fs::path fresh_dir(const std::string& name) {
    const fs::path dir = fs::temp_directory_path() / ("aeternum_lab_tests_" + name);
    std::error_code ec;
    fs::remove_all(dir, ec);
    return dir;
}

bool world_built() { return fs::exists(kRepo / "data/geo/build/world.aegeo") && fs::exists(kRepo / "data/geo/build/environment.aeenv"); }

// A root with nothing but what the test puts there.
fs::path copy_of_rules(const std::string& name) {
    const fs::path root = fresh_dir(name);
    fs::create_directories(root / "data");
    fs::copy(kRepo / "data/rules", root / "data/rules", fs::copy_options::recursive);
    fs::copy(kRepo / "data/scripts", root / "data/scripts", fs::copy_options::recursive);
    fs::create_directories(root / "data/campaigns/world_1444");
    fs::copy_file(kRepo / "data/campaigns/world_1444/campaign.json", root / "data/campaigns/world_1444/campaign.json");
    return root;
}

std::optional<sim::Simulation> campaign_for(const fs::path& root, std::uint64_t seed = 1444) {
    aeternum::geo::IssueLog log;
    auto campaign = world::load_campaign(root / "data/campaigns/world_1444/campaign.json", log);
    if (!campaign) return std::nullopt;
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.seed = seed;
    std::optional<sim::Simulation> s;
    s.emplace(std::move(*campaign), setup);
    sim::install_core_rules(*s);
    (void)sim::schedule_documented_events(*s);
    return s;
}

}  // namespace

// --- the engine is built in one place ------------------------------------------------------------------------------

TEST(EngineComposition, TheCompleteEngineInstallsTheCanonicalSystemsInOrder) {
    if (!world_built()) GTEST_SKIP() << "world map not imported";
    sim::EngineRules rules = sim::load_engine_rules(kRepo);
    std::string error;
    const auto map = world::read_world_map(kRepo / "data/geo/build/world.aegeo", error);
    ASSERT_TRUE(map) << error;
    const auto graph = sim::build_engine_graph(*map, kRepo, rules);
    EXPECT_TRUE(sim::missing_for_simulation(rules, &*map, graph.get()).empty());
    auto s = campaign_for(kRepo);
    ASSERT_TRUE(s);
    const sim::EngineInstalled installed = sim::install_engine_systems(*s, rules, &*map, graph);
    EXPECT_EQ(s->system_names(), sim::canonical_system_names());
    ASSERT_TRUE(s->state().place_names) << "ED-3.9: the names of the map reach the simulation";
    EXPECT_EQ(s->state().place_names->size(), map->provinces.size());
    EXPECT_GT(installed.regiments_raised, 0);
    EXPECT_FALSE(s->state().armies.empty());
}

TEST(EngineComposition, NoSystemOfTheEngineIsLeftOutOfTheCanonicalList) {
    const std::vector<std::string>& names = sim::canonical_system_names();
    EXPECT_EQ(names.size(), 38u);  // ED-3.2: rebellion (monthly), rebel_orders (daily); ED-3.3: states (monthly); ED-3.4: heraldry (daily); ED-3.5: territory (monthly); ED-3.6: treaties, treaty_ai (monthly); ED-3.7: chronicle (daily, last); ED-3.8: strategy (monthly)
    EXPECT_EQ(std::set<std::string>(names.begin(), names.end()).size(), names.size());
    // Every name given to add_system in the library, read from the sources: a new system must enter the list.
    std::set<std::string> found;
    for (const auto& entry : fs::directory_iterator(kRepo / "src/sim")) {
        const std::string name = entry.path().filename().string();
        if (entry.path().extension() != ".cpp" || name == "economy_study.cpp" || name == "main.cpp") continue;
        const std::string text = read_all(entry.path());
        const std::string marker = "add_system(\"";
        for (std::size_t at = text.find(marker); at != std::string::npos; at = text.find(marker, at + 1)) {
            const std::size_t from = at + marker.size();
            found.insert(text.substr(from, text.find('"', from) - from));
        }
    }
    EXPECT_EQ(found, std::set<std::string>(names.begin(), names.end()));
}

TEST(EngineComposition, GameCliAndExportGoThroughTheSameInstallation) {
    // They cannot be linked into a test, the game least of all: their sources say what they call.
    for (const char* file : {"src/app/application.cpp", "src/sim/main.cpp", "src/export/main.cpp"}) {
        const std::string text = read_all(kRepo / file);
        EXPECT_NE(text.find("sim::load_engine_rules("), std::string::npos) << file;
        EXPECT_NE(text.find("sim::build_engine_graph("), std::string::npos) << file;
        // Phase 4.5: a new game may go through sim::start_scenario, which calls install_engine_systems itself.
        EXPECT_TRUE(text.find("sim::install_engine_systems(") != std::string::npos ||
                    text.find("sim::start_scenario(") != std::string::npos)
            << file;
    }
    EXPECT_NE(read_all(kRepo / "src/sim/engine.cpp").find("done.installed = install_engine_systems("), std::string::npos);
    // Outside the engine only the benchmarks of the CLI, which test one system at a time, may install by hand.
    for (const char* forbidden : {"sim::install_diplomacy(", "sim::install_goods(", "sim::install_war_peace(", "sim::install_politics(", "sim::install_court_events("}) {
        EXPECT_EQ(read_all(kRepo / "src/app/application.cpp").find(forbidden), std::string::npos) << forbidden;
        EXPECT_EQ(read_all(kRepo / "src/export/main.cpp").find(forbidden), std::string::npos) << forbidden;
        EXPECT_EQ(read_all(kRepo / "src/sim/main.cpp").find(forbidden), std::string::npos) << forbidden;
    }
}

// --- errors ---------------------------------------------------------------------------------------------------------

TEST(EngineErrors, AMissingMapIsReported) {
    sim::EngineRules rules = sim::load_engine_rules(kRepo);
    const std::vector<sim::EngineIssue> missing = sim::missing_for_simulation(rules, nullptr, nullptr);
    ASSERT_GE(missing.size(), 1u);
    EXPECT_NE(std::find_if(missing.begin(), missing.end(), [](const sim::EngineIssue& i) { return i.component == "map" && i.file.find("world.aegeo") != std::string::npos; }), missing.end());
}

TEST(EngineErrors, AMissingRuleFileIsNamed) {
    const fs::path root = copy_of_rules("rules");
    fs::remove(root / "data/rules/goods.json");
    const sim::EngineRules rules = sim::load_engine_rules(root);
    ASSERT_FALSE(rules.goods);
    bool named = false;
    for (const sim::EngineIssue& i : sim::missing_for_simulation(rules, nullptr, nullptr)) named = named || (i.component == "goods" && i.file.find("goods.json") != std::string::npos);
    EXPECT_TRUE(named);
}

TEST(LabErrors, WithoutAMapTheRunFailsWithACodeAndSaysWhy) {
    const fs::path root = copy_of_rules("nomap");
    sim::LabOptions o;
    o.root = root;
    o.out = fresh_dir("nomap_out");
    o.binary = fs::path(kRepo / "CMakeLists.txt");
    EXPECT_EQ(sim::run_lab(o), sim::kLabMissingData);
    const json result = json::parse(read_all(o.out / "result.json"));
    EXPECT_EQ(result["status"], "failed");
    EXPECT_NE(result["errors"].dump().find("world.aegeo"), std::string::npos);
}

TEST(LabErrors, AnInvalidScenarioStopsTheRun) {
    const fs::path root = copy_of_rules("badscenario");
    test::write_file(root / "data/campaigns/world_1444/campaign.json", "{ not json");
    sim::LabOptions o;
    o.root = root;
    o.out = fresh_dir("badscenario_out");
    EXPECT_EQ(sim::run_lab(o), sim::kLabMissingData);
    EXPECT_EQ(json::parse(read_all(o.out / "result.json"))["status"], "failed");
}

TEST(LabErrors, AnErrorDuringTheRunIsRecordedAndTheRunIsNotCompleted) {
    if (!world_built()) GTEST_SKIP() << "world map not imported";
    sim::LabOptions o;
    o.root = kRepo;
    o.out = fresh_dir("crash");
    o.seed = 7;
    o.final_save = false;
    o.before_run = [](sim::Simulation& s) {
        s.add_system("breaks_on_purpose", sim::Phase::Monthly, [](sim::GameState& st, sim::Rng&) {
            if (st.months_run == 2) throw std::runtime_error("broken on purpose");
        });
    };
    EXPECT_EQ(sim::run_lab(o), sim::kLabFailed);
    const json result = json::parse(read_all(o.out / "result.json"));
    EXPECT_EQ(result["status"], "failed");
    EXPECT_EQ(result["system"], "breaks_on_purpose");
    EXPECT_EQ(result["seed"], "7");
    EXPECT_EQ(result["reason"], "broken on purpose");
    EXPECT_EQ(result["game_date"], "1444-03-01");
    EXPECT_FALSE(result["reached_until"].get<bool>());
    EXPECT_TRUE(fs::exists(o.out / "performance.json"));
    EXPECT_TRUE(fs::exists(o.out / "metadata.json"));
}

TEST(LabErrors, AnExistingRunIsNeverOverwritten) {
    const fs::path out = fresh_dir("keep");
    fs::create_directories(out);
    test::write_file(out / "result.json", "{\"status\":\"completed\"}");
    sim::LabOptions o;
    o.root = kRepo;
    o.out = out;
    EXPECT_EQ(sim::run_lab(o), sim::kLabUsage);
    EXPECT_EQ(read_all(out / "result.json"), "{\"status\":\"completed\"}");
}

TEST(LabErrors, ResumingWithNothingToResumeIsRefused) {
    sim::LabOptions o;
    o.root = kRepo;
    o.out = fresh_dir("noresume");
    o.resume = true;
    EXPECT_EQ(sim::run_lab(o), sim::kLabUsage);
}

// --- identity -------------------------------------------------------------------------------------------------------

TEST(ExperimentIdentity, AFileHashIsSha256) {
    const fs::path dir = fresh_dir("sha");
    fs::create_directories(dir);
    test::write_file(dir / "abc.txt", "abc");
    const sim::HashedSet set = sim::hash_files(dir, {"abc.txt"});
    ASSERT_EQ(set.files.size(), 1u);
    EXPECT_EQ(set.files[0].sha256, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    EXPECT_EQ(set.files[0].bytes, 3u);
}

TEST(ExperimentIdentity, ContentsAndNamesChangeTheCombinedHashAndAMissingFileIsListed) {
    const fs::path dir = fresh_dir("combined");
    fs::create_directories(dir);
    test::write_file(dir / "a.txt", "one");
    test::write_file(dir / "b.txt", "two");
    const std::string first = sim::hash_files(dir, {"a.txt", "b.txt"}).sha256;
    EXPECT_EQ(sim::hash_files(dir, {"b.txt", "a.txt"}).sha256, first) << "the order given does not matter";
    test::write_file(dir / "b.txt", "three");
    EXPECT_NE(sim::hash_files(dir, {"a.txt", "b.txt"}).sha256, first);
    const sim::HashedSet gone = sim::hash_files(dir, {"a.txt", "c.txt"});
    EXPECT_EQ(gone.missing, std::vector<std::string>{"c.txt"});
}

TEST(ExperimentIdentity, UntrackedSourcesAreInTheManifest) {
    const fs::path dir = fresh_dir("walk");
    fs::create_directories(dir / "src/deep");
    test::write_file(dir / "src/deep/new.cpp", "int x;");
    const auto files = sim::files_under(dir, "src");
    ASSERT_EQ(files.size(), 1u);
    EXPECT_EQ(files[0].generic_string(), "src/deep/new.cpp");
}

TEST(ExperimentIdentity, TheConfigKeyFollowsTheConditionsNotTheDateNorTheSeed) {
    sim::IdentityRequest q;
    q.root = kRepo;
    q.binary = kRepo / "CMakeLists.txt";
    q.scenario = "world_1444";
    q.seed = 1;
    q.label = "x";
    const sim::ExperimentIdentity a = sim::identify_experiment(q);
    q.seed = 2;
    const sim::ExperimentIdentity b = sim::identify_experiment(q);
    EXPECT_EQ(a.config_key, b.config_key);
    EXPECT_NE(a.experiment_id, b.experiment_id);
    EXPECT_NE(a.experiment_id.find("-1-"), std::string::npos);
    EXPECT_EQ(a.binary_sha256.size(), 64u);
    q.flags = {"--without-e452"};
    EXPECT_NE(sim::identify_experiment(q).config_key, a.config_key);
    q.flags.clear();
    q.binary = kRepo / "README.md";
    EXPECT_NE(sim::identify_experiment(q).config_key, a.config_key);
    EXPECT_FALSE(a.ai.sha256.empty());
    EXPECT_TRUE(a.ai.missing.empty());
    EXPECT_TRUE(a.rules.missing.empty());
    const json meta = json::parse(sim::metadata_json(a));
    for (const char* key : {"experiment_id", "started_at_utc", "seed", "scenario", "start_date", "until_date", "save_format", "config_key", "binary", "build", "git", "sources", "rules", "scenario_data", "geography", "ai", "flags"})
        EXPECT_TRUE(meta.contains(key)) << key;
    EXPECT_EQ(meta["save_format"], sim::kSaveFormat);
    EXPECT_FALSE(meta["build"]["compiler_version"].get<std::string>().empty());
}

// --- world activity -------------------------------------------------------------------------------------------------

namespace {

struct Recorded {
    std::vector<json> activity, events, states, ai, markets, armies, wars, sieges, reigns;
};
sim::WorldActivity::Sink sink_into(Recorded& r) {
    return [&r](sim::WorldActivity::Channel c, const std::string& line) {
        const json j = json::parse(line);
        switch (c) {
            case sim::WorldActivity::Channel::Activity: r.activity.push_back(j); break;
            case sim::WorldActivity::Channel::Events: r.events.push_back(j); break;
            case sim::WorldActivity::Channel::States: r.states.push_back(j); break;
            case sim::WorldActivity::Channel::Ai: r.ai.push_back(j); break;
            case sim::WorldActivity::Channel::Markets: r.markets.push_back(j); break;
            case sim::WorldActivity::Channel::Armies: r.armies.push_back(j); break;
            case sim::WorldActivity::Channel::Wars: r.wars.push_back(j); break;
            case sim::WorldActivity::Channel::Sieges: r.sieges.push_back(j); break;
            case sim::WorldActivity::Channel::Reigns: r.reigns.push_back(j); break;
        }
    };
}

// A small world and the days that pass over it, without any rule: what changes is what the test changes.
struct Tiny {
    sim::GameState s;
    Tiny() {
        s.start_day = s.today = sim::to_serial({1444, 1, 1});
        s.end_day = sim::to_serial({1821, 12, 31});
        world::Nation a, b;
        a.tag = "AAA";
        b.tag = "BBB";
        s.campaign.nations = {a, b};
        s.campaign.provinces["p1"].owner = "AAA";
        s.campaign.provinces["p2"].owner = "BBB";
        s.provinces["p1"].development = 3;
        s.provinces["p2"].development = 3;
        s.countries["AAA"];
        s.countries["BBB"];
    }
    void new_month(int year, int month) {
        s.today = sim::to_serial({year, month, 1});
        ++s.months_run;
    }
};

}  // namespace

TEST(WorldActivityRecord, PoliticalEventsAreCounted) {
    Tiny t;
    Recorded r;
    sim::WorldActivity a(t.s, sink_into(r), [] { return std::uint64_t{1}; });
    t.s.log.push_back({t.s.today, "succession", "AAA", "x"});
    t.s.log.push_back({t.s.today, "regency", "AAA", "x"});
    t.s.log.push_back({t.s.today, "regime_change", "BBB", "x"});
    t.s.courts["AAA"].ruler = 5;
    t.new_month(1445, 1);
    EXPECT_TRUE(a.observe(t.s));
    ASSERT_EQ(r.activity.size(), 1u);
    const json& p = r.activity[0]["political"];
    EXPECT_EQ(p["succession"], 1);
    EXPECT_EQ(p["regency"], 1);
    EXPECT_EQ(p["regime_change"], 1);
    EXPECT_EQ(p["ruler_changes"], 1);
    EXPECT_EQ(r.activity[0]["year"], 1444);
}

TEST(WorldActivityRecord, MilitaryEventsAreCountedWithoutTheMirrorEntries) {
    Tiny t;
    Recorded r;
    sim::WorldActivity a(t.s, sink_into(r), [] { return std::uint64_t{1}; });
    t.s.log.push_back({t.s.today, "battle_won", "AAA", "x"});
    t.s.log.push_back({t.s.today, "battle_lost", "BBB", "x"});
    t.s.campaign.relations.push_back(world::Relation{"war", "AAA", "BBB", {}, {}, {}, {}});
    t.s.next_battle_id += 3;
    t.s.next_regiment_id += 2;
    t.s.losses_by_cause["AAA"].battle = 100;
    t.s.losses_by_cause["AAA"].supply = 40;
    t.s.losses_by_cause["AAA"].cold = 5;
    t.new_month(1444, 2);
    EXPECT_FALSE(a.observe(t.s));
    t.s.campaign.relations.clear();
    t.new_month(1445, 1);
    EXPECT_TRUE(a.observe(t.s));
    const json& m = r.activity.at(0)["military"];
    EXPECT_EQ(m["battle_won"], 1);
    EXPECT_FALSE(m.contains("battle_lost"));
    EXPECT_EQ(m["wars_started"], 1);
    EXPECT_EQ(m["wars_ended"], 1);
    EXPECT_EQ(m["battles_begun"], 3);
    EXPECT_EQ(m["regiments_raised"], 2);
    EXPECT_EQ(m["lost_battle"], 100);
    EXPECT_EQ(m["lost_hunger"], 40);
    EXPECT_EQ(m["lost_climate"], 5);
}

TEST(WorldActivityRecord, EconomicChangesAreCounted) {
    Tiny t;
    Recorded r;
    sim::WorldActivity a(t.s, sink_into(r), [] { return std::uint64_t{1}; });
    t.s.countries["AAA"].last_month.tax = 1000;
    t.s.countries["AAA"].last_month.court = 400;
    t.s.countries["AAA"].last_month.military = 700;
    t.s.countries["BBB"].bankruptcies = 1;
    t.s.provinces["p1"].development = 5;
    t.s.provinces["p2"].development = 2;
    t.s.province_goods["p1"].goods["grain"].produced = 111;
    t.new_month(1445, 1);
    a.observe(t.s);
    const json& row = r.activity.at(0);
    EXPECT_EQ(row["income_dc"], 1000);
    EXPECT_EQ(row["expenses_dc"], 1100);
    EXPECT_EQ(row["military_spending_dc"], 700);
    EXPECT_EQ(row["deficit_state_months"], 1);
    EXPECT_EQ(row["economic"]["bankruptcies"], 1);
    EXPECT_EQ(row["economic"]["development_gained"], 2);
    EXPECT_EQ(row["economic"]["development_lost"], 1);
    EXPECT_EQ(row["goods"]["grain"]["produced"], 111);
    ASSERT_EQ(r.events.size(), 1u);
    EXPECT_EQ(r.events[0]["kind"], "bankruptcy");
}

TEST(WorldActivityRecord, TerritorialChangesAreCountedAndAGoneStateIsTold) {
    Tiny t;
    Recorded r;
    sim::WorldActivity a(t.s, sink_into(r), [] { return std::uint64_t{1}; });
    t.s.campaign.provinces["p2"].owner = "AAA";
    t.s.campaign.provinces["p1"].controller = "BBB";
    t.new_month(1445, 1);
    a.observe(t.s);
    const json& land = r.activity.at(0)["territorial"];
    EXPECT_EQ(land["owner_changes"], 1);
    EXPECT_EQ(land["controller_changes"], 1);
    EXPECT_EQ(land["states_gone"], 1);
    std::set<std::string> kinds;
    for (const json& e : r.events) kinds.insert(e["kind"].get<std::string>());
    EXPECT_TRUE(kinds.count("province_owner"));
    EXPECT_TRUE(kinds.count("state_gone"));
}

TEST(WorldActivityRecord, DiplomaticEventsAreCounted) {
    Tiny t;
    t.s.campaign.relations.push_back(world::Relation{"vassal", "BBB", "AAA", {}, {}, {}, {}});
    Recorded r;
    sim::WorldActivity a(t.s, sink_into(r), [] { return std::uint64_t{1}; });
    t.s.campaign.relations.clear();
    t.s.campaign.relations.push_back(world::Relation{"alliance", "AAA", "BBB", {}, {}, {}, {}});
    t.s.treaties.push_back(sim::Treaty{t.s.next_treaty_id++, "non_aggression", "AAA", "BBB", t.s.today, 0});
    t.s.crown_unions.push_back({"BBB", "AAA", "personal", t.s.today});
    t.s.log.push_back({t.s.today, "war_declared", "AAA", "x"});
    t.new_month(1445, 1);
    a.observe(t.s);
    const json& d = r.activity.at(0)["diplomatic"];
    EXPECT_EQ(d["alliance_new"], 1);
    EXPECT_EQ(d["vassal_ended"], 1);
    EXPECT_EQ(d["treaty_non_aggression"], 1);
    EXPECT_EQ(d["crown_unions_new"], 1);
    EXPECT_EQ(d["war_declared"], 1);
    EXPECT_EQ(r.activity.at(0)["political"]["subordinates_separated"], 1);
}

TEST(WorldActivityRecord, ThereIsNoScoreAndAnUnknownKindOfTheLogIsNotLost) {
    Tiny t;
    Recorded r;
    sim::WorldActivity a(t.s, sink_into(r), [] { return std::uint64_t{1}; });
    t.s.log.push_back({t.s.today, "never_seen_before", "AAA", "x"});
    t.new_month(1445, 1);
    a.observe(t.s);
    EXPECT_EQ(r.activity.at(0)["other_log_kinds"]["never_seen_before"], 1);
    EXPECT_FALSE(r.activity.at(0).contains("score"));
    EXPECT_FALSE(r.activity.at(0).contains("index"));
}

TEST(WorldActivityRecord, EveryKindTheEngineLogsIsClassifiedOrDeclaredOther) {
    // Battles, wars and the like must never end in "other": the categories would look quieter than they are.
    for (const char* kind : {"war_declared", "battle_started", "battle_won", "siege_started", "occupied", "liberated", "succession", "regency", "regime_change", "revolution", "treaty", "alliance", "pact", "marriage", "dividend", "crisis"})
        EXPECT_STRNE(sim::WorldActivity::category_of_log_kind(kind), "") << kind;
    EXPECT_STREQ(sim::WorldActivity::category_of_log_kind("battle_lost"), "mirror");
    EXPECT_STREQ(sim::WorldActivity::category_of_log_kind("nothing_like_it"), "");
}

TEST(WorldActivityRecord, ItDoesNotDependOnTheShortMemoriesOfTheGame) {
    // More changes than a province's history keeps, more months than the accounts keep: every one is counted.
    Tiny t;
    Recorded r;
    sim::WorldActivity a(t.s, sink_into(r), [] { return std::uint64_t{1}; });
    const int changes = static_cast<int>(sim::kProvinceHistoryMax) * 3;
    int year = 1444, month = 1;
    for (int i = 0; i < changes; ++i) {
        t.s.campaign.provinces["p1"].owner = i % 2 == 0 ? "BBB" : "AAA";
        sim::record_province_change(t.s, "p1", {t.s.today, "controller", 0, 0, "", ""});
        month = month == 12 ? 1 : month + 1;
        year += month == 1 ? 1 : 0;
        t.new_month(year, month);
        a.observe(t.s);
    }
    a.finish(t.s);
    EXPECT_LE(t.s.province_history["p1"].changes.size(), sim::kProvinceHistoryMax);
    std::int64_t counted = 0;
    for (const json& row : r.activity) counted += row["territorial"].value("owner_changes", 0);
    EXPECT_EQ(counted, changes);
}

TEST(WorldActivityRecord, ADecadeWritesTheStatesAndWhatTheAiCountersAdded) {
    Tiny t;
    Recorded r;
    sim::WorldActivity a(t.s, sink_into(r), [] { return std::uint64_t{1}; });
    t.s.ai_diagnostics["war_gate:declared"] = 4;
    t.new_month(1454, 1);
    a.observe(t.s);
    ASSERT_EQ(r.ai.size(), 1u);
    EXPECT_EQ(r.ai[0]["added"]["war_gate:declared"], 4);
    EXPECT_EQ(r.states.size(), 2u);
    t.s.ai_diagnostics["war_gate:declared"] = 5;
    t.new_month(1464, 1);
    a.observe(t.s);
    EXPECT_EQ(r.ai[1]["added"]["war_gate:declared"], 1);
}

TEST(WorldActivityRecord, TheInitialSnapshotIsTheWorldBeforeItsFirstDay) {
    Tiny t;
    t.s.campaign.nations[0].capital = "p1";
    Recorded r;
    sim::WorldActivity a(t.s, sink_into(r), [] { return std::uint64_t{1}; });
    a.initial(t.s);
    ASSERT_EQ(r.states.size(), 2u);
    EXPECT_EQ(r.states[0]["snapshot"], "initial");
    EXPECT_EQ(r.states[0]["date"], "1444-01-01");
    EXPECT_EQ(r.states[0]["capital"], "p1");
    EXPECT_TRUE(r.activity.empty());
    EXPECT_TRUE(r.ai.empty());
}

TEST(WorldActivityRecord, AMovedCapitalIsAnEvent) {
    Tiny t;
    t.s.campaign.nations[0].capital = "p1";
    Recorded r;
    sim::WorldActivity a(t.s, sink_into(r), [] { return std::uint64_t{1}; });
    t.s.campaign.nations[0].capital = "p2";
    t.new_month(1445, 1);
    a.observe(t.s);
    EXPECT_EQ(r.activity.at(0)["territorial"]["capital_changes"], 1);
    ASSERT_FALSE(r.events.empty());
    EXPECT_EQ(r.events[0]["kind"], "capital_changed");
    EXPECT_EQ(r.events[0]["from"], "p1");
    EXPECT_EQ(r.events[0]["to"], "p2");
}

TEST(WorldActivityRecord, TheLastPartialYearSaysSo) {
    Tiny t;
    Recorded r;
    sim::WorldActivity a(t.s, sink_into(r), [] { return std::uint64_t{1}; });
    t.s.today = sim::to_serial({1444, 6, 15});
    a.finish(t.s);
    ASSERT_EQ(r.activity.size(), 1u);
    EXPECT_TRUE(r.activity[0]["partial"].get<bool>());
}

// --- what a save must carry ---------------------------------------------------------------------------------------------

TEST(SavePersistence, ACapitalMovedInPlaySurvivesTheSave) {
    // Found by the resumed runs of this phase: a capital given up by treaty came back after a load.
    auto s = campaign_for(kRepo);
    ASSERT_TRUE(s);
    // ED-3.5: a capital must be a real province of the state (check_territory), so it moves to another one it owns.
    world::Nation* nation = nullptr;
    std::string moved_there;
    for (world::Nation& n : s->state().campaign.nations) {
        if (n.capital.empty() || nation) continue;
        for (const auto& [id, p] : s->state().campaign.provinces)
            if (p.owner == n.tag && id != n.capital) { nation = &n; moved_there = id; break; }
    }
    ASSERT_NE(nation, nullptr);
    const std::string tag = nation->tag;
    nation->capital = moved_there;
    nation->capital_name.clear();
    nation->capital_note = "capitale trasferita";
    const fs::path dir = fresh_dir("capital");
    fs::create_directories(dir);
    std::string error;
    ASSERT_TRUE(sim::write_save(*s, {}, dir / "save.json", error)) << error;
    std::vector<std::string> warnings;
    const auto loaded = sim::load_save(dir / "save.json", kRepo, error, warnings);
    ASSERT_TRUE(loaded) << error;
    const world::Nation* back = loaded->state().campaign.nation(tag);
    ASSERT_NE(back, nullptr);
    EXPECT_EQ(back->capital, moved_there);
    EXPECT_EQ(back->capital_note, "capitale trasferita");
}

TEST(SavePersistence, AnInvalidTextIsAnErrorNotAnException) {
    auto s = campaign_for(kRepo);
    ASSERT_TRUE(s);
    s->state().log.push_back({s->state().today, "court_event", "AAA", std::string("citt\xC3")});
    const fs::path dir = fresh_dir("badtext");
    fs::create_directories(dir);
    std::string error;
    EXPECT_FALSE(sim::write_save(*s, {}, dir / "save.json", error));
    EXPECT_NE(error.find("UTF-8"), std::string::npos) << error;
    EXPECT_FALSE(fs::exists(dir / "save.json"));
    EXPECT_FALSE(fs::exists(dir / "save.json.tmp"));
}

TEST(SavePersistence, TheTextOfACourtEventIsNeverCutInsideACharacter) {
    // Found by seed 8191: 240 bytes ending on the first byte of an accented letter made a text no save could hold.
    const std::string text = std::string(239, 'a') + "\xC3\xA8" + "bcd";
    const std::string clipped = sim::clip_utf8(text, 240);
    EXPECT_EQ(clipped, std::string(239, 'a'));
    EXPECT_EQ(sim::clip_utf8(text, 241), std::string(239, 'a') + "\xC3\xA8");
    EXPECT_EQ(sim::clip_utf8(std::string(300, 'x'), 240), std::string(240, 'x')) << "plain text is cut as before";
    EXPECT_EQ(sim::clip_utf8("breve", 240), "breve");
    EXPECT_NO_THROW((void)json(clipped).dump());
}

// --- determinism with the real engine ---------------------------------------------------------------------------------

namespace {

sim::LabOptions short_run(const std::string& name, std::uint64_t seed, sim::Date until) {
    sim::LabOptions o;
    o.root = kRepo;
    o.out = fresh_dir(name);
    o.seed = seed;
    o.until = until;
    o.label = "test";
    return o;
}

}  // namespace

TEST(LabDeterminism, TheSameRunGivesTheSameFilesAndTheRecorderDoesNotChangeTheWorld) {
    if (!world_built()) GTEST_SKIP() << "world map not imported";
    sim::LabOptions a = short_run("same_a", 1444, {1445, 6, 1});
    sim::LabOptions b = short_run("same_b", 1444, {1445, 6, 1});
    a.final_save = b.final_save = false;
    ASSERT_EQ(sim::run_lab(a), sim::kLabOk);
    ASSERT_EQ(sim::run_lab(b), sim::kLabOk);
    for (const char* file : {"activity.jsonl", "events.jsonl", "states.jsonl", "ai.jsonl", "checksum.json"})
        EXPECT_EQ(read_all(a.out / file).substr(0, 4000), read_all(b.out / file).substr(0, 4000)) << file;
    const json meta_a = json::parse(read_all(a.out / "metadata.json")), meta_b = json::parse(read_all(b.out / "metadata.json"));
    EXPECT_EQ(meta_a["config_key"], meta_b["config_key"]);
    EXPECT_EQ(meta_a["seed"], 1444);
    const json result = json::parse(read_all(a.out / "result.json"));
    EXPECT_EQ(result["status"], "completed");
    EXPECT_TRUE(result["reached_until"].get<bool>());
    // The same days without the recorder: the recorder only looks.
    sim::EngineRules rules = sim::load_engine_rules(kRepo);
    std::string error;
    const auto map = world::read_world_map(kRepo / "data/geo/build/world.aegeo", error);
    ASSERT_TRUE(map);
    const auto graph = sim::build_engine_graph(*map, kRepo, rules);
    auto plain = campaign_for(kRepo);
    ASSERT_TRUE(plain);
    (void)sim::install_engine_systems(*plain, rules, &*map, graph);
    plain->advance(sim::to_serial({1445, 6, 1}) - plain->state().today);
    char hex[17];
    std::snprintf(hex, sizeof hex, "%016llx", static_cast<unsigned long long>(plain->checksum()));
    EXPECT_EQ(result["final_checksum"], hex);
    // Another seed is another world.
    sim::LabOptions other = short_run("same_c", 7, {1445, 6, 1});
    other.final_save = false;
    ASSERT_EQ(sim::run_lab(other), sim::kLabOk);
    EXPECT_NE(json::parse(read_all(other.out / "result.json"))["final_checksum"], result["final_checksum"]);
}

TEST(LabDeterminism, AnInterruptedRunResumedFromItsCheckpointEndsAsAContinuousOne) {
    if (!world_built()) GTEST_SKIP() << "world map not imported";
    // Continuous.
    sim::LabOptions a = short_run("resume_a", 1444, {1456, 3, 1});
    a.final_save = false;
    a.checkpoint_years = 10;
    ASSERT_EQ(sim::run_lab(a), sim::kLabOk);
    // Broken after the checkpoint of 1454, then resumed.
    sim::LabOptions b = short_run("resume_b", 1444, {1456, 3, 1});
    b.final_save = false;
    b.checkpoint_years = 10;
    b.before_run = [](sim::Simulation& s) {
        s.add_system("breaks_after_checkpoint", sim::Phase::Monthly, [](sim::GameState& st, sim::Rng&) {
            if (st.date().year == 1455 && st.date().month == 5) throw std::runtime_error("power cut");
        });
    };
    ASSERT_EQ(sim::run_lab(b), sim::kLabFailed);
    EXPECT_EQ(json::parse(read_all(b.out / "result.json"))["status"], "failed");
    b.resume = true;
    b.before_run = {};
    ASSERT_EQ(sim::run_lab(b), sim::kLabOk);
    const json ra = json::parse(read_all(a.out / "result.json")), rb = json::parse(read_all(b.out / "result.json"));
    EXPECT_EQ(rb["status"], "completed");
    EXPECT_EQ(ra["final_checksum"], rb["final_checksum"]);
    for (const char* file : {"activity.jsonl", "events.jsonl", "states.jsonl", "ai.jsonl"}) EXPECT_EQ(read_all(a.out / file), read_all(b.out / file)) << file;
}

TEST(LabDeterminism, ACheckpointOfAnotherBinaryOrOtherDataIsRefused) {
    if (!world_built()) GTEST_SKIP() << "world map not imported";
    sim::LabOptions o = short_run("foreign", 1444, {1454, 1, 1});
    o.final_save = false;
    o.checkpoint_years = 10;
    ASSERT_EQ(sim::run_lab(o), sim::kLabOk);
    const std::string kept = read_all(o.out / "activity.jsonl");
    json sidecar = json::parse(read_all(o.out / "checkpoint.lab.json"));
    sidecar["config_key"] = "another";
    test::write_file(o.out / "checkpoint.lab.json", sidecar.dump());
    o.resume = true;
    o.until = sim::Date{1455, 1, 1};
    EXPECT_EQ(sim::run_lab(o), sim::kLabIo);
    EXPECT_EQ(json::parse(read_all(o.out / "result.json"))["status"], "failed");
    EXPECT_EQ(read_all(o.out / "activity.jsonl"), kept) << "what it had produced stays as it was";
}

// --- phase 1.4: the new measures ----------------------------------------------------------------------------------------

namespace {

sim::Army army_of(std::uint64_t id, const std::string& owner, int men, int fatigue, int supply) {
    sim::Army a;
    a.id = id;
    a.owner = owner;
    a.province = "p1";
    sim::Regiment r;
    r.id = id;
    r.men = r.max_men = men;
    a.regiments.push_back(r);
    a.fatigue.level = fatigue;
    a.supply_permille = supply;
    return a;
}
const json* row_of(const std::vector<json>& rows, const std::string& tag) {
    for (const json& r : rows)
        if (r.value("tag", "") == tag) return &r;
    return nullptr;
}

}  // namespace

TEST(Phase14Economy, DebtIsThePrincipalLeftInDucatsNotTheNumberOfLoans) {
    Tiny t;
    t.s.countries["AAA"].loans = {1000, 2500};
    t.s.countries["AAA"].last_month.interest = 40;
    sim::FinanceLoan l;
    l.id = 1;
    l.lender = "state:BBB";
    l.borrower = "state:AAA";
    l.outstanding = 700;
    l.paid_interest = 30;
    l.status = "active";
    t.s.finance_loans[1] = l;
    sim::FinanceLoan repaid = l;
    repaid.id = 2;
    repaid.status = "repaid";
    repaid.outstanding = 0;
    t.s.finance_loans[2] = repaid;
    Recorded r;
    sim::WorldActivity a(t.s, sink_into(r), [] { return std::uint64_t{1}; });
    a.initial(t.s);
    const json* aaa = row_of(r.states, "AAA");
    const json* bbb = row_of(r.states, "BBB");
    ASSERT_TRUE(aaa && bbb);
    EXPECT_EQ((*aaa)["debt_dc"], 3500);
    EXPECT_EQ((*aaa)["loans"], 2);
    EXPECT_EQ((*aaa)["interest_dc_month"], 40);
    EXPECT_EQ((*aaa)["finance_owed_dc"], 700) << "only the active loan";
    EXPECT_EQ((*aaa)["finance_loans_owed"], 1);
    EXPECT_EQ((*aaa)["finance_interest_paid_dc"], 30);
    EXPECT_EQ((*bbb)["debt_dc"], 0) << "no debt is zero debt";
    EXPECT_EQ((*bbb)["finance_lent_dc"], 700);
    EXPECT_EQ(json::parse(sim::WorldActivity::world_line(t.s))["debt_dc"], 3500);
}

TEST(Phase14Economy, PricesAreThoseOfEachMarketAndStocksThoseOfTheProvinces) {
    Tiny t;
    sim::Market m;
    m.id = "mkt_p1";
    m.provinces = {"p1"};
    m.goods["grain"].price_micro = 45000;
    m.goods["grain"].supply = 9000;
    m.goods["grain"].demand = 8000;
    t.s.markets["mkt_p1"] = m;
    t.s.province_goods["p1"].market = "mkt_p1";
    t.s.province_goods["p1"].goods["grain"].stock = 1234;
    t.s.province_goods["p2"].goods["grain"].stock = 66;
    sim::Army x = army_of(1, "AAA", 1000, 0, 1000);
    x.campaign.provisions = 50;
    t.s.armies[1] = x;
    Recorded r;
    sim::WorldActivity a(t.s, sink_into(r), [] { return std::uint64_t{1}; });
    a.initial(t.s);
    ASSERT_EQ(r.markets.size(), 1u) << "one line a market; a market that does not exist has none";
    EXPECT_EQ(r.markets[0]["goods"]["grain"]["price_real_micro"], 45000);
    EXPECT_EQ(r.markets[0]["goods"]["grain"]["price_nominal_micro"], 45000) << "in ducati di conto at price level 1000 the two coincide";
    EXPECT_EQ(r.markets[0]["goods"]["grain"]["supply"], 9000);
    EXPECT_EQ((*row_of(r.states, "AAA"))["stocks"]["grain"], 1234);
    EXPECT_EQ((*row_of(r.states, "BBB"))["stocks"]["grain"], 66);
    EXPECT_EQ((*row_of(r.states, "AAA"))["army_provisions"], 50);
    ASSERT_EQ(r.armies.size(), 1u);
    EXPECT_EQ(r.armies[0]["provisions"], 50);
}

TEST(Phase14Military, FatigueIsWeightedByMenAndSupplyCountsWhatWasMissing) {
    Tiny t;
    t.s.armies[1] = army_of(1, "AAA", 1000, 10000, 1000);  // rested, fed
    t.s.armies[2] = army_of(2, "AAA", 3000, 50000, 500);   // tired, half fed
    t.s.armies[3] = army_of(3, "BBB", 500, 80000, 0);      // exhausted, nothing
    t.s.supply_diagnostics["asked:grain"] = 900;
    t.s.supply_diagnostics["local:grain"] = 300;
    t.s.supply_diagnostics["unmet:grain"] = 600;
    Recorded r;
    sim::WorldActivity a(t.s, sink_into(r), [] { return std::uint64_t{1}; });
    t.new_month(1445, 1);
    a.observe(t.s);
    ASSERT_EQ(r.activity.size(), 1u);
    const json& l = r.activity[0]["logistics"];
    EXPECT_EQ(l["men_months"], 4500);
    EXPECT_EQ(l["fatigue_x_men"], 1000LL * 10000 + 3000LL * 50000 + 500LL * 80000);
    // Weighted mean 44 444 thousandths of a point; the simple mean of the three armies would be 46 667.
    EXPECT_EQ(l["fatigue_x_men"].get<std::int64_t>() / l["men_months"].get<std::int64_t>(), 44444);
    EXPECT_EQ(l["fatigue_max"], 80000);
    EXPECT_EQ(l["men_months_fatigue_over_50"], 3500);
    EXPECT_EQ(l["men_months_fatigue_over_75"], 500);
    EXPECT_EQ(l["army_months_short"], 2);
    EXPECT_EQ(l["men_months_short"], 3500);
    EXPECT_EQ(l["army_months_without_supply"], 1);
    EXPECT_EQ(l["supply_x_men"], 1000LL * 1000 + 3000LL * 500);
    EXPECT_EQ(l["supply:unmet:grain"], 600);
}

TEST(Phase14Military, ASiegeIsWonAbandonedBrokenOrEndedByAPeaceAndNeverGuessed) {
    Tiny t;
    t.s.campaign.provinces["p3"].owner = "BBB";
    t.s.campaign.provinces["p4"].owner = "BBB";
    t.s.campaign.provinces["p5"].owner = "BBB";
    t.s.campaign.relations.push_back(world::Relation{"war", "AAA", "BBB", {}, {}, {}, {}});
    Recorded r;
    sim::WorldActivity a(t.s, sink_into(r), [] { return std::uint64_t{1}; });
    for (const char* p : {"p2", "p3", "p4", "p5"}) {
        sim::Occupation o;
        o.tag = "AAA";
        o.fortified = true;
        o.progress = 400;
        o.garrison_losses = 20;
        t.s.occupations[p] = o;
    }
    ++t.s.today;
    a.observe(t.s);
    sim::Battle b;
    b.province = "p4";
    t.s.battles[1] = b;  // a relief army at p4
    ++t.s.today;
    a.observe(t.s);
    t.s.battles.clear();
    t.s.campaign.provinces["p2"].controller = "AAA";  // taken
    t.s.occupations.erase("p2");
    t.s.occupations.erase("p3");  // the besiegers went away
    t.s.occupations.erase("p4");  // after the battle
    ++t.s.today;
    a.observe(t.s);
    std::map<std::string, std::string> outcome;
    for (const json& s : r.sieges) outcome[s["province"].get<std::string>()] = s["outcome"].get<std::string>();
    EXPECT_EQ(outcome["p2"], "won");
    EXPECT_EQ(outcome["p3"], "abandoned") << "left while the war goes on: abandoned, not lost";
    EXPECT_EQ(outcome["p4"], "broken_by_relief");
    t.s.campaign.relations.clear();  // the peace
    t.s.occupations.erase("p5");
    ++t.s.today;
    a.observe(t.s);
    for (const json& s : r.sieges) outcome[s["province"].get<std::string>()] = s["outcome"].get<std::string>();
    EXPECT_EQ(outcome["p5"], "ended_by_peace");
    EXPECT_EQ(r.sieges[0]["garrison_losses"], 20);
    EXPECT_EQ(r.sieges[0]["progress_max"], 400);
}

TEST(Phase14Military, AWarHasItsGoalItsOutcomeItsClausesOrOnlyItsAccruedTime) {
    Tiny t;
    t.s.war_stats = std::make_shared<sim::WarStats>();
    t.s.campaign.relations.push_back(world::Relation{"war", "AAA", "BBB", {}, "game", {}, {}});
    t.s.campaign.relations.push_back(world::Relation{"war", "AAA", "CCC", {}, "game", {}, {}});
    sim::WarRecord w;
    w.a = "AAA";
    w.b = "BBB";
    w.goal = "territory";
    w.battles_a = 3;
    t.s.war_records.push_back(w);
    t.s.war_stats->observe(t.s);
    Recorded r;
    sim::WorldActivity a(t.s, sink_into(r), [] { return std::uint64_t{1}; });
    t.s.today += 400;
    sim::WarEndNote note;
    note.reason = "decisive";
    note.winner = "AAA";
    note.goal_met = true;
    note.clauses = "cede_province:p2:";
    t.s.war_stats->note_end("AAA", "BBB", note);
    t.s.campaign.relations.erase(t.s.campaign.relations.begin());
    t.s.war_records.clear();
    t.s.war_stats->observe(t.s);
    a.observe(t.s);
    ASSERT_EQ(r.wars.size(), 1u);
    EXPECT_EQ(r.wars[0]["goal"], "territory");
    EXPECT_EQ(r.wars[0]["reason"], "decisive");
    EXPECT_EQ(r.wars[0]["goal_met"], true);
    EXPECT_EQ(r.wars[0]["clauses"], "cede_province:p2:");
    EXPECT_EQ(r.wars[0]["battles_won_a"], 3) << "from the record of the war, kept until it ended";
    EXPECT_EQ(r.wars[0]["duration_days"], 400);
    a.finish(t.s);
    ASSERT_EQ(r.wars.size(), 2u);
    EXPECT_EQ(r.wars[1]["ongoing"], true);
    EXPECT_FALSE(r.wars[1].contains("end")) << "no end is made up for a war still going";
    EXPECT_EQ(r.wars[1]["accrued_days"], 400);
}

TEST(Phase14Politics, AReignEndsByDeathByAbdicationOrByAnotherRulerAndSaysWhich) {
    Tiny t;
    const auto person = [&](std::uint64_t id, const char* name, int birth) {
        sim::Character c;
        c.id = id;
        c.name = name;
        c.birth = birth;
        c.dynasty = "d1";
        t.s.characters[id] = c;
    };
    person(1, "Primo", t.s.today - 14610);
    person(2, "Secondo", t.s.today - 7305);
    person(3, "Terzo", t.s.today - 10958);
    person(4, "Quarto", t.s.today - 3652);
    t.s.dynasties["d1"] = sim::Dynasty{"d1", "Casa Uno", "AAA", false};
    t.s.courts["AAA"].ruler = 1;
    t.s.courts["AAA"].heir = 2;
    t.s.courts["BBB"].ruler = 3;
    Recorded r;
    sim::WorldActivity a(t.s, sink_into(r), [] { return std::uint64_t{1}; });
    ++t.s.today;
    t.s.characters[1].death = t.s.today;  // AAA: the ruler dies, the heir follows
    t.s.courts["AAA"].ruler = 2;
    t.s.courts["AAA"].heir = 0;
    t.s.former_rulers[3] = {"BBB", "abdication", t.s.today};  // BBB: the ruler abdicates for someone who was not the heir
    t.s.courts["BBB"].ruler = 4;
    a.observe(t.s);
    ASSERT_EQ(r.reigns.size(), 2u);
    std::map<std::string, json> by;
    for (const json& x : r.reigns) by[x["tag"].get<std::string>()] = x;
    EXPECT_EQ(by["AAA"]["how_ended"], "death");
    EXPECT_EQ(by["AAA"]["successor_was_heir"], true);
    EXPECT_EQ(by["AAA"]["dynasty_name"], "Casa Uno");
    EXPECT_EQ(by["AAA"]["start_known"], false) << "a reign begun before the run has no invented start";
    EXPECT_NEAR(by["AAA"]["age_at_end"].get<double>(), 40.0, 0.1);
    EXPECT_EQ(by["BBB"]["how_ended"], "abdication") << "a change of ruler is not a death";
    EXPECT_EQ(by["BBB"]["successor_was_heir"], false);
    a.finish(t.s);
    EXPECT_EQ(r.reigns.size(), 4u);
    EXPECT_EQ(r.reigns[2]["ongoing"], true);
    EXPECT_EQ(r.reigns[2]["start_known"], true);
}

TEST(Phase14Territory, AProvinceHeldButNotOwnedIsListedWithItsHolder) {
    Tiny t;
    t.s.campaign.provinces["p2"].controller = "AAA";  // BBB's, occupied by AAA
    Recorded r;
    sim::WorldActivity a(t.s, sink_into(r), [] { return std::uint64_t{1}; });
    a.initial(t.s);
    EXPECT_EQ((*row_of(r.states, "AAA"))["held_not_owned"], json::array({"p2"}));
    EXPECT_EQ((*row_of(r.states, "BBB"))["held_not_owned"], json::array());
    EXPECT_EQ((*row_of(r.states, "BBB"))["provinces"], 1) << "still its owner";
}

// --- phase 1.6: the telemetry of the decisions ------------------------------------------------------------------------------

namespace {

std::vector<json> telemetry_lines(const std::vector<std::string>& lines) {
    std::vector<json> out;
    for (const std::string& l : lines) out.push_back(json::parse(l));
    return out;
}

}  // namespace

TEST(Phase16Telemetry, ATallyCountsAndKeepsTheFirstCaseTheExtremesAndTheSum) {
    Tiny t;
    sim::DecisionTelemetry tel;
    tel.note(t.s, "BBB", "investment", "invest", "rejected", "payback_exceeds_horizon", "p2", {{"cost", 300}, {"gain", 1}});
    tel.note(t.s, "AAA", "investment", "invest", "rejected", "payback_exceeds_horizon", "p1", {{"cost", 500}, {"gain", 2}});
    tel.note(t.s, "AAA", "investment", "invest", "rejected", "payback_exceeds_horizon", "p9", {{"cost", 100}, {"gain", 4}});
    tel.event(t.s, "AAA", "war", "declare", "executed", "weakest_eligible_neighbour", "BBB", {{"mine", 10}});
    const std::vector<json> out = telemetry_lines(tel.close_year(t.s, 1444, false));
    ASSERT_GE(out.size(), 4u);
    // Tallies in the order of their key (state, subsystem, decision, outcome, reason), then the events as they came.
    EXPECT_EQ(out[0]["tag"], "AAA");
    EXPECT_EQ(out[0]["subsystem"], "investment");
    EXPECT_EQ(out[0]["count"], 2);
    EXPECT_EQ(out[0]["first"]["subject"], "p1");
    EXPECT_EQ(out[0]["first"]["values"]["cost"], 500);
    EXPECT_EQ(out[0]["min"]["cost"], 100);
    EXPECT_EQ(out[0]["max"]["gain"], 4);
    EXPECT_EQ(out[0]["sum"]["cost"], 600);
    EXPECT_EQ(out[1]["tag"], "AAA");
    EXPECT_EQ(out[1]["subsystem"], "war");
    EXPECT_EQ(out[2]["tag"], "BBB");
    EXPECT_EQ(out[3]["kind"], "event");
    EXPECT_EQ(out[3]["outcome"], "executed");
    EXPECT_TRUE(telemetry_lines(tel.close_year(t.s, 1445, false)).empty()) << "a year starts over";
}

TEST(Phase16Telemetry, TheLedgerOfTheYearAddsTheMonthsAsTheEconomyClosedThem) {
    Tiny t;
    sim::DecisionTelemetry tel;
    tel.observe(t.s);  // the first day: no month has closed yet
    for (int month = 2; month <= 4; ++month) {
        t.new_month(1444, month);
        t.s.countries["AAA"].last_month.tax = 1000;
        t.s.countries["AAA"].last_month.military = 300;
        tel.observe(t.s);
        tel.observe(t.s);  // the same day twice counts once
    }
    const std::vector<json> out = telemetry_lines(tel.close_year(t.s, 1444, false));
    const auto it = std::find_if(out.begin(), out.end(), [](const json& j) { return j["kind"] == "ledger" && j["tag"] == "AAA"; });
    ASSERT_NE(it, out.end());
    EXPECT_EQ((*it)["months"], 3);
    EXPECT_EQ((*it)["items"]["tax"], 3000);
    EXPECT_EQ((*it)["items"]["military"], 900);
    EXPECT_EQ((*it)["balance"], 2100);
}

TEST(Phase16Telemetry, AnAllianceInForceIsCountedAsNeverLookedAtForItsEnd) {
    Tiny t;
    t.s.campaign.relations.push_back({"alliance", "BBB", "AAA", "1444", "test", "", ""});
    t.s.campaign.relations.push_back({"vassal", "AAA", "BBB", "1444", "test", "", ""});
    sim::DecisionTelemetry tel;
    tel.observe(t.s);
    t.new_month(1444, 2);
    tel.observe(t.s);
    const std::vector<json> out = telemetry_lines(tel.close_year(t.s, 1444, false));
    const auto it = std::find_if(out.begin(), out.end(), [](const json& j) { return j["kind"] == "alliance"; });
    ASSERT_NE(it, out.end());
    EXPECT_EQ((*it)["a"], "AAA");
    EXPECT_EQ((*it)["b"], "BBB");
    EXPECT_EQ((*it)["dissolution"]["outcome"], "not_considered");
    EXPECT_EQ(sim::relation_types_between(t.s, {"alliance", "vassal", "personal_union"}, "AAA", "BBB"), "alliance+vassal");
    EXPECT_EQ(sim::relation_types_between(t.s, {"personal_union"}, "AAA", "BBB"), "");
}

TEST(Phase16Telemetry, TheHeaderNamesTheSchemaTheOutcomesAndWhatIsNotRecorded) {
    const json h = json::parse(sim::DecisionTelemetry::header("x", "7"));
    EXPECT_EQ(h["schema"], "aeternum-ai-telemetry/1");
    EXPECT_EQ(h["seed"], "7");
    for (const char* o : {"selected", "rejected", "not_considered", "unavailable", "deferred", "blocked", "executed", "failed", "census"})
        EXPECT_NE(std::find(h["outcomes"].begin(), h["outcomes"].end(), o), h["outcomes"].end()) << o;
    EXPECT_FALSE(h["not_recorded"].empty());
}

TEST(Phase16Telemetry, TelemetryRefusesToResume) {
    EXPECT_EQ(sim::lab_command({"lab", "--out", fresh_dir("tele_resume").string(), "--telemetry", "--resume"}, kRepo), sim::kLabUsage);
}

TEST(Phase16Telemetry, WithAndWithoutTelemetryTheWorldIsTheSameAndTheTelemetryIsDeterministic) {
    if (!world_built()) GTEST_SKIP() << "world map not imported";
    sim::LabOptions off = short_run("tele_off", 1444, {1445, 3, 1}), on = short_run("tele_on", 1444, {1445, 3, 1}), again = short_run("tele_again", 1444, {1445, 3, 1});
    for (sim::LabOptions* o : {&off, &on, &again}) o->final_save = false;
    on.telemetry = again.telemetry = true;
    ASSERT_EQ(sim::run_lab(off), sim::kLabOk);
    ASSERT_EQ(sim::run_lab(on), sim::kLabOk);
    ASSERT_EQ(sim::run_lab(again), sim::kLabOk);
    EXPECT_EQ(json::parse(read_all(off.out / "result.json"))["final_checksum"], json::parse(read_all(on.out / "result.json"))["final_checksum"]);
    for (const char* file : {"activity.jsonl", "events.jsonl", "states.jsonl", "ai.jsonl", "wars.jsonl"}) EXPECT_EQ(read_all(off.out / file), read_all(on.out / file)) << file;
    EXPECT_FALSE(fs::exists(off.out / "telemetry.jsonl")) << "no telemetry unless asked";
    EXPECT_EQ(json::parse(read_all(off.out / "metadata.json"))["config_key"], json::parse(read_all(on.out / "metadata.json"))["config_key"]) << "the telemetry is not part of the identity";
    const std::string text = read_all(on.out / "telemetry.jsonl");
    const auto body = [](const std::string& t) { return t.substr(t.find('\n') + 1); };  // the header names the experiment, which has the time in it
    EXPECT_EQ(body(text), body(read_all(again.out / "telemetry.jsonl"))) << "the same run, the same telemetry";
    std::istringstream in(text);
    std::string line;
    std::getline(in, line);
    EXPECT_EQ(json::parse(line)["schema"], "aeternum-ai-telemetry/1");
    const std::set<std::string> outcomes = {"selected", "rejected", "not_considered", "unavailable", "deferred", "blocked", "executed", "failed", "census"};
    std::map<std::string, int> kinds;
    int invested = 0, partial = 0;
    while (std::getline(in, line)) {
        const json j = json::parse(line);
        ++kinds[j["kind"].get<std::string>()];
        if (j.contains("outcome")) EXPECT_TRUE(outcomes.count(j["outcome"].get<std::string>())) << line;
        if (j.value("partial", false)) ++partial;
        if (j["kind"] == "tally" && j["subsystem"] == "investment") ++invested;
    }
    for (const char* k : {"tally", "event", "ledger", "alliance"}) EXPECT_GT(kinds[k], 0) << k;
    EXPECT_GT(invested, 0);
    EXPECT_GT(partial, 0) << "1445 is cut short and said to be";
}

// --- phase 1.7: the payback horizon as an experiment ------------------------------------------------------------------------

TEST(Phase17Horizon, TheGameAndTheLaboratoryDefaultTo240Months) {
    EXPECT_EQ(sim::AiEconomyPolicy{}.max_payback_months, 240);
    EXPECT_EQ(sim::load_engine_rules(kRepo).investment_payback_months, 240);
    EXPECT_EQ(sim::LabOptions{}.investment_payback_months, 240);
}

TEST(Phase17Horizon, OnlyTheThreeHorizonsOfTheExperimentAreAccepted) {
    for (const char* bad : {"250", "0", "-240", "1200", "abc"})
        EXPECT_EQ(sim::lab_command({"lab", "--out", fresh_dir("horizon_bad").string(), "--investment-payback-months", bad}, kRepo), sim::kLabUsage) << bad;
    sim::LabOptions o = short_run("horizon_bad_api", 1444, {1444, 1, 2});
    o.investment_payback_months = 299;
    EXPECT_EQ(sim::run_lab(o), sim::kLabUsage);
}

TEST(Phase17Horizon, AnotherHorizonIsAnotherConfigurationOfTheSameEngine) {
    if (!world_built()) GTEST_SKIP() << "world map not imported";
    sim::LabOptions base = short_run("horizon_240", 1444, {1444, 1, 2}), longer = short_run("horizon_300", 1444, {1444, 1, 2}), explicit240 = short_run("horizon_240_explicit", 1444, {1444, 1, 2});
    for (sim::LabOptions* o : {&base, &longer, &explicit240}) o->final_save = false;
    longer.investment_payback_months = 300;
    explicit240.investment_payback_months = 240;
    ASSERT_EQ(sim::run_lab(base), sim::kLabOk);
    ASSERT_EQ(sim::run_lab(longer), sim::kLabOk);
    ASSERT_EQ(sim::run_lab(explicit240), sim::kLabOk);
    const json a = json::parse(read_all(base.out / "metadata.json")), b = json::parse(read_all(longer.out / "metadata.json")), c = json::parse(read_all(explicit240.out / "metadata.json"));
    // The same engine: binary, sources, rules, scenario, geography.
    for (const char* k : {"binary", "sources", "rules", "scenario_data", "geography"}) EXPECT_EQ(a[k]["sha256"], b[k]["sha256"]) << k;
    // Another configuration: named, and in the key.
    EXPECT_NE(a["config_key"], b["config_key"]);
    EXPECT_NE(std::find(b["flags"].begin(), b["flags"].end(), "investment_payback_months=300"), b["flags"].end());
    EXPECT_TRUE(a["flags"].empty());
    EXPECT_EQ(a["config_key"], c["config_key"]) << "240 said or not said is the game";
}

TEST(Phase17Horizon, TheHorizonReachesTheDecisionAndTheCensus) {
    if (!world_built()) GTEST_SKIP() << "world map not imported";
    sim::LabOptions o = short_run("horizon_300_tele", 1444, {1454, 1, 1});
    o.final_save = false;
    o.telemetry = true;
    o.investment_payback_months = 300;
    ASSERT_EQ(sim::run_lab(o), sim::kLabOk);
    std::istringstream in(read_all(o.out / "telemetry.jsonl"));
    std::string line;
    std::getline(in, line);
    EXPECT_EQ(json::parse(line)["configuration"]["investment_payback_months"], 300);
    std::int64_t max_within = 0, min_beyond = 1 << 30;
    int horizon_seen = 0;
    while (std::getline(in, line)) {
        const json j = json::parse(line);
        if (j["kind"] != "tally") continue;
        if (j["subsystem"] == "investment_census" && j["decision"] == "province_payback" && j["max"].contains("payback_months")) {
            if (j["reason"] == "within_horizon") max_within = std::max<std::int64_t>(max_within, j["max"]["payback_months"].get<std::int64_t>());
            else min_beyond = std::min<std::int64_t>(min_beyond, j["min"]["payback_months"].get<std::int64_t>());
        }
        if (j["subsystem"] == "investment" && j["first"]["values"].contains("horizon_months")) {
            EXPECT_EQ(j["first"]["values"]["horizon_months"], 300) << line;
            ++horizon_seen;
        }
    }
    EXPECT_GT(max_within, 240) << "provinces between 240 and 300 months are within the horizon";
    EXPECT_LE(max_within, 300);
    EXPECT_GE(min_beyond, 300);
    EXPECT_GT(horizon_seen, 0);
}

// --- phase 1.8: the economic policy as an experiment ------------------------------------------------------------------------

TEST(Phase18Policy, BaselineByDefaultAndOnlyTheTwoPolicies) {
    EXPECT_EQ(sim::load_engine_rules(kRepo).economic_policy, "baseline");
    EXPECT_EQ(sim::LabOptions{}.economic_policy, "baseline");
    EXPECT_EQ(sim::lab_command({"lab", "--out", fresh_dir("policy_bad").string(), "--economic-policy", "generous"}, kRepo), sim::kLabUsage);
    sim::LabOptions o = short_run("policy_bad_api", 1444, {1444, 1, 2});
    o.economic_policy = "";
    EXPECT_EQ(sim::run_lab(o), sim::kLabUsage);
}

TEST(Phase18Policy, TheExperimentalPolicyIsAnotherConfigurationOfTheSameEngine) {
    if (!world_built()) GTEST_SKIP() << "world map not imported";
    sim::LabOptions base = short_run("policy_base", 1444, {1444, 1, 2}), exp = short_run("policy_exp", 1444, {1444, 1, 2}), said = short_run("policy_said", 1444, {1444, 1, 2});
    for (sim::LabOptions* o : {&base, &exp, &said}) o->final_save = false;
    exp.economic_policy = "experimental";
    said.economic_policy = "baseline";
    ASSERT_EQ(sim::run_lab(base), sim::kLabOk);
    ASSERT_EQ(sim::run_lab(exp), sim::kLabOk);
    ASSERT_EQ(sim::run_lab(said), sim::kLabOk);
    const json a = json::parse(read_all(base.out / "metadata.json")), b = json::parse(read_all(exp.out / "metadata.json")), c = json::parse(read_all(said.out / "metadata.json"));
    for (const char* k : {"binary", "sources", "rules", "scenario_data", "geography"}) EXPECT_EQ(a[k]["sha256"], b[k]["sha256"]) << k;
    EXPECT_NE(a["config_key"], b["config_key"]);
    EXPECT_NE(std::find(b["flags"].begin(), b["flags"].end(), "economic_policy=experimental"), b["flags"].end());
    EXPECT_EQ(a["config_key"], c["config_key"]) << "baseline said or not said is the game";
}
