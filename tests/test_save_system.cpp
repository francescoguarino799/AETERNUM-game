// GUI phase 2.13 (docs/reports/gui/PHASE_2_13_SAVE_SYSTEM.md, _LOAD_SYSTEM.md, _MIGRATIONS.md): the save system as the
// interface uses it. Writing: verified, atomic, the previous file kept, every failure (full disk, denied folder,
// interrupted write, failed rename, unreachable folder) leaving the previous save untouched. Reading: every kind of bad
// file reported with its own problem, never loaded half, never removed. The round trip of a whole game with every system
// of the engine, compared field by field. The migration from format 26: deterministic, the original file unchanged.

#include <gtest/gtest.h>

#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

#include "provinces/sha256.hpp"
#include "sim/engine.hpp"
#include "sim/save.hpp"
#include "test_support.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;
namespace fs = std::filesystem;
using nlohmann::json;

namespace {

const fs::path kRepo = test::source_dir();

sim::Simulation world_sim(std::uint64_t seed = 7) {
    geo::IssueLog log;
    auto c = world::load_campaign(kRepo / "data/campaigns/world_1444/campaign.json", log);
    EXPECT_TRUE(c.has_value());
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.player = "VEN";
    setup.seed = seed;
    sim::Simulation s(std::move(*c), setup);
    sim::install_core_rules(s);
    sim::schedule_documented_events(s);
    return s;
}

fs::path fresh_dir(const std::string& name) {
    const auto dir = test::temp_dir("save2_13_" + name);
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    return dir;
}

std::string read_all(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream b;
    b << in.rdbuf();
    return b.str();
}

json read_json(const fs::path& p) { return json::parse(read_all(p)); }

void write_json(const fs::path& p, const json& j) { test::write_file(p, j.dump(1)); }

// A format-26 copy of a save, as the version before phase 2.13 wrote it: no kind, name, time played or integrity.
json as_format_26(json j) {
    j["meta"]["format"] = 26;
    for (const char* k : {"kind", "name", "play_seconds", "integrity"}) j["meta"].erase(k);
    return j;
}

bool world_built() { return fs::exists(kRepo / "data/geo/build/world.aegeo") && fs::exists(kRepo / "data/geo/build/environment.aeenv"); }

}  // namespace

// --- writing ---------------------------------------------------------------------------------------------------

TEST(SaveSystem, WritesFormat27WithItsIntegrityAndNoTemporaryFile) {
    auto s = world_sim();
    s.advance(40);
    const auto dir = fresh_dir("write");
    std::string error;
    sim::SaveMeta meta;
    meta.kind = "manual";
    meta.name = "Prova d'autore — Venezia";
    meta.play_seconds = 125;
    ASSERT_TRUE(sim::write_save(s, meta, dir / "a.json", error)) << error;
    EXPECT_FALSE(fs::exists(dir / "a.json.tmp")) << "the temporary file took the save's name";
    const json j = read_json(dir / "a.json");
    EXPECT_EQ(j["meta"]["format"], sim::kSaveFormat);
    EXPECT_EQ(j["$format"], sim::kSaveFormatName);
    const std::string integrity = j["meta"]["integrity"];
    EXPECT_EQ(integrity.size(), 64u) << "SHA-256 in hex";
    // The integrity is the SHA-256 of the content with that field empty: anyone can check it.
    json blank = j;
    blank["meta"]["integrity"] = "";
    EXPECT_EQ(provinces::sha256_hex(blank.dump()), integrity);
    const sim::SaveInfo info = sim::read_save_info(dir / "a.json", kRepo);
    ASSERT_TRUE(info.loadable) << info.problem;
    EXPECT_EQ(info.meta.name, "Prova d'autore — Venezia");
    EXPECT_EQ(info.meta.kind, "manual");
    EXPECT_EQ(info.meta.play_seconds, 125);
    EXPECT_EQ(info.meta.migrated_from, 0);
}

TEST(SaveSystem, ReplacingKeepsThePreviousFileAsBak) {
    auto s = world_sim();
    const auto dir = fresh_dir("replace");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "a.json", error)) << error;
    const std::string first = read_all(dir / "a.json");
    s.advance(30);
    ASSERT_TRUE(sim::write_save(s, {}, dir / "a.json", error)) << error;
    EXPECT_EQ(read_all(dir / "a.json.bak"), first) << "the save replaced survives as .bak";
    EXPECT_NE(read_all(dir / "a.json"), first);
}

// Every failure of the write leaves the save in place as it was, removes the temporary file and says why.
TEST(SaveSystem, FailedWritesLeaveThePreviousSaveUntouched) {
    auto s = world_sim();
    const auto dir = fresh_dir("faults");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "a.json", error)) << error;
    const std::string before = read_all(dir / "a.json");
    s.advance(60);  // a different state: a successful write would change the file
    struct Case {
        sim::save_testing::Fault fault;
        const char* words;
    };
    const Case cases[] = {{sim::save_testing::Fault::DiskFull, "spazio insufficiente"},
                          {sim::save_testing::Fault::Denied, "permessi insufficienti"},
                          {sim::save_testing::Fault::Interrupted, "scrittura interrotta"},
                          {sim::save_testing::Fault::Rename, "il salvataggio precedente non è stato toccato"}};
    for (const Case& c : cases) {
        sim::save_testing::inject_write_fault(c.fault);
        error.clear();
        EXPECT_FALSE(sim::write_save(s, {}, dir / "a.json", error));
        EXPECT_NE(error.find(c.words), std::string::npos) << error;
        EXPECT_EQ(read_all(dir / "a.json"), before) << c.words;
        EXPECT_FALSE(fs::exists(dir / "a.json.tmp")) << c.words;
        EXPECT_TRUE(sim::read_save_info(dir / "a.json", kRepo).loadable) << c.words;
    }
    // The fault was for one write only: the next one works.
    ASSERT_TRUE(sim::write_save(s, {}, dir / "a.json", error)) << error;
    EXPECT_NE(read_all(dir / "a.json"), before);
}

TEST(SaveSystem, AnUnreachableFolderIsSaidNotThrown) {
    auto s = world_sim();
    const auto dir = fresh_dir("unreachable");
    test::write_file(dir / "not_a_folder", "x");  // a file where the folder should be
    std::string error;
    EXPECT_FALSE(sim::write_save(s, {}, dir / "not_a_folder" / "a.json", error));
    EXPECT_NE(error.find("non è accessibile"), std::string::npos) << error;
    EXPECT_EQ(read_all(dir / "not_a_folder"), "x");
}

// --- reading bad files -----------------------------------------------------------------------------------------

TEST(SaveSystem, EveryBadFileHasItsOwnProblemAndStaysOnDisk) {
    auto s = world_sim();
    const auto dir = fresh_dir("bad");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "good.json", error)) << error;
    const std::string good = read_all(dir / "good.json");
    const json j = json::parse(good);

    test::write_file(dir / "truncated.json", good.substr(0, good.size() / 2));
    {  // one byte of the state changed after writing
        std::string changed = good;
        const auto at = changed.find("\"today\": \"1444-01-01\"");
        ASSERT_NE(at, std::string::npos);
        changed.replace(at, 21, "\"today\": \"1444-01-02\"");
        test::write_file(dir / "changed.json", changed);
    }
    {
        json k = j;
        k["meta"]["integrity"] = "";
        write_json(dir / "no_integrity.json", k);
    }
    {
        json k = j;
        k["meta"]["format"] = sim::kSaveFormat + 5;
        write_json(dir / "newer.json", k);
    }
    {
        json k = j;
        k["meta"]["format"] = 0;
        write_json(dir / "unknown.json", k);
    }
    {
        json k = as_format_26(j);
        k["meta"].erase("scenario");
        write_json(dir / "missing_fields.json", k);
    }
    {
        json k = as_format_26(j);
        k["meta"]["scenario"] = "scenario_che_non_esiste";
        write_json(dir / "missing_scenario.json", k);
    }
    test::write_file(dir / "foreign.json", "{\"name\": \"un altro JSON\"}");
    test::write_file(dir / "empty.json", "");

    const std::map<std::string, sim::SaveProblem> expected = {
        {"truncated.json", sim::SaveProblem::Damaged},           {"changed.json", sim::SaveProblem::IntegrityFailed},
        {"no_integrity.json", sim::SaveProblem::IntegrityFailed}, {"newer.json", sim::SaveProblem::NewerFormat},
        {"unknown.json", sim::SaveProblem::UnknownFormat},       {"missing_fields.json", sim::SaveProblem::MissingFields},
        {"missing_scenario.json", sim::SaveProblem::MissingScenario}, {"foreign.json", sim::SaveProblem::NotASave},
        {"empty.json", sim::SaveProblem::Damaged},
    };
    std::map<std::string, std::string> bytes;
    for (const auto& [file, problem] : expected) bytes[file] = read_all(dir / file);
    const std::vector<sim::SaveInfo> listed = sim::list_saves(dir, kRepo);
    EXPECT_EQ(listed.size(), expected.size() + 1) << "every file is listed, the bad ones too";
    for (const sim::SaveInfo& info : listed) {
        const std::string file = info.path.filename().string();
        if (file == "good.json") {
            EXPECT_TRUE(info.loadable) << info.problem;
            continue;
        }
        ASSERT_TRUE(expected.count(file)) << file;
        EXPECT_FALSE(info.loadable) << file;
        EXPECT_EQ(info.kind, expected.at(file)) << file << ": " << info.problem;
        EXPECT_FALSE(info.problem.empty()) << file;
        std::vector<std::string> warnings;
        std::string load_error;
        EXPECT_FALSE(sim::load_save(info.path, kRepo, load_error, warnings).has_value()) << file;
        EXPECT_EQ(load_error.substr(0, 12), info.problem.substr(0, 12)) << file << ": the load says the same cause as the list";
    }
    for (const auto& [file, content] : bytes) EXPECT_EQ(read_all(dir / file), content) << file << " was not touched";
    EXPECT_NE(sim::describe_problem(sim::SaveProblem::NewerFormat).find("più recente"), std::string::npos);
}

// References that do not exist (an army whose owner is no state) are refused when the world is rebuilt; the file is
// the same afterwards, and the game the caller holds is another object, never touched.
TEST(SaveSystem, MissingReferencesFailTheLoadWithoutTouchingTheGameInProgress) {
    if (!world_built()) GTEST_SKIP() << "world map not imported";
    sim::EngineRules rules = sim::load_engine_rules(kRepo);
    std::string error;
    const auto map = world::read_world_map(kRepo / "data/geo/build/world.aegeo", error);
    ASSERT_TRUE(map) << error;
    const auto graph = sim::build_engine_graph(*map, kRepo, rules);
    auto s = world_sim();
    (void)sim::install_engine_systems(s, rules, &*map, graph);
    s.advance(10);
    ASSERT_FALSE(s.state().armies.empty()) << "the starting armies are raised";
    const auto dir = fresh_dir("references");
    ASSERT_TRUE(sim::write_save(s, {}, dir / "w.json", error)) << error;
    json j = as_format_26(read_json(dir / "w.json"));
    // The first army found in the state, given to a state that does not exist.
    bool changed = false;
    std::function<void(json&)> walk = [&](json& node) {
        if (changed || !node.is_structured()) return;
        if (node.is_object() && node.contains("armies")) {
            json& armies = node["armies"];
            for (auto& a : armies) {
                if (a.is_object() && a.contains("owner")) {
                    a["owner"] = "ZZZ";
                    changed = true;
                    return;
                }
            }
        }
        for (auto& child : node) walk(child);
    };
    walk(j["state"]);
    ASSERT_TRUE(changed) << "an army in the save";
    write_json(dir / "broken.json", j);
    const std::string bytes = read_all(dir / "broken.json");
    const std::uint64_t before = s.checksum();
    std::vector<std::string> warnings;
    EXPECT_FALSE(sim::load_save(dir / "broken.json", kRepo, error, warnings).has_value());
    EXPECT_NE(error.find("ZZZ"), std::string::npos) << error;
    EXPECT_EQ(read_all(dir / "broken.json"), bytes);
    EXPECT_EQ(s.checksum(), before);
}

// --- round trip --------------------------------------------------------------------------------------------------

// A whole game with every system of the engine: saved, loaded, the systems installed again as the game does, then
// compared field by field and as data (the state written again is the same JSON), then run on side by side.
TEST(SaveSystem, RoundTripOfAWholeGameKeepsEveryPersistentField) {
    if (!world_built()) GTEST_SKIP() << "world map not imported";
    sim::EngineRules rules = sim::load_engine_rules(kRepo);
    std::string error;
    const auto map = world::read_world_map(kRepo / "data/geo/build/world.aegeo", error);
    ASSERT_TRUE(map) << error;
    const auto graph = sim::build_engine_graph(*map, kRepo, rules);
    auto a = world_sim(1453);
    (void)sim::install_engine_systems(a, rules, &*map, graph);
    a.advance(365 + 120);
    const auto dir = fresh_dir("roundtrip");
    sim::SaveMeta meta;
    meta.name = "Round trip";
    meta.play_seconds = 3600;
    ASSERT_TRUE(sim::write_save(a, meta, dir / "a.json", error)) << error;
    std::vector<std::string> warnings;
    sim::SaveMeta read;
    auto b = sim::load_save(dir / "a.json", kRepo, error, warnings, &read);
    ASSERT_TRUE(b.has_value()) << error;
    EXPECT_TRUE(warnings.empty()) << (warnings.empty() ? "" : warnings.front());
    sim::install_core_rules(*b);
    (void)sim::install_engine_systems(*b, rules, &*map, graph);
    const sim::GameState &x = a.state(), &y = b->state();
    EXPECT_EQ(b->checksum(), a.checksum());
    EXPECT_EQ(y.today, x.today);
    EXPECT_EQ(y.player, x.player);
    EXPECT_EQ(y.seed, x.seed);
    EXPECT_EQ(y.days_run, x.days_run);
    EXPECT_EQ(y.months_run, x.months_run);
    for (const auto& [id, p] : x.campaign.provinces) {
        EXPECT_EQ(y.campaign.provinces.at(id).owner, p.owner) << id;
        EXPECT_EQ(y.campaign.provinces.at(id).controller, p.controller) << id;
    }
    ASSERT_EQ(y.armies.size(), x.armies.size());
    for (const auto& [id, army] : x.armies) {
        ASSERT_TRUE(y.armies.count(id)) << id;
        EXPECT_EQ(y.armies.at(id).owner, army.owner) << id;
        EXPECT_EQ(y.armies.at(id).province, army.province) << id;
    }
    std::size_t wars = 0;
    ASSERT_EQ(y.campaign.relations.size(), x.campaign.relations.size());
    for (std::size_t i = 0; i < x.campaign.relations.size(); ++i) {
        EXPECT_EQ(y.campaign.relations[i].type, x.campaign.relations[i].type);
        EXPECT_EQ(y.campaign.relations[i].a, x.campaign.relations[i].a);
        EXPECT_EQ(y.campaign.relations[i].b, x.campaign.relations[i].b);
        wars += x.campaign.relations[i].type == "war" ? 1 : 0;
    }
    EXPECT_EQ(y.treaties.size(), x.treaties.size());
    EXPECT_EQ(y.characters.size(), x.characters.size());
    EXPECT_EQ(y.dynasties.size(), x.dynasties.size());
    for (const world::Nation& n : x.campaign.nations) {
        const world::Nation* m = y.campaign.nation(n.tag);
        ASSERT_NE(m, nullptr) << n.tag;
        EXPECT_EQ(m->ruler, n.ruler) << n.tag << ": the head of state after the successions";
    }
    EXPECT_EQ(y.countries.size(), x.countries.size());
    EXPECT_EQ(y.log.size(), x.log.size());
    EXPECT_EQ(y.schedule.size(), x.schedule.size());
    // As data: the state written again is the same JSON as the first save's (every persistent field at once).
    ASSERT_TRUE(sim::write_save(*b, meta, dir / "b.json", error)) << error;
    EXPECT_EQ(read_json(dir / "b.json")["state"], read_json(dir / "a.json")["state"]);
    RecordProperty("wars_in_the_save", static_cast<int>(wars));
    RecordProperty("armies_in_the_save", static_cast<int>(x.armies.size()));
    RecordProperty("save_bytes", static_cast<int>(fs::file_size(dir / "a.json")));
    // And the two worlds go on alike.
    a.advance(60);
    b->advance(60);
    EXPECT_EQ(b->checksum(), a.checksum()) << "the loaded game goes on as the saved one";
}

// --- migration ---------------------------------------------------------------------------------------------------

// Format 26 (before phase 2.13) to 27: the kind and the name come from the label, the time played is not recorded, the
// integrity stays empty. Done in memory: the file is the same afterwards, and the result is the same every time.
TEST(SaveSystem, Format26IsMigratedInMemoryDeterministicallyAndTheFileIsKept) {
    auto s = world_sim();
    s.advance(90);
    const auto dir = fresh_dir("migrate");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "now.json", error)) << error;
    const json now = read_json(dir / "now.json");
    struct Case {
        const char* label;
        const char* kind;
        const char* name;
    };
    for (const Case c : {Case{"automatico", "auto", ""}, Case{"manuale", "manual", ""}, Case{"script", "script", ""}, Case{"Prima di Varna", "manual", "Prima di Varna"}}) {
        json old = as_format_26(now);
        old["meta"]["label"] = c.label;
        const fs::path file = dir / (std::string("old_") + c.kind + ".json");
        write_json(file, old);
        const std::string bytes = read_all(file);
        const sim::SaveInfo info = sim::read_save_info(file, kRepo);
        ASSERT_TRUE(info.loadable) << info.problem;
        EXPECT_EQ(info.meta.migrated_from, 26);
        EXPECT_EQ(info.meta.format, sim::kSaveFormat);
        EXPECT_EQ(info.meta.kind, c.kind) << c.label;
        EXPECT_EQ(info.meta.name, c.name) << c.label;
        EXPECT_EQ(info.meta.play_seconds, -1) << "not recorded before format 27";
        std::vector<std::string> warnings;
        sim::SaveMeta m1, m2;
        auto one = sim::load_save(file, kRepo, error, warnings, &m1);
        auto two = sim::load_save(file, kRepo, error, warnings, &m2);
        ASSERT_TRUE(one && two) << error;
        EXPECT_EQ(one->checksum(), s.checksum()) << "nothing of the state is lost";
        EXPECT_EQ(two->checksum(), one->checksum()) << "deterministic";
        EXPECT_EQ(m1.kind, m2.kind);
        bool said = false;
        for (const std::string& w : warnings) said = said || w.find("convertito dal formato 26") != std::string::npos;
        EXPECT_TRUE(said) << "the conversion is said";
        EXPECT_EQ(read_all(file), bytes) << "the original file is not rewritten";
    }
}

// A migration that cannot be done (a format no version wrote) changes nothing: the file is the same, nothing loads.
TEST(SaveSystem, AFailedMigrationKeepsTheOriginal) {
    auto s = world_sim();
    const auto dir = fresh_dir("rollback");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "now.json", error)) << error;
    json old = as_format_26(read_json(dir / "now.json"));
    old["meta"]["format"] = -3;
    write_json(dir / "bad.json", old);
    const std::string bytes = read_all(dir / "bad.json");
    std::vector<std::string> warnings;
    EXPECT_FALSE(sim::load_save(dir / "bad.json", kRepo, error, warnings).has_value());
    EXPECT_EQ(read_all(dir / "bad.json"), bytes);
}

// The controlled fixture of format 26 kept in the repository (tests/fixtures/saves/README.md): a save of the demo scenario
// written by the current code and converted to the layout of format 26 (no kind, name, time played, integrity). It is a
// fixture, not a file written by an older version of the game; it loads with the current code, the file unchanged.
TEST(SaveSystem, TheFormat26FixtureLoads) {
    const fs::path fixture = kRepo / "tests/fixtures/saves/format26_demo_1444_VEN.json";
    if (!fs::exists(fixture)) GTEST_SKIP() << "fixture not present";
    const std::string bytes = read_all(fixture);
    const sim::SaveInfo info = sim::read_save_info(fixture, kRepo);
    ASSERT_TRUE(info.loadable) << info.problem;
    EXPECT_EQ(info.meta.migrated_from, 26);
    std::vector<std::string> warnings;
    std::string error;
    auto back = sim::load_save(fixture, kRepo, error, warnings);
    ASSERT_TRUE(back.has_value()) << error;
    EXPECT_EQ(back->state().player, "VEN");
    EXPECT_EQ(back->checksum(), info.meta.checksum) << "the state rebuilt is the one recorded in the file";
    EXPECT_EQ(read_all(fixture), bytes);
}

// The save written without stopping the game (src/app/save_ui.cpp, start_save_job) is built on another thread from a
// copy of the simulation: the copy saves exactly what the game saves, and stays as it was while the game goes on.
TEST(SaveSystem, ACopyOfTheGameIsAFaithfulAndFrozenSnapshot) {
    auto s = world_sim();
    s.advance(200);
    const sim::Simulation copy = s;
    std::string error;
    const auto a = sim::save_text(s, {}, error);
    const auto b = sim::save_text(copy, {}, error);
    ASSERT_TRUE(a && b) << error;
    const json ja = json::parse(*a), jb = json::parse(*b);
    EXPECT_EQ(ja["state"], jb["state"]);
    EXPECT_EQ(ja["meta"]["checksum"], jb["meta"]["checksum"]);
    s.advance(45);  // the game goes on; the snapshot does not
    const auto c = sim::save_text(copy, {}, error);
    ASSERT_TRUE(c) << error;
    EXPECT_EQ(json::parse(*c)["state"], jb["state"]);
    EXPECT_NE(s.checksum(), copy.checksum());
}
