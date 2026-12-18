// Phase 4.9 (docs/reports/PHASE_4_9_INTEGRATION_FINALIZATION_REPORT.md): the paths of a campaign end to end, on the
// same functions the game calls, in the order it calls them: the scenario read and validated (world::load_scenario,
// validate_scenario), the state confirmed (game::check_launch), the candidate built (sim::start_scenario), the identity
// (game::new_campaign), the saves (sim::write_save, game::write_autosave), the load (sim::load_save, sim::complete_load),
// the recovery (game::check_previous_session) and the overwrite check (game::save_unchanged). Temporary folders only.
// The same paths on the real game, with its windows: artifacts/phase-4.9/scripts (run49.sh).

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <memory>
#include <set>
#include <sstream>

#include <nlohmann/json.hpp>

#include "game/autosave.hpp"
#include "game/campaign_identity.hpp"
#include "game/country_selection.hpp"
#include "game/save_catalog.hpp"
#include "sim/engine.hpp"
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

fs::path fresh_dir(const std::string& name) {
    const auto dir = test::temp_dir("integration4_9_" + name);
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
void write_all(const fs::path& p, const std::string& text) { std::ofstream(p, std::ios::binary) << text; }

// A started campaign as the application holds it after "Gioca" (load_campaign_data).
struct Game {
    std::unique_ptr<sim::Simulation> sim;
    sim::CampaignIdentity identity;
    world::Scenario scenario;
};

// The path of "Nuova partita": the scenario read again and validated, the selection checked against it, the candidate
// built with the player, the identity from the manifest. Fails the test (and returns an empty game) on any refusal.
Game start(World& w, const std::string& scenario_id, const std::string& tag, std::uint64_t seed = 1) {
    Game g;
    world::ScenarioReport report;
    auto scenario = world::load_scenario(kRepo, scenario_id, report);
    EXPECT_TRUE(scenario.has_value()) << scenario_id;
    if (!scenario) return g;
    world::validate_scenario(*scenario, *w.map, report, &w.units);
    EXPECT_FALSE(report.blocked()) << scenario_id;
    game::CountrySelection selection;
    selection.scenario = {scenario_id, scenario->manifest.start_date, scenario->content_sha256, scenario->manifest.data_version};
    selection.highlighted = selection.confirmed = tag;
    const game::StartCheck launch = game::check_launch(selection, &*scenario, report);
    EXPECT_TRUE(launch.ok) << launch.reason;
    if (!launch.ok) return g;
    sim::Setup setup;
    setup.seed = seed;
    setup.player = tag;
    std::string error;
    auto s = sim::start_scenario(*scenario, setup, w.rules, &*w.map, w.graph, error);
    EXPECT_TRUE(s.has_value()) << error;
    if (!s) return g;
    g.sim = std::make_unique<sim::Simulation>(std::move(*s));
    game::CampaignStart cs;
    cs.scenario = scenario->manifest.id;
    cs.scenario_name = scenario->manifest.name;
    cs.scenario_version = scenario->manifest.data_version;
    cs.scenario_sha256 = scenario->content_sha256;
    cs.start_date = sim::format_iso(g.sim->state().date());
    cs.nation = tag;
    if (const world::Nation* n = g.sim->state().campaign.nation(tag)) cs.nation_name = n->name;
    cs.seed = g.sim->state().seed;
    cs.created_at = "2026-12-15T12:00:00Z";
    g.identity = game::new_campaign(cs);
    g.scenario = std::move(*scenario);
    return g;
}

sim::SaveMeta meta_of(const Game& g, game::SaveKind kind = game::SaveKind::Manual) {
    sim::SaveMeta m;
    m.game_version = "test";
    m.kind = game::save_kind_id(kind);
    m.scenario_sha256 = g.scenario.campaign_sha256;
    m.campaign = g.identity;
    return m;
}

// The two halves of a load, as the game does them (poll_load_job, then finish_load's complete_load).
std::unique_ptr<sim::Simulation> load(World& w, const fs::path& file, sim::SaveMeta& meta, std::string& error) {
    std::vector<std::string> warnings;
    auto s = sim::load_save(file, kRepo, error, warnings, &meta);
    if (!s) return nullptr;
    if (!sim::complete_load(*s, w.rules, &*w.map, w.graph, error)) return nullptr;
    return std::make_unique<sim::Simulation>(std::move(*s));
}

}  // namespace

// Path 1: a new campaign from each scenario of the catalog: the scenario chosen, its start date, the state confirmed,
// one identity, a manual save that carries it.
TEST(Integration49, Path1_NewCampaignInEveryScenario) {
    NEED_WORLD();
    const auto dir = fresh_dir("path1");
    const std::pair<const char*, const char*> starts[] = {{"world_1444", "FRA"}, {"demo_1444", "VEN"}, {"italia_1492", "VEN"}};
    std::set<std::string> ids;
    for (const auto& [id, tag] : starts) {
        Game g = start(w, id, tag);
        ASSERT_TRUE(g.sim) << id;
        EXPECT_EQ(g.sim->state().scenario, id);
        EXPECT_EQ(g.sim->state().player, tag);
        EXPECT_EQ(sim::format_iso(g.sim->state().date()), g.scenario.manifest.start_date) << id;
        EXPECT_TRUE(sim::valid_campaign_id(g.identity.id));
        EXPECT_EQ(g.identity.origin.scenario, id);
        EXPECT_EQ(g.identity.origin.nation, tag);
        EXPECT_EQ(g.identity.origin.start_date, g.scenario.manifest.start_date);
        EXPECT_TRUE(ids.insert(g.identity.id).second) << "one id per campaign";
        std::string error;
        const fs::path file = dir / (std::string(id) + ".json");
        ASSERT_TRUE(sim::write_save(*g.sim, meta_of(g), file, error)) << error;
        const sim::SaveInfo info = sim::read_save_info(file, kRepo);
        ASSERT_TRUE(info.loadable) << info.problem;
        EXPECT_EQ(info.meta.campaign.id, g.identity.id);
        EXPECT_EQ(info.meta.campaign.status, sim::CampaignStatus::Complete);
    }
}

// Path 2 and the scenarios (phase C): save, load, the same game (checksum, date, chronicle, identity), then the loaded
// game and the one never saved go on alike; a second save of the loaded game keeps the identity.
TEST(Integration49, Path2_SaveLoadAndContinueInEveryScenario) {
    NEED_WORLD();
    const auto dir = fresh_dir("path2");
    const std::pair<const char*, const char*> starts[] = {{"world_1444", "FRA"}, {"demo_1444", "VEN"}, {"italia_1492", "VEN"}};
    for (const auto& [id, tag] : starts) {
        Game g = start(w, id, tag, 49);
        ASSERT_TRUE(g.sim) << id;
        (void)g.sim->run(20);
        std::string error;
        const fs::path first = dir / (std::string(id) + "_1.json");
        ASSERT_TRUE(sim::write_save(*g.sim, meta_of(g), first, error)) << error;
        sim::SaveMeta meta;
        auto loaded = load(w, first, meta, error);
        ASSERT_TRUE(loaded) << id << ": " << error;
        EXPECT_EQ(loaded->checksum(), g.sim->checksum()) << id;
        EXPECT_EQ(loaded->state().date(), g.sim->state().date()) << id;
        EXPECT_EQ(loaded->state().log.size(), g.sim->state().log.size()) << id << ": the chronicle";
        EXPECT_EQ(meta.campaign.id, g.identity.id);
        EXPECT_EQ(meta.campaign.name, g.identity.name);
        (void)g.sim->run(15);
        (void)loaded->run(15);
        EXPECT_EQ(loaded->checksum(), g.sim->checksum()) << id << ": the loaded game goes on as the one never saved";
        Game again;
        again.identity = meta.campaign;
        again.scenario.campaign_sha256 = g.scenario.campaign_sha256;
        const fs::path second = dir / (std::string(id) + "_2.json");
        ASSERT_TRUE(sim::write_save(*loaded, meta_of(again), second, error)) << error;
        EXPECT_EQ(sim::read_save_info(second, kRepo).meta.campaign.id, g.identity.id);
    }
}

// Path 3: autosaves of one campaign in their stream (copies kept, the identity in each), the session killed (its marker
// still "running"), the next start offers the newest one, which loads into the same campaign.
TEST(Integration49, Path3_AutosavesInterruptionAndRecovery) {
    NEED_WORLD();
    const auto saves = fresh_dir("path3");
    const fs::path dir = game::autosave_dir(saves);
    Game g = start(w, "italia_1492", "VEN");
    ASSERT_TRUE(g.sim);
    const std::string stream = game::new_stream_id();
    game::SessionMarker marker;
    marker.running = true;
    marker.stream = stream;
    for (int i = 0; i < 4; ++i) {
        (void)g.sim->run(31);
        const std::uint32_t seq = game::next_sequence(dir, stream, marker.last_sequence);
        const fs::path file = dir / game::autosave_file_name(stream, seq, sim::format_iso(g.sim->state().date()));
        const auto r = game::write_autosave(*g.sim, meta_of(g, game::SaveKind::Auto), file, stream, 3, kRepo);
        ASSERT_TRUE(r.ok) << r.error;
        marker.last_autosave = game::utf8_path(file.filename());
        marker.last_sequence = seq;
        ASSERT_EQ(game::write_session_marker(saves, marker), "");
    }
    const auto files = game::stream_files(dir, stream);
    EXPECT_EQ(files.size(), 3u) << "three copies kept";
    for (const fs::path& f : files) EXPECT_EQ(sim::read_save_info(f, kRepo).meta.campaign.id, g.identity.id);
    // The process ends without closing: the marker says "running".
    const game::SessionCheck check = game::check_previous_session(saves, kRepo);
    EXPECT_TRUE(check.interrupted);
    ASSERT_TRUE(check.offer.has_value());
    EXPECT_EQ(game::utf8_path(check.offer->file.filename()), marker.last_autosave);
    EXPECT_EQ(check.offer->info.meta.campaign.id, g.identity.id) << "the recovery names this campaign";
    sim::SaveMeta meta;
    std::string error;
    auto recovered = load(w, check.offer->file, meta, error);
    ASSERT_TRUE(recovered) << error;
    EXPECT_EQ(recovered->checksum(), g.sim->checksum());
    EXPECT_EQ(meta.campaign.id, g.identity.id);
}

// Path 4: two campaigns from the same scenario, state and seed: two ids, their saves and autosave streams apart; the
// recovery of one never offers the other's file.
TEST(Integration49, Path4_TwoCampaignsDoNotMix) {
    NEED_WORLD();
    const auto saves = fresh_dir("path4");
    const fs::path dir = game::autosave_dir(saves);
    Game a = start(w, "demo_1444", "VEN", 7), b = start(w, "demo_1444", "VEN", 7);
    ASSERT_TRUE(a.sim && b.sim);
    EXPECT_NE(a.identity.id, b.identity.id);
    EXPECT_EQ(a.sim->checksum(), b.sim->checksum()) << "the same start: the identity is not in the simulation";
    const std::string sa = game::new_stream_id(), sb = game::new_stream_id();
    ASSERT_NE(sa, sb);
    for (int i = 0; i < 2; ++i) {
        (void)a.sim->run(31);
        (void)b.sim->run(31);
        for (auto [g, s] : {std::pair{&a, sa}, std::pair{&b, sb}}) {
            const std::uint32_t seq = game::next_sequence(dir, s);
            const auto r = game::write_autosave(*g->sim, meta_of(*g, game::SaveKind::Auto), dir / game::autosave_file_name(s, seq, sim::format_iso(g->sim->state().date())), s, 3,
                                                kRepo);
            ASSERT_TRUE(r.ok) << r.error;
        }
    }
    for (const fs::path& f : game::stream_files(dir, sa)) EXPECT_EQ(sim::read_save_info(f, kRepo).meta.campaign.id, a.identity.id);
    for (const fs::path& f : game::stream_files(dir, sb)) EXPECT_EQ(sim::read_save_info(f, kRepo).meta.campaign.id, b.identity.id);
    std::string error;
    ASSERT_TRUE(sim::write_save(*a.sim, meta_of(a), saves / "a.json", error)) << error;
    ASSERT_TRUE(sim::write_save(*b.sim, meta_of(b), saves / "b.json", error)) << error;
    std::vector<sim::SaveInfo> all = sim::list_saves(saves, kRepo);
    for (const fs::path& f : game::stream_files(dir, sa)) all.push_back(sim::read_save_info(f, kRepo));
    for (const fs::path& f : game::stream_files(dir, sb)) all.push_back(sim::read_save_info(f, kRepo));
    EXPECT_EQ(game::saves_of_campaign(all, a.identity.id), 3u);
    EXPECT_EQ(game::saves_of_campaign(all, b.identity.id), 3u);
    for (const game::CampaignGroup& group : game::group_by_campaign(all)) EXPECT_FALSE(group.conflict) << group.id;
    // B's session dies: its marker names B's stream; the offer is B's newest file.
    game::SessionMarker m;
    m.running = true;
    m.stream = sb;
    m.last_sequence = 2;
    m.last_autosave = game::utf8_path(game::stream_files(dir, sb).front().filename());
    ASSERT_EQ(game::write_session_marker(saves, m), "");
    const game::SessionCheck check = game::check_previous_session(saves, kRepo);
    ASSERT_TRUE(check.offer.has_value());
    EXPECT_EQ(check.offer->info.meta.campaign.id, b.identity.id);
}

// Path 5: the regional scenario. Only its 19 states can be chosen; the provinces outside it have no holder and are not
// the scenario's; a save and a load keep the same holders, the same territory and the same outside.
TEST(Integration49, Path5_RegionalScenarioKeepsItsBounds) {
    NEED_WORLD();
    const auto dir = fresh_dir("path5");
    Game g = start(w, "italia_1492", "MIL");
    ASSERT_TRUE(g.sim);
    EXPECT_EQ(g.scenario.world.nations.size(), 19u);
    EXPECT_EQ(g.scenario.world.provinces.size(), 50u);
    {  // A state the scenario does not define cannot start (France exists in 1444, not here).
        world::ScenarioReport report;
        game::CountrySelection s;
        s.scenario = {"italia_1492", g.scenario.manifest.start_date, g.scenario.content_sha256, g.scenario.manifest.data_version};
        s.highlighted = s.confirmed = "FRA";
        EXPECT_FALSE(game::check_launch(s, &g.scenario, report).ok);
    }
    (void)g.sim->run(40);
    std::string error;
    ASSERT_TRUE(sim::write_save(*g.sim, meta_of(g), dir / "italia.json", error)) << error;
    sim::SaveMeta meta;
    auto loaded = load(w, dir / "italia.json", meta, error);
    ASSERT_TRUE(loaded) << error;
    const auto& before = g.sim->state().campaign.provinces;
    const auto& after = loaded->state().campaign.provinces;
    ASSERT_EQ(before.size(), after.size());
    for (const auto& [id, p] : before) {
        const auto it = after.find(id);
        ASSERT_NE(it, after.end()) << id;
        EXPECT_EQ(it->second.owner, p.owner) << id;
        EXPECT_EQ(it->second.controller, p.controller) << id;
    }
    EXPECT_EQ(loaded->state().campaign.nations.size(), g.sim->state().campaign.nations.size());
    EXPECT_EQ(loaded->checksum(), g.sim->checksum());
}

// Path 6: a save of format 26 (before 4.8): legacy, migrated in memory, saved again (format 36 with its derived id),
// loaded again three times: the same id every time, still legacy, nothing invented.
TEST(Integration49, Path6_LegacySaveThroughCycles) {
    NEED_WORLD();
    const auto dir = fresh_dir("path6");
    fs::copy_file(kRepo / "tests/fixtures/saves/format26_demo_1444_VEN.json", dir / "old.json");
    sim::SaveMeta meta;
    std::string error;
    auto s = load(w, dir / "old.json", meta, error);
    ASSERT_TRUE(s) << error;
    EXPECT_EQ(meta.campaign.status, sim::CampaignStatus::Legacy);
    const std::string id = meta.campaign.id;
    EXPECT_TRUE(sim::valid_campaign_id(id));
    EXPECT_TRUE(meta.campaign.origin.nation_name.empty());
    EXPECT_TRUE(meta.campaign.created_at.empty());
    fs::path current = dir / "old.json";
    for (int cycle = 0; cycle < 3; ++cycle) {
        sim::SaveMeta m;
        m.game_version = "test";
        m.kind = "manual";
        m.campaign = meta.campaign;
        const fs::path next = dir / ("again_" + std::to_string(cycle) + ".json");
        ASSERT_TRUE(sim::write_save(*s, m, next, error)) << error;
        s = load(w, next, meta, error);
        ASSERT_TRUE(s) << error;
        EXPECT_EQ(meta.campaign.id, id) << "cycle " << cycle;
        EXPECT_EQ(meta.campaign.status, sim::CampaignStatus::Legacy) << "cycle " << cycle;
        EXPECT_EQ(meta.format, sim::kSaveFormat);
        current = next;
    }
    EXPECT_EQ(sim::read_save_info(dir / "old.json", kRepo).meta.campaign.id, id) << "the original file, untouched, gives the same id";
}

// Path 7: a game in progress and every kind of invalid file: each is refused with a reason in words, the game in
// progress keeps its checksum, nothing is written. Includes fields of a wrong type, which ended the game before 4.9.
TEST(Integration49, Path7_InvalidLoadsLeaveTheGameInProgress) {
    NEED_WORLD();
    const auto dir = fresh_dir("path7");
    Game g = start(w, "italia_1492", "VEN");
    ASSERT_TRUE(g.sim);
    std::string error;
    ASSERT_TRUE(sim::write_save(*g.sim, meta_of(g), dir / "good.json", error)) << error;
    const std::string good = read_all(dir / "good.json");
    const json j = json::parse(good);
    std::vector<std::pair<std::string, std::string>> bad;
    bad.emplace_back("empty", "");
    bad.emplace_back("truncated", good.substr(0, good.size() / 2));
    bad.emplace_back("not_json", "non è un salvataggio");
    {
        std::string t = good;
        const std::size_t at = t.find_first_of("0123456789", t.find("\"state\"") + 2000);
        t[at] = t[at] == '7' ? '8' : '7';
        bad.emplace_back("corrupt", t);
    }
    {
        json x = j;
        x.erase("meta");
        bad.emplace_back("no_meta", x.dump());
    }
    {
        json x = j;
        x["meta"]["format"] = 99;
        bad.emplace_back("future", x.dump());
    }
    {
        json x = j;
        x["meta"]["integrity"] = std::string(64, '0');
        bad.emplace_back("seal", x.dump());
    }
    {  // Phase 4.9: wrong types where the reader expects text: before the fix, an exception out of the list's thread.
        json x = j;
        x["$format"] = 99;
        bad.emplace_back("format_type", x.dump());
        json y = j;
        y["meta"]["integrity"] = 5;
        bad.emplace_back("integrity_type", y.dump());
    }
    {
        json x = json::parse(read_all(kRepo / "tests/fixtures/saves/format26_demo_1444_VEN.json"));
        x["meta"]["scenario"] = x["state"]["scenario"] = "scenario_inesistente";
        bad.emplace_back("no_scenario", x.dump());
        json y = json::parse(read_all(kRepo / "tests/fixtures/saves/format26_demo_1444_VEN.json"));
        y["state"]["provinces"].begin().value()["owner"] = "ZZZ";
        bad.emplace_back("references", y.dump());
    }
    const std::uint64_t before = g.sim->checksum();
    for (const auto& [name, text] : bad) {
        const fs::path file = dir / (name + ".json");
        write_all(file, text);
        const std::string bytes = read_all(file);
        sim::SaveInfo info;
        EXPECT_NO_THROW(info = sim::read_save_info(file, kRepo)) << name;
        // The list reads the head of a file (format, seal, fields, scenario); a reference to a state that does not exist
        // is found only by the load, which rebuilds the world (phase 4.3): listed, then refused when loaded.
        EXPECT_EQ(info.loadable, name == "references") << name;
        EXPECT_EQ(info.problem.empty(), name == "references") << name;
        sim::SaveMeta meta;
        std::string why;
        std::unique_ptr<sim::Simulation> loaded;
        EXPECT_NO_THROW(loaded = load(w, file, meta, why)) << name;
        EXPECT_FALSE(loaded) << name;
        EXPECT_FALSE(why.empty()) << name;
        EXPECT_EQ(g.sim->checksum(), before) << name;
        EXPECT_EQ(read_all(file), bytes) << name << ": a refused file is never rewritten";
    }
    // The list of the folder reads every one of them, the good one included, without an exception.
    std::vector<sim::SaveInfo> listed;
    EXPECT_NO_THROW(listed = sim::list_saves(dir, kRepo));
    EXPECT_EQ(listed.size(), bad.size() + 1);
}

// Path 8: two sessions on one save. Each knows the file by its version (4.9B: by its bytes) (when it loaded or wrote it). B writes it; A's
// write is then refused (game::save_unchanged, called by the game's writer just before writing) and B's file stays. A
// new file that appeared meanwhile is not replaced either. A failed write keeps the previous file whatever the fault.
TEST(Integration49, Path8_ConcurrentWritesAndFailedWrites) {
    NEED_WORLD();
    const auto dir = fresh_dir("path8");
    Game g = start(w, "demo_1444", "VEN");
    ASSERT_TRUE(g.sim);
    std::string error;
    const fs::path file = dir / "shared.json";
    ASSERT_TRUE(sim::write_save(*g.sim, meta_of(g), file, error)) << error;
    const game::FileVersion a_knows = game::file_version(file);  // session A wrote it
    const game::FileVersion b_knows = game::file_version(file);  // session B loaded it
    ASSERT_TRUE(a_knows.exists);
    // B goes on and replaces it (its own check passes: the file is the one it loaded).
    sim::Simulation b = *g.sim;
    (void)b.run(10);
    ASSERT_TRUE(game::save_unchanged(file, b_knows, error)) << error;
    ASSERT_TRUE(sim::write_save(b, meta_of(g), file, error)) << error;
    const std::string b_bytes = read_all(file);
    // A tries to replace it: refused, in words; B's file is intact.
    std::string why;
    EXPECT_FALSE(game::save_unchanged(file, a_knows, why));
    EXPECT_NE(why.find("un'altra sessione"), std::string::npos) << why;
    EXPECT_EQ(read_all(file), b_bytes);
    // A new save that another session created meanwhile.
    write_all(dir / "nuovo.json", "x");
    EXPECT_FALSE(game::save_unchanged(dir / "nuovo.json", game::FileVersion{}, why));
    EXPECT_TRUE(game::save_unchanged(dir / "assente.json", game::FileVersion{}, why));
    // Every fault of the write: the previous file stays as it was, no temporary file is left.
    using F = sim::save_testing::Fault;
    for (F f : {F::DiskFull, F::Denied, F::Interrupted, F::Rename}) {
        sim::save_testing::inject_write_fault(f);
        EXPECT_FALSE(sim::write_save(*g.sim, meta_of(g), file, error));
        EXPECT_FALSE(error.empty());
        EXPECT_EQ(read_all(file), b_bytes) << static_cast<int>(f);
        EXPECT_FALSE(fs::exists(dir / "shared.json.tmp")) << static_cast<int>(f);
    }
    // A saves folder that is not there and cannot be made (a file in its way).
    write_all(dir / "blocked", "a file, not a folder");
    EXPECT_FALSE(sim::write_save(*g.sim, meta_of(g), dir / "blocked" / "x.json", error));
    EXPECT_FALSE(error.empty());
}

// --- benchmark --------------------------------------------------------------------------------------------------------
// AETERNUM_P49_BENCH=<file.json>: five runs of each step of the paths above on the full engine, medians written to the
// file; with the peak working set of the process (Windows). Skipped otherwise. Numbers to compare with the benchmarks of
// phases 4.3, 4.4, 4.6 and 4.8, rerun in the same final sequence.
TEST(Integration49, Benchmark) {
    const char* out = std::getenv("AETERNUM_P49_BENCH");
    if (!out || !*out) GTEST_SKIP() << "AETERNUM_P49_BENCH not set";
    NEED_WORLD();
    const auto saves = fresh_dir("bench");
    using clock = std::chrono::steady_clock;
    const auto ms = [](clock::time_point a) { return std::chrono::duration<double, std::milli>(clock::now() - a).count(); };
    const auto median = [](std::vector<double> v) {
        std::sort(v.begin(), v.end());
        return v[v.size() / 2];
    };
    json result;
    result["runs"] = 5;
    for (const char* id : {"world_1444", "italia_1492"}) {
        std::vector<double> catalog, start_ms, write, meta, load_ms, autosave, recovery;
        for (int run = 0; run < 5; ++run) {
            auto t = clock::now();
            const world::ScenarioCatalog cat = world::ScenarioCatalog::scan(kRepo);
            catalog.push_back(ms(t));
            t = clock::now();
            Game g = start(w, id, id == std::string("world_1444") ? "FRA" : "VEN");
            start_ms.push_back(ms(t));
            ASSERT_TRUE(g.sim);
            (void)g.sim->run(30);
            std::string error;
            t = clock::now();
            ASSERT_TRUE(sim::write_save(*g.sim, meta_of(g), saves / "b.json", error)) << error;
            write.push_back(ms(t));
            t = clock::now();
            const sim::SaveInfo info = sim::read_save_info(saves / "b.json", kRepo);
            meta.push_back(ms(t));
            ASSERT_TRUE(info.loadable);
            sim::SaveMeta m;
            t = clock::now();
            auto loaded = load(w, saves / "b.json", m, error);
            load_ms.push_back(ms(t));
            ASSERT_TRUE(loaded) << error;
            const std::string stream = game::new_stream_id();
            const fs::path dir = game::autosave_dir(saves);
            t = clock::now();
            const auto r = game::write_autosave(*g.sim, meta_of(g, game::SaveKind::Auto), dir / game::autosave_file_name(stream, 1, "1500-01-01"), stream, 3, kRepo);
            autosave.push_back(ms(t));
            ASSERT_TRUE(r.ok) << r.error;
            game::SessionMarker marker;
            marker.running = true;
            marker.stream = stream;
            marker.last_sequence = 1;
            marker.last_autosave = game::autosave_file_name(stream, 1, "1500-01-01");
            ASSERT_EQ(game::write_session_marker(saves, marker), "");
            t = clock::now();
            const game::SessionCheck check = game::check_previous_session(saves, kRepo);
            recovery.push_back(ms(t));
            EXPECT_TRUE(check.offer.has_value());
            result[id]["bytes"] = info.bytes;
        }
        result[id]["catalog_scan_ms"] = median(catalog);
        result[id]["start_scenario_ms"] = median(start_ms);
        result[id]["write_save_ms"] = median(write);
        result[id]["read_meta_ms"] = median(meta);
        result[id]["load_and_install_ms"] = median(load_ms);
        result[id]["autosave_write_verify_rotate_ms"] = median(autosave);
        result[id]["recovery_check_ms"] = median(recovery);
    }
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS pmc{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof pmc)) result["peak_working_set_mb"] = static_cast<double>(pmc.PeakWorkingSetSize) / (1024.0 * 1024.0);
#endif
    std::ofstream(out) << result.dump(2);
    std::cout << result.dump(2) << std::endl;
}
