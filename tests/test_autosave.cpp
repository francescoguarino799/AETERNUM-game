// Phase 4.4 (docs/reports/PHASE_4_4_AUTOSAVE_RECOVERY_REPORT.md): automatic saves, their rotation and the recovery of an
// interrupted session (game/autosave.hpp), and the catalog's cache (game::SaveScan). Tests 1-42 of the brief, by name
// (P44_NN_...), in temporary folders only. Failures are injected (sim::save_testing, a file held open, a file damaged
// by hand): no power cut is simulated, only the errors the software sees. The windows (the question at the start, the
// Options rows, the status line) are checked by the scripts of the phase on the real game (artifacts/phase-4.4).
// The three validation campaigns (a war, a rebellion, a succession saved and reloaded) and the benchmark
// (AETERNUM_P44_BENCH=<file.json>) are at the end.

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <future>
#include <map>
#include <memory>
#include <set>
#include <sstream>

#include <nlohmann/json.hpp>

#include "game/autosave.hpp"
#include "game/save_catalog.hpp"
#include "sim/engine.hpp"
#include "sim/invariants.hpp"
#include "sim/rebellion.hpp"
#include "sim/save.hpp"
#include "test_support.hpp"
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
using Decision = game::AutosaveScheduler::Decision;

namespace {

const fs::path kRepo = test::source_dir();

// The world of 1444 with the core rules only (no map): small saves, fast tests.
sim::Simulation world_sim(std::uint64_t seed = 44) {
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

// The whole game (map, armies, diplomacy, politics): as the application plays it.
struct World {
    sim::EngineRules rules;
    std::optional<world::WorldMap> map;
    std::shared_ptr<sim::MovementGraph> graph;
};
World* world_or_null() {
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
    World* W = world_or_null();                                        \
    if (!W) GTEST_SKIP() << "world map not imported or rules missing"; \
    World& w = *W

std::unique_ptr<sim::Simulation> full_game(World& w, std::uint64_t seed) {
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
    (void)sim::install_engine_systems(*s, w.rules, &*w.map, w.graph);
    return s;
}

// load_save + complete_load: what the application does with the player's choice.
std::unique_ptr<sim::Simulation> load_whole(World& w, const fs::path& file, std::string& error) {
    std::vector<std::string> warnings;
    auto loaded = sim::load_save(file, kRepo, error, warnings);
    if (!loaded) return nullptr;
    if (!sim::complete_load(*loaded, w.rules, &*w.map, w.graph, error)) return nullptr;
    return std::make_unique<sim::Simulation>(std::move(*loaded));
}

fs::path fresh_dir(const std::string& name) {
    const auto dir = test::temp_dir("autosave4_4_" + name);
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

// A saves folder with its autosaves' folder, and a stream.
struct Folder {
    fs::path saves, dir;
    std::string stream = "a1b2c3d4";
};
Folder folder(const std::string& name) {
    Folder f;
    f.saves = fresh_dir(name);
    f.dir = game::autosave_dir(f.saves);
    fs::create_directories(f.dir);
    return f;
}

sim::SaveMeta auto_meta() {
    sim::SaveMeta m;
    m.kind = "auto";
    m.game_version = "4.4-test";
    return m;
}

fs::path file_of(const Folder& f, const sim::Simulation& s, std::uint32_t seq, const std::string& stream = {}) {
    return f.dir / game::autosave_file_name(stream.empty() ? f.stream : stream, seq, sim::format_iso(s.state().date()));
}

game::SaveWriteResult autosave(const sim::Simulation& s, const Folder& f, std::uint32_t seq, int copies = 5, const std::string& stream = {},
                               const fs::path& root = kRepo) {
    const std::string id = stream.empty() ? f.stream : stream;
    return game::write_autosave(s, auto_meta(), file_of(f, s, seq, id), id, copies, root);
}

std::vector<std::string> names(const std::vector<fs::path>& files) {
    std::vector<std::string> out;
    for (const fs::path& p : files) out.push_back(game::utf8_path(p.filename()));
    return out;
}

std::uint32_t seq_of(const fs::path& p) { return game::parse_autosave_name(game::utf8_path(p.filename()))->sequence; }

void write_marker(const Folder& f, const game::SessionMarker& m) { ASSERT_EQ(game::write_session_marker(f.saves, m), ""); }

// How many saves a scheduler asks for while the game's months go from 0 to `months`, one safe point each month.
int saves_over(int every, std::uint64_t months, std::vector<std::uint64_t>* at = nullptr) {
    game::AutosaveScheduler s;
    int n = 0;
    for (std::uint64_t m = 0; m <= months; ++m)
        if (s.at_safe_point(m, every, false) == Decision::Save) {
            ++n;
            if (at) at->push_back(m);
        }
    return n;
}

}  // namespace

// ============================================================================================ scheduler (1-8)

TEST(Autosave44, P44_01_MonthlyIsOncePerMonthOfTheGame) {
    std::vector<std::uint64_t> at;
    EXPECT_EQ(saves_over(1, 24, &at), 24);
    EXPECT_EQ(at.front(), 1u);
    EXPECT_EQ(at.back(), 24u);
}

TEST(Autosave44, P44_02_EveryThreeMonths) {
    std::vector<std::uint64_t> at;
    EXPECT_EQ(saves_over(3, 24, &at), 8);
    EXPECT_EQ(at, (std::vector<std::uint64_t>{3, 6, 9, 12, 15, 18, 21, 24}));
}

TEST(Autosave44, P44_03_YearlyTheFirstAtTheEndOfTheFirstYear) {
    std::vector<std::uint64_t> at;
    EXPECT_EQ(saves_over(12, 36, &at), 3);
    EXPECT_EQ(at, (std::vector<std::uint64_t>{12, 24, 36})) << "a game begun in January 1444: the first on 1 January 1445";
    // On the real calendar: 365 days of the world of 1444 are twelve months.
    sim::Simulation s = world_sim();
    game::AutosaveScheduler sch;
    int saves = 0;
    std::string date;
    for (int d = 0; d < 370; ++d) {
        s.advance(1);
        if (sch.at_safe_point(s.state().months_run, 12, false) == Decision::Save) ++saves, date = sim::format_iso(s.state().date());
    }
    EXPECT_EQ(saves, 1);
    EXPECT_EQ(date, "1445-01-01");
}

TEST(Autosave44, P44_04_EveryFiveYears) {
    std::vector<std::uint64_t> at;
    EXPECT_EQ(saves_over(60, 120, &at), 2);
    EXPECT_EQ(at, (std::vector<std::uint64_t>{60, 120}));
}

TEST(Autosave44, P44_05_OffSavesNothingAndForgetsWhatWasOwed) {
    EXPECT_EQ(saves_over(0, 120), 0);
    game::AutosaveScheduler s;
    EXPECT_EQ(s.at_safe_point(12, 12, true), Decision::Busy);  // owed
    EXPECT_TRUE(s.owed);
    EXPECT_EQ(s.at_safe_point(13, 0, false), Decision::None) << "turned off: nothing owed is saved";
    EXPECT_FALSE(s.owed);
    EXPECT_EQ(s.at_safe_point(14, 12, false), Decision::None) << "turned on again: the next deadline, not the old one";
}

TEST(Autosave44, P44_06_NeverTwiceInOneInterval) {
    game::AutosaveScheduler s;
    // Every frame of a pause, and the frames after it, see the same month: one save.
    EXPECT_EQ(s.at_safe_point(12, 12, false), Decision::Save);
    for (int frame = 0; frame < 1000; ++frame) EXPECT_EQ(s.at_safe_point(12, 12, false), Decision::None);
    for (std::uint64_t m = 13; m < 24; ++m) EXPECT_EQ(s.at_safe_point(m, 12, false), Decision::None);
    // Three deadlines crossed in one step (a long fast-forward): the state reached, once, and the calendar keeps its rhythm.
    game::AutosaveScheduler jump;
    EXPECT_EQ(jump.at_safe_point(37, 12, false), Decision::Save);
    EXPECT_EQ(jump.mark, 36u);
    EXPECT_EQ(jump.at_safe_point(47, 12, false), Decision::None);
    EXPECT_EQ(jump.at_safe_point(48, 12, false), Decision::Save);
    // A deadline that meets a save in progress: owed once, saved at the next free safe point, never queued twice.
    game::AutosaveScheduler busy;
    EXPECT_EQ(busy.at_safe_point(1, 1, true), Decision::Busy);
    EXPECT_EQ(busy.at_safe_point(2, 1, true), Decision::Busy);
    EXPECT_EQ(busy.skipped, 2u);
    EXPECT_EQ(busy.at_safe_point(2, 1, false), Decision::Save) << "the newest state, once";
    EXPECT_EQ(busy.at_safe_point(2, 1, false), Decision::None);
}

// The application asks the scheduler after Simulation::run returns (Application::step_simulation): never inside a day.
// What it saves there is a whole state: it passes the invariants and loads back as the same game.
TEST(Autosave44, P44_07_OnlyAtTheSafePointBetweenDays) {
    const Folder f = folder("safe_point");
    sim::Simulation s = world_sim();
    game::AutosaveScheduler sch;
    int saves = 0;
    for (int d = 0; d < 100; ++d) {
        s.advance(1);
        ASSERT_TRUE(s.running().empty()) << "between days nothing of a day is running";
        if (sch.at_safe_point(s.state().months_run, 1, false) != Decision::Save) continue;
        const sim::Simulation snapshot(s);  // the copy the application takes (start_save_job)
        EXPECT_TRUE(sim::check_invariants(snapshot.state(), 5).empty());
        const auto r = autosave(snapshot, f, static_cast<std::uint32_t>(++saves));
        ASSERT_TRUE(r.ok) << r.error;
    }
    EXPECT_EQ(saves, 3);  // 1 February, 1 March, 1 April 1444
}

TEST(Autosave44, P44_08_AfterALoadTheNextDeadlineCountsFromTheLoad) {
    game::AutosaveScheduler s;
    EXPECT_EQ(s.at_safe_point(12, 12, false), Decision::Save);
    s.reset(30);  // a game saved at month 30 was loaded
    EXPECT_EQ(s.at_safe_point(30, 12, false), Decision::None) << "a load is not a reason to save";
    EXPECT_EQ(s.at_safe_point(41, 12, false), Decision::None);
    EXPECT_EQ(s.at_safe_point(42, 12, false), Decision::Save);
    s.at_safe_point(43, 12, true);
    s.reset(5);  // loaded again, an older game: nothing owed survives the load
    EXPECT_FALSE(s.owed);
    EXPECT_EQ(s.at_safe_point(5, 12, false), Decision::None);
}

// ============================================================================================ writing (9-13)

TEST(Autosave44, P44_09_AnAutosaveIsWrittenVerifiedAndListedAsAutomatic) {
    const Folder f = folder("write_ok");
    sim::Simulation s = world_sim();
    s.advance(40);
    const auto r = autosave(s, f, 1);
    ASSERT_TRUE(r.ok) << r.error;
    EXPECT_GT(r.write_ms, 0.0);
    EXPECT_GT(r.verify_ms, 0.0);
    const fs::path file = file_of(f, s, 1);
    EXPECT_EQ(game::utf8_path(file.filename()), "auto-a1b2c3d4-000001-1444-02-10.json");
    const sim::SaveInfo info = sim::read_save_info(file, kRepo);
    EXPECT_TRUE(info.loadable) << info.problem;
    EXPECT_EQ(game::save_kind(info.meta), game::SaveKind::Auto);
    EXPECT_EQ(info.meta.checksum, s.checksum());
    EXPECT_FALSE(fs::exists(fs::path(file) += ".tmp"));
    EXPECT_FALSE(fs::exists(f.saves / file.filename())) << "not in the player's folder";
}

TEST(Autosave44, P44_10_AWriteErrorLeavesNothingAndSaysWhy) {
    const Folder f = folder("write_error");
    sim::Simulation s = world_sim();
    ASSERT_TRUE(autosave(s, f, 1).ok);
    s.advance(31);
    for (const auto fault : {sim::save_testing::Fault::DiskFull, sim::save_testing::Fault::Denied}) {
        sim::save_testing::inject_write_fault(fault);
        const auto r = autosave(s, f, 2);
        EXPECT_FALSE(r.ok);
        EXPECT_FALSE(r.error.empty());
        EXPECT_TRUE(r.rotation.deleted.empty());
        EXPECT_EQ(names(game::stream_files(f.dir, f.stream)).size(), 1u);
        EXPECT_FALSE(fs::exists(fs::path(file_of(f, s, 2)) += ".tmp"));
    }
}

TEST(Autosave44, P44_11_InterruptedBeforeTheReplacement) {
    const Folder f = folder("write_interrupted");
    sim::Simulation s = world_sim();
    ASSERT_TRUE(autosave(s, f, 1).ok);
    const std::string before = read_all(file_of(f, s, 1));
    s.advance(31);
    for (const auto fault : {sim::save_testing::Fault::Interrupted, sim::save_testing::Fault::Rename}) {
        sim::save_testing::inject_write_fault(fault);
        const auto r = autosave(s, f, 2);
        EXPECT_FALSE(r.ok);
        EXPECT_FALSE(fs::exists(file_of(f, s, 2))) << "no half file under the final name";
        EXPECT_FALSE(fs::exists(fs::path(file_of(f, s, 2)) += ".tmp")) << "the temporary file is removed";
    }
    // A temporary file left by a process that really died (written here by hand) is never listed as a save.
    write_all(fs::path(file_of(f, s, 3)) += ".tmp", "{\"meta\":");
    game::SaveScan scan;
    const auto pass = scan.list({f.saves, f.dir});
    EXPECT_EQ(pass.listed.size(), 1u);
    EXPECT_EQ(names(game::stream_files(f.dir, f.stream)).size(), 1u);
    EXPECT_EQ(read_all(file_of(f, world_sim(), 1)), before);
}

TEST(Autosave44, P44_12_TheFileIsLoadedBackBeforeItCounts) {
    const Folder f = folder("verify");
    sim::Simulation s = world_sim();
    s.advance(20);
    const auto ok = autosave(s, f, 1);
    ASSERT_TRUE(ok.ok) << ok.error;
    std::string error;
    std::vector<std::string> warnings;
    auto back = sim::load_save(file_of(f, s, 1), kRepo, error, warnings);
    ASSERT_TRUE(back) << error;
    EXPECT_EQ(back->checksum(), s.checksum());
    // Written but not loadable (here: the scenario is not where the game looks): refused, removed, nothing rotated.
    const fs::path no_scenarios = fresh_dir("verify_root");
    s.advance(31);
    const auto bad = autosave(s, f, 2, 2, {}, no_scenarios);
    EXPECT_FALSE(bad.ok);
    EXPECT_NE(bad.error.find("non si carica"), std::string::npos) << bad.error;
    EXPECT_FALSE(fs::exists(file_of(f, s, 2)));
    EXPECT_EQ(game::stream_files(f.dir, f.stream).size(), 1u);
}

TEST(Autosave44, P44_13_ThePreviousAutosaveIsNeverTouchedByAFailure) {
    const Folder f = folder("protect_previous");
    sim::Simulation s = world_sim();
    ASSERT_TRUE(autosave(s, f, 1, 2).ok);
    s.advance(31);
    ASSERT_TRUE(autosave(s, f, 2, 2).ok);
    std::map<std::string, std::string> before;
    for (const fs::path& p : game::stream_files(f.dir, f.stream)) before[game::utf8_path(p.filename())] = read_all(p);
    s.advance(31);
    sim::save_testing::inject_write_fault(sim::save_testing::Fault::DiskFull);
    EXPECT_FALSE(autosave(s, f, 3, 2).ok);
    EXPECT_FALSE(autosave(s, f, 3, 2, {}, fresh_dir("protect_root")).ok);
    std::map<std::string, std::string> after;
    for (const fs::path& p : game::stream_files(f.dir, f.stream)) after[game::utf8_path(p.filename())] = read_all(p);
    EXPECT_EQ(after, before) << "the two valid autosaves, byte for byte";
}

// ============================================================================================ rotation (14-18)

TEST(Autosave44, P44_14_TheLimitIsKeptTheNewestStay) {
    const Folder f = folder("limit");
    sim::Simulation s = world_sim();
    for (std::uint32_t i = 1; i <= 6; ++i) {
        const fs::path preview = fs::path(file_of(f, s, i)).replace_extension(".preview.bmp");
        const auto r = autosave(s, f, i, 3);
        ASSERT_TRUE(r.ok) << r.error;
        write_all(preview, "BM");  // the picture the application writes beside it
        EXPECT_EQ(r.rotation.deleted.size(), i > 3 ? 1u : 0u);
        s.advance(31);
    }
    const auto left = game::stream_files(f.dir, f.stream);
    ASSERT_EQ(left.size(), 3u);
    EXPECT_EQ(seq_of(left[0]), 4u);
    EXPECT_EQ(seq_of(left[2]), 6u);
    std::size_t previews = 0;
    for (const auto& e : fs::directory_iterator(f.dir)) previews += e.path().string().ends_with(".preview.bmp") ? 1 : 0;
    EXPECT_EQ(previews, 3u) << "the pictures go with their saves";
    // Out of range: never fewer than 2 kept, never more than 10.
    s.advance(31);
    EXPECT_EQ(autosave(s, f, 7, 0).rotation.deleted.size(), 2u);
    EXPECT_EQ(game::stream_files(f.dir, f.stream).size(), 2u);
}

TEST(Autosave44, P44_15_OldFilesGoOnlyAfterTheNewOneIsValid) {
    const Folder f = folder("valid_first");
    sim::Simulation s = world_sim();
    ASSERT_TRUE(autosave(s, f, 1, 2).ok);
    s.advance(31);
    ASSERT_TRUE(autosave(s, f, 2, 2).ok);
    s.advance(31);
    sim::save_testing::inject_write_fault(sim::save_testing::Fault::Rename);
    EXPECT_FALSE(autosave(s, f, 3, 2).ok);
    EXPECT_EQ(names(game::stream_files(f.dir, f.stream)).size(), 2u) << "a failed write deletes nothing";
    const auto r = autosave(s, f, 3, 2);
    ASSERT_TRUE(r.ok) << r.error;
    ASSERT_EQ(r.rotation.deleted.size(), 1u);
    EXPECT_EQ(r.rotation.deleted.front(), game::utf8_path(file_of(f, world_sim(), 1).filename()));
    EXPECT_TRUE(fs::exists(file_of(f, s, 3)));
}

TEST(Autosave44, P44_16_ARotationThatFailsKeepsEverythingValid) {
#if !defined(_WIN32)
    GTEST_SKIP() << "a file held open blocks its deletion only on Windows";
#else
    const Folder f = folder("rotation_fails");
    sim::Simulation s = world_sim();
    for (std::uint32_t i = 1; i <= 3; ++i) {
        ASSERT_TRUE(autosave(s, f, i, 10).ok);
        s.advance(31);
    }
    const fs::path oldest = game::stream_files(f.dir, f.stream).front();
    std::ifstream hold(oldest, std::ios::binary);  // another program reading it: it cannot be deleted now
    ASSERT_TRUE(hold.good());
    const auto r = autosave(s, f, 4, 2);
    EXPECT_TRUE(r.ok) << "the new save is valid whatever the rotation does";
    EXPECT_EQ(r.rotation.errors.size(), 1u);
    EXPECT_EQ(r.rotation.deleted.size(), 1u) << "the next oldest goes, not a newer one";
    EXPECT_TRUE(fs::exists(oldest));
    EXPECT_TRUE(fs::exists(file_of(f, s, 4)));
    hold.close();
    s.advance(31);
    const auto again = autosave(s, f, 5, 2);
    ASSERT_TRUE(again.ok);
    EXPECT_TRUE(again.rotation.errors.empty());
    EXPECT_EQ(game::stream_files(f.dir, f.stream).size(), 2u) << "the next rotation catches up";
#endif
}

TEST(Autosave44, P44_17_ManualSavesAndTheirBackupsAreNeverRotated) {
    const Folder f = folder("manual_safe");
    sim::Simulation s = world_sim();
    std::string error;
    sim::SaveMeta manual;
    manual.kind = "manual";
    manual.name = "Roma";
    ASSERT_TRUE(sim::write_save(s, manual, f.saves / "Roma.json", error)) << error;
    ASSERT_TRUE(sim::write_save(s, manual, f.saves / "Roma.json", error)) << error;  // replaced once: Roma.json.bak
    ASSERT_TRUE(sim::write_save(s, manual, f.saves / "autosave-1.json", error));   // an autosave of 2.13-4.3
    ASSERT_TRUE(sim::write_save(s, manual, f.dir / "mio.json", error));            // a manual save put in the autosaves' folder
    // Names close to the stream's that are not its files.
    write_all(f.dir / "auto-a1b2c3d4-000001.json", "{}");
    write_all(f.dir / "auto-a1b2c3d4-x-1444-01-01.json", "{}");
    write_all(f.dir / "AUTO-a1b2c3d4-000001-1444-01-01.json.bak", "{}");
    fs::create_directories(f.dir / "auto-a1b2c3d4-000002-1444-01-01.json");  // a folder with a save's name
    std::set<std::string> before;
    for (const auto& e : fs::recursive_directory_iterator(f.saves)) before.insert(game::utf8_path(e.path()));
    for (std::uint32_t i = 3; i <= 8; ++i) {
        ASSERT_TRUE(autosave(s, f, i, 2).ok);
        s.advance(31);
    }
    std::set<std::string> after;
    for (const auto& e : fs::recursive_directory_iterator(f.saves)) after.insert(game::utf8_path(e.path()));
    for (const std::string& p : before) EXPECT_TRUE(after.contains(p)) << p << " was deleted";
    EXPECT_EQ(game::stream_files(f.dir, f.stream).size(), 2u);
}

TEST(Autosave44, P44_18_OtherStreamsAndLinksAreNeverTouched) {
    const Folder f = folder("streams");
    sim::Simulation s = world_sim();
    for (std::uint32_t i = 1; i <= 4; ++i) ASSERT_TRUE(autosave(s, f, i, 10, "0000beef").ok);
    const auto others = names(game::stream_files(f.dir, "0000beef"));
    // A link named for the stream, to a save outside the folder: neither followed nor deleted, nor its target.
    const fs::path outside = fresh_dir("streams_outside") / "fuori.json";
    std::string error;
    ASSERT_TRUE(sim::write_save(s, auto_meta(), outside, error));
    std::error_code ec;
    fs::create_symlink(outside, f.dir / game::autosave_file_name(f.stream, 1, "1400-01-01"), ec);
    const bool link = !ec;  // Windows refuses links without the privilege: then that part is not checked
    for (std::uint32_t i = 2; i <= 6; ++i) {
        ASSERT_TRUE(autosave(s, f, i, 2).ok);
        s.advance(31);
    }
    EXPECT_EQ(names(game::stream_files(f.dir, "0000beef")), others) << "another game's autosaves";
    EXPECT_EQ(game::stream_files(f.dir, f.stream).size(), 2u);
    EXPECT_TRUE(fs::exists(outside));
    if (link) EXPECT_TRUE(fs::is_symlink(fs::symlink_status(f.dir / game::autosave_file_name(f.stream, 1, "1400-01-01"))));
    if (!link) std::printf("[ note ] symbolic link not created (%s): the link case was not exercised here\n", ec.message().c_str());
}

// ============================================================================================ sessions (19-26)

TEST(Autosave44, P44_19_AFirstStartIsNotAnInterruption) {
    const Folder f = folder("first_start");
    const game::SessionCheck c = game::check_previous_session(f.saves, kRepo);
    EXPECT_EQ(c.marker, game::MarkerRead::Missing);
    EXPECT_FALSE(c.interrupted);
    const game::SessionMarker m = game::starting_marker(c, 1000);
    EXPECT_TRUE(m.running);
    EXPECT_TRUE(m.pending_recovery.empty());
    write_marker(f, m);
    game::SessionMarker back;
    EXPECT_EQ(game::read_session_marker(f.saves, back), game::MarkerRead::Ok);
    EXPECT_TRUE(back.running);
    EXPECT_FALSE(fs::exists(f.dir / "session.marker.tmp"));
    game::SaveScan scan;
    EXPECT_TRUE(scan.list({f.saves, f.dir}).listed.empty()) << "the marker is never listed as a save";
}

TEST(Autosave44, P44_20_ARegularCloseIsNotAnInterruption) {
    const Folder f = folder("regular_close");
    sim::Simulation s = world_sim();
    ASSERT_TRUE(autosave(s, f, 1).ok);
    game::SessionMarker m{false, f.stream, game::utf8_path(file_of(f, s, 1).filename()), 1, "", 1, 2};
    write_marker(f, m);
    const game::SessionCheck c = game::check_previous_session(f.saves, kRepo);
    EXPECT_EQ(c.marker, game::MarkerRead::Ok);
    EXPECT_FALSE(c.interrupted);
    EXPECT_FALSE(c.offer);
}

TEST(Autosave44, P44_21_ARunningMarkerIsAnInterruptedSession) {
    const Folder f = folder("interrupted");
    sim::Simulation s = world_sim();
    ASSERT_TRUE(autosave(s, f, 1).ok);
    s.advance(31);
    ASSERT_TRUE(autosave(s, f, 2).ok);
    write_marker(f, game::SessionMarker{true, f.stream, game::utf8_path(file_of(f, s, 2).filename()), 2, "", 1, 2});
    const game::SessionCheck c = game::check_previous_session(f.saves, kRepo);
    EXPECT_TRUE(c.interrupted);
    EXPECT_EQ(c.stream, f.stream);
    ASSERT_TRUE(c.offer);
    EXPECT_EQ(c.offer->file.filename(), file_of(f, s, 2).filename());
    EXPECT_FALSE(c.offer->fell_back);
}

TEST(Autosave44, P44_22_NoMarkerNothingIsGuessedFromFileTimes) {
    const Folder f = folder("no_marker");
    sim::Simulation s = world_sim();
    ASSERT_TRUE(autosave(s, f, 1).ok);  // a fresh autosave, and no marker (a version before 4.4, or deleted)
    const game::SessionCheck c = game::check_previous_session(f.saves, kRepo);
    EXPECT_EQ(c.marker, game::MarkerRead::Missing);
    EXPECT_FALSE(c.interrupted);
    EXPECT_FALSE(c.offer);
}

TEST(Autosave44, P44_23_ADamagedMarkerIsNotTrusted) {
    const Folder f = folder("damaged_marker");
    sim::Simulation s = world_sim();
    ASSERT_TRUE(autosave(s, f, 1).ok);
    const fs::path marker = f.dir / "session.marker";
    for (const std::string& text : {std::string("{\"running\": tr"), std::string("[1,2]"), std::string("{\"running\": \"yes\"}"),
                                    std::string(R"({"running":true,"stream":"a1b2c3d4","last_autosave":"../../Roma.json","last_sequence":1,"pending_recovery":"","started":1,"updated":1})"),
                                    std::string(R"({"running":true,"stream":"A1B2C3D4/..","last_autosave":"","last_sequence":1,"pending_recovery":"","started":1,"updated":1})")}) {
        write_all(marker, text);
        const game::SessionCheck c = game::check_previous_session(f.saves, kRepo);
        EXPECT_EQ(c.marker, game::MarkerRead::Damaged) << text;
        EXPECT_FALSE(c.interrupted) << text;
        EXPECT_FALSE(c.offer) << text;
    }
    write_marker(f, game::starting_marker(game::check_previous_session(f.saves, kRepo), 5));  // replaced by a sound one
    game::SessionMarker back;
    EXPECT_EQ(game::read_session_marker(f.saves, back), game::MarkerRead::Ok);
}

TEST(Autosave44, P44_24_ACrashBeforeTheFirstAutosaveHasNoRecoveryPoint) {
    const Folder f = folder("crash_early");
    write_marker(f, game::SessionMarker{true, "", "", 0, "", 1, 1});  // crashed in the menu
    game::SessionCheck c = game::check_previous_session(f.saves, kRepo);
    EXPECT_TRUE(c.interrupted);
    EXPECT_FALSE(c.offer);
    write_marker(f, game::SessionMarker{true, f.stream, "", 0, "", 1, 1});  // a game with a stream, no autosave written yet
    c = game::check_previous_session(f.saves, kRepo);
    EXPECT_TRUE(c.interrupted);
    EXPECT_FALSE(c.offer);
    EXPECT_TRUE(game::starting_marker(c, 2).pending_recovery.empty()) << "nothing to ask again";
}

TEST(Autosave44, P44_25_TwoStartsInARowAndTwoGamesInOneFolder) {
    const Folder f = folder("two_sessions");
    sim::Simulation a = world_sim(1), b = world_sim(2);
    ASSERT_TRUE(autosave(a, f, 1, 5, "aaaa0001").ok);
    b.advance(400);
    ASSERT_TRUE(autosave(b, f, 1, 5, "bbbb0002").ok);  // the other game is newer
    write_marker(f, game::SessionMarker{true, "aaaa0001", "", 1, "", 1, 1});
    // Start 1 after the crash: the question for game A. It crashes again before the question is answered.
    const game::SessionCheck first = game::check_previous_session(f.saves, kRepo);
    ASSERT_TRUE(first.offer);
    EXPECT_EQ(first.stream, "aaaa0001");
    write_marker(f, game::starting_marker(first, 10));
    // Start 2: still game A (not the newest file in the folder).
    const game::SessionCheck second = game::check_previous_session(f.saves, kRepo);
    ASSERT_TRUE(second.offer);
    EXPECT_EQ(second.stream, "aaaa0001");
    // Closed regularly without an answer: asked again at the next start.
    game::SessionMarker closed = game::starting_marker(second, 20);
    closed.running = false;
    write_marker(f, closed);
    const game::SessionCheck third = game::check_previous_session(f.saves, kRepo);
    EXPECT_TRUE(third.interrupted);
    ASSERT_TRUE(third.offer);
    EXPECT_EQ(third.stream, "aaaa0001");
    // Two streams: different ids, never the same file names even for the same nation and date.
    const std::string x = game::new_stream_id(), y = game::new_stream_id();
    EXPECT_NE(x, y);
    EXPECT_EQ(x.size(), 8u);
    EXPECT_NE(game::autosave_file_name(x, 1, "1444-01-01"), game::autosave_file_name(y, 1, "1444-01-01"));
}

TEST(Autosave44, P44_26_TheStreamOfTheInterruptedGameIsTheOneRecovered) {
    const Folder f = folder("right_stream");
    sim::Simulation s = world_sim();
    for (std::uint32_t i = 1; i <= 3; ++i) {
        ASSERT_TRUE(autosave(s, f, i, 5, "cccc0003").ok);
        s.advance(31);
    }
    ASSERT_TRUE(autosave(s, f, 9, 5, "dddd0004").ok);
    write_marker(f, game::SessionMarker{true, "cccc0003", "", 3, "", 1, 1});
    const game::SessionCheck c = game::check_previous_session(f.saves, kRepo);
    ASSERT_TRUE(c.offer);
    EXPECT_EQ(c.offer->stream, "cccc0003");
    EXPECT_EQ(seq_of(c.offer->file), 3u);
    // Recovered, the stream goes on: the next number follows its files and the marker's, even if one was deleted.
    EXPECT_EQ(game::next_sequence(f.dir, "cccc0003"), 4u);
    fs::remove(c.offer->file);
    EXPECT_EQ(game::next_sequence(f.dir, "cccc0003", 3), 4u) << "a number never given twice";
    EXPECT_EQ(game::next_sequence(f.dir, "eeee0005"), 1u);
}

// ============================================================================================ recovery (27-32)

TEST(Autosave44, P44_27_TheNewestValidAutosaveIsOffered) {
    const Folder f = folder("newest");
    sim::Simulation s = world_sim();
    for (std::uint32_t i = 1; i <= 3; ++i) {
        ASSERT_TRUE(autosave(s, f, i).ok);
        s.advance(31);
    }
    write_marker(f, game::SessionMarker{true, f.stream, "", 3, "", 1, 1});
    const game::SessionCheck c = game::check_previous_session(f.saves, kRepo);
    ASSERT_TRUE(c.offer);
    EXPECT_EQ(seq_of(c.offer->file), 3u);
    EXPECT_TRUE(c.offer->info.loadable);
    EXPECT_EQ(c.offer->info.meta.player, "VEN");
    EXPECT_EQ(c.offer->info.meta.scenario, "world_1444");
    EXPECT_FALSE(c.offer->info.meta.game_date.empty());
}

TEST(Autosave44, P44_28_ADamagedNewestIsSaidAndThePreviousOneOffered) {
    const Folder f = folder("damaged_newest");
    sim::Simulation s = world_sim();
    ASSERT_TRUE(autosave(s, f, 1).ok);
    const std::string first_date = sim::format_iso(s.state().date());
    s.advance(31);
    ASSERT_TRUE(autosave(s, f, 2).ok);
    std::string text = read_all(file_of(f, s, 2));
    write_all(file_of(f, s, 2), text.substr(0, text.size() / 2));  // cut, as by a disk that lost the end
    write_marker(f, game::SessionMarker{true, f.stream, game::utf8_path(file_of(f, s, 2).filename()), 2, "", 1, 1});
    const game::SessionCheck c = game::check_previous_session(f.saves, kRepo);
    ASSERT_TRUE(c.offer);
    EXPECT_TRUE(c.offer->fell_back);
    EXPECT_EQ(c.offer->newest, game::utf8_path(file_of(f, s, 2).filename()));
    EXPECT_FALSE(c.offer->newest_problem.empty());
    EXPECT_EQ(seq_of(c.offer->file), 1u);
    EXPECT_EQ(c.offer->info.meta.game_date, first_date) << "the date the game will resume from";
    // Every file damaged: no recovery point at all.
    write_all(file_of(f, world_sim(), 1), "{");
    EXPECT_FALSE(game::check_previous_session(f.saves, kRepo).offer);
}

TEST(Autosave44, P44_29_AnOlderCopyLoadsAsTheGameItSaved) {
    const Folder f = folder("older_copy");
    sim::Simulation s = world_sim();
    std::map<std::uint32_t, std::uint64_t> sums;
    for (std::uint32_t i = 1; i <= 3; ++i) {
        ASSERT_TRUE(autosave(s, f, i).ok);
        sums[i] = s.checksum();
        s.advance(31);
    }
    for (std::uint32_t i = 1; i <= 3; ++i) {
        std::string error;
        std::vector<std::string> warnings;
        const fs::path file = game::stream_files(f.dir, f.stream)[i - 1];
        auto loaded = sim::load_save(file, kRepo, error, warnings);
        ASSERT_TRUE(loaded) << error;
        EXPECT_EQ(loaded->checksum(), sums[i]);
        EXPECT_TRUE(warnings.empty());
    }
}

TEST(Autosave44, P44_30_IgnoringTheQuestionLoadsNothingAndAsksNoMore) {
    const Folder f = folder("ignore");
    sim::Simulation s = world_sim();
    ASSERT_TRUE(autosave(s, f, 1).ok);
    write_marker(f, game::SessionMarker{true, f.stream, "", 1, "", 1, 1});
    const game::SessionCheck c = game::check_previous_session(f.saves, kRepo);
    ASSERT_TRUE(c.offer);
    game::SessionMarker m = game::starting_marker(c, 5);
    EXPECT_EQ(m.pending_recovery, f.stream);
    m.pending_recovery.clear();  // "Ignora e continua" (Application::draw_recovery)
    write_marker(f, m);
    m.running = false;  // then a regular close
    write_marker(f, m);
    EXPECT_FALSE(game::check_previous_session(f.saves, kRepo).interrupted);
    EXPECT_TRUE(fs::exists(file_of(f, s, 1))) << "the autosave stays, in the list";
}

TEST(Autosave44, P44_31_AFailedRecoveryLeavesTheGameInProgressAsItWas) {
    NEED_WORLD();
    const Folder f = folder("failed_recovery");
    auto playing = full_game(w, 31);
    playing->advance(15);
    auto other = full_game(w, 32);
    other->advance(40);
    ASSERT_TRUE(autosave(*other, f, 1).ok);
    const fs::path file = file_of(f, *other, 1);
    json j = json::parse(read_all(file));
    j["state"]["date"] = "garbage";
    write_all(file, j.dump());  // changed after the check: the integrity no longer matches
    const std::uint64_t before = playing->checksum();
    std::string error;
    EXPECT_FALSE(load_whole(w, file, error));
    EXPECT_FALSE(error.empty());
    EXPECT_EQ(playing->checksum(), before);
    playing->advance(1);  // and it goes on
    EXPECT_NE(playing->checksum(), before);
}

TEST(Autosave44, P44_32_AfterARecoveryTheSchedulerAndTheStreamGoOn) {
    const Folder f = folder("after_recovery");
    sim::Simulation s = world_sim();
    s.advance(70);  // 11 March 1444: months_run 2
    ASSERT_TRUE(autosave(s, f, 7).ok);
    std::string error;
    std::vector<std::string> warnings;
    auto loaded = sim::load_save(file_of(f, s, 7), kRepo, error, warnings);
    ASSERT_TRUE(loaded) << error;
    EXPECT_EQ(loaded->state().months_run, s.state().months_run);
    game::AutosaveScheduler sch;
    sch.reset(loaded->state().months_run);  // Application::finish_load
    const auto name = game::parse_autosave_name(game::utf8_path(file_of(f, s, 7).filename()));  // Application::continue_stream
    ASSERT_TRUE(name);
    EXPECT_EQ(name->stream, f.stream);
    EXPECT_EQ(sch.at_safe_point(loaded->state().months_run, 3, false), Decision::None);
    int days = 0;
    while (sch.at_safe_point(loaded->state().months_run, 3, false) != Decision::Save && days < 200) loaded->advance(1), ++days;
    EXPECT_EQ(sim::format_iso(loaded->state().date()), "1444-06-01") << "three months of the game after the recovered month";
    EXPECT_EQ(game::next_sequence(f.dir, name->stream, name->sequence), 8u);
}

// ============================================================================================ determinism (33-36)
// The same seed played without autosaves, with autosaves (written on another thread while the game goes on, as in the
// application) and at other frequencies: the same checksum and the same saved state at the same date, and a game
// loaded from an autosave and continued is the same game.

namespace {

struct PlayRun {
    std::map<int, std::uint64_t> sums;  // checksum after each day
    std::vector<fs::path> files;
    std::size_t events = 0;
};

// `every` 0: no autosaves. Otherwise the application's way: the scheduler at each safe point, a snapshot taken there,
// written on another thread while the next days run, one save at a time.
PlayRun play(World& w, std::uint64_t seed, int days, int every, const Folder* f) {
    PlayRun out;
    auto g = full_game(w, seed);
    game::AutosaveScheduler sch;
    std::future<game::SaveWriteResult> writing;
    std::uint32_t seq = 0;
    for (int d = 1; d <= days; ++d) {
        g->advance(1);
        out.sums[d] = g->checksum();
        if (every == 0) continue;
        const bool busy = writing.valid() && writing.wait_for(std::chrono::seconds(0)) != std::future_status::ready;
        if (sch.at_safe_point(g->state().months_run, every, busy) != Decision::Save) continue;
        if (writing.valid()) EXPECT_TRUE(writing.get().ok);
        auto snapshot = std::make_shared<const sim::Simulation>(*g);
        const fs::path file = file_of(*f, *g, ++seq);
        out.files.push_back(file);
        writing = std::async(std::launch::async, [snapshot, file, stream = f->stream]() { return game::write_autosave(*snapshot, auto_meta(), file, stream, 10, kRepo); });
    }
    if (writing.valid()) EXPECT_TRUE(writing.get().ok);
    out.events = g->state().chronicle.events.size();
    return out;
}

}  // namespace

TEST(Autosave44, P44_33_to_36_AutosavesChangeNothingOfTheWorld) {
    NEED_WORLD();
    constexpr std::uint64_t seed = 1444;
    constexpr int days = 400;
    const Folder monthly = folder("det_1"), quarterly = folder("det_3"), yearly = folder("det_12");
    const PlayRun none = play(w, seed, days, 0, nullptr);                // 33
    const PlayRun each_month = play(w, seed, days, 1, &monthly);        // 34
    const PlayRun each_quarter = play(w, seed, days, 3, &quarterly);    // 35
    const PlayRun each_year = play(w, seed, days, 12, &yearly);
    // A whole-world autosave takes seconds on its thread while the days run in milliseconds: deadlines that meet it are
    // owed, not queued (one write at a time, the newest state). So fewer files than deadlines, never more.
    std::printf("[ determinism ] autosaves written: monthly %zu of 13 deadlines, quarterly %zu of 4, yearly %zu of 1\n", each_month.files.size(),
                each_quarter.files.size(), each_year.files.size());
    EXPECT_GE(each_month.files.size(), 2u);
    EXPECT_LE(each_month.files.size(), 13u);
    EXPECT_GE(each_quarter.files.size(), 2u);
    EXPECT_LE(each_quarter.files.size(), 4u);
    EXPECT_EQ(each_year.files.size(), 1u);
    for (int d = 1; d <= days; ++d) {  // 35: compared day by day, at the same date
        ASSERT_EQ(each_month.sums.at(d), none.sums.at(d)) << "monthly, day " << d;
        ASSERT_EQ(each_quarter.sums.at(d), none.sums.at(d)) << "quarterly, day " << d;
        ASSERT_EQ(each_year.sums.at(d), none.sums.at(d)) << "yearly, day " << d;
    }
    EXPECT_EQ(each_month.events, none.events) << "no event in the chronicle for a save";
    // 36: every quarterly autosave loaded (load_save + complete_load) and played on to the end: the game never saved.
    for (const fs::path& file : each_quarter.files) {
        std::string error;
        auto g = load_whole(w, file, error);
        ASSERT_TRUE(g) << error;
        const int start = static_cast<int>(g->state().days_run);
        ASSERT_EQ(g->checksum(), none.sums.at(start)) << game::utf8_path(file.filename());
        g->advance(days - start);
        EXPECT_EQ(g->checksum(), none.sums.at(days)) << "loaded from " << game::utf8_path(file.filename()) << " and continued";
    }
}

// ============================================================================================ catalog (37-42)

TEST(Autosave44, P44_37_ManyFilesAreAllListedAndRead) {
    const Folder f = folder("many");
    sim::Simulation s = world_sim();
    std::string error;
    for (int i = 0; i < 20; ++i) {
        ASSERT_TRUE(sim::write_save(s, auto_meta(), f.dir / game::autosave_file_name(f.stream, static_cast<std::uint32_t>(i + 1), "1444-01-01"), error));
        ASSERT_TRUE(sim::write_save(s, {}, f.saves / ("manuale " + std::to_string(i) + ".json"), error));
    }
    game::SaveScan scan;
    const auto pass = scan.list({f.saves, f.dir});
    EXPECT_EQ(pass.listed.size(), 40u);
    EXPECT_EQ(pass.unread.size(), 40u);
    scan.store(game::SaveScan::read(pass.unread, kRepo));
    const auto again = scan.list({f.saves, f.dir});
    EXPECT_TRUE(again.unread.empty());
    EXPECT_TRUE(std::all_of(again.listed.begin(), again.listed.end(), [](const sim::SaveInfo& i) { return i.loadable && !i.checking; }));
}

TEST(Autosave44, P44_38_TheFirstScanListsEveryFileAsBeingChecked) {
    const Folder f = folder("first_scan");
    sim::Simulation s = world_sim();
    ASSERT_TRUE(autosave(s, f, 1).ok);
    game::SaveScan scan;
    const auto pass = scan.list({f.saves, f.dir});
    ASSERT_EQ(pass.listed.size(), 1u);
    EXPECT_TRUE(pass.listed[0].checking);
    EXPECT_FALSE(pass.listed[0].loadable) << "not loadable until read";
    EXPECT_GT(pass.listed[0].bytes, 0u);
    EXPECT_EQ(game::save_compatibility(pass.listed[0]).status, game::SaveStatus::Checking);
    EXPECT_FALSE(game::continue_save(pass.listed).has_value()) << "Continua never opens a file not checked";
}

TEST(Autosave44, P44_39_ALaterScanReadsNothingAgain) {
    const Folder f = folder("later_scan");
    sim::Simulation s = world_sim();
    ASSERT_TRUE(autosave(s, f, 1).ok);
    game::SaveScan scan;
    scan.store(game::SaveScan::read(scan.list({f.saves, f.dir}).unread, kRepo));
    for (int i = 0; i < 3; ++i) {
        const auto pass = scan.list({f.saves, f.dir});
        EXPECT_TRUE(pass.unread.empty());
        ASSERT_EQ(pass.listed.size(), 1u);
        EXPECT_TRUE(pass.listed[0].loadable);
    }
    fs::remove(file_of(f, s, 1));
    EXPECT_TRUE(scan.list({f.saves, f.dir}).listed.empty());
    EXPECT_EQ(scan.size(), 0u) << "a file gone is forgotten";
}

TEST(Autosave44, P44_40_AFileWrittenAgainIsReadAgain) {
    const Folder f = folder("invalidate");
    sim::Simulation s = world_sim();
    std::string error;
    const fs::path file = f.saves / "Roma.json";
    ASSERT_TRUE(sim::write_save(s, {}, file, error));
    game::SaveScan scan;
    scan.store(game::SaveScan::read(scan.list({f.saves}).unread, kRepo));
    s.advance(60);
    ASSERT_TRUE(sim::write_save(s, {}, file, error));  // overwritten: another size, another time
    const auto pass = scan.list({f.saves});
    ASSERT_EQ(pass.unread.size(), 1u);
    scan.store(game::SaveScan::read(pass.unread, kRepo));
    const auto after = scan.list({f.saves});
    ASSERT_EQ(after.listed.size(), 1u);
    EXPECT_EQ(after.listed[0].meta.checksum, s.checksum()) << "what is listed is the new content";
}

// The limit of a cache by time and size, said and checked: a file changed by hand with the same size and time keeps its
// row, but loading it reads and checks it again and refuses it. A cached row never lets a changed file load.
TEST(Autosave44, P44_41_AFileChangedBehindTheCacheNeverLoads) {
    const Folder f = folder("external");
    sim::Simulation s = world_sim();
    ASSERT_TRUE(autosave(s, f, 1).ok);
    const fs::path file = file_of(f, s, 1);
    game::SaveScan scan;
    scan.store(game::SaveScan::read(scan.list({f.dir}).unread, kRepo));
    const auto time = fs::last_write_time(file);
    std::string text = read_all(file);
    const auto at = text.find("\"VEN\"");
    ASSERT_NE(at, std::string::npos);
    text.replace(at, 5, "\"GEN\"");  // same size
    write_all(file, text);
    fs::last_write_time(file, time);  // and the same time
    const auto pass = scan.list({f.dir});
    ASSERT_EQ(pass.listed.size(), 1u);
    EXPECT_TRUE(pass.listed[0].loadable) << "the documented limit: the row is the one read before";
    std::string error;
    std::vector<std::string> warnings;
    EXPECT_FALSE(sim::load_save(file, kRepo, error, warnings)) << "but the load checks the file again";
    EXPECT_NE(error.find("controllo"), std::string::npos) << error;
    EXPECT_FALSE(sim::read_save_info(file, kRepo).loadable);
}

TEST(Autosave44, P44_42_AnInvalidAutosaveIsListedNeverOfferedNeverRotatedFirst) {
    const Folder f = folder("invalid_auto");
    sim::Simulation s = world_sim();
    ASSERT_TRUE(autosave(s, f, 1, 3).ok);
    s.advance(31);
    ASSERT_TRUE(autosave(s, f, 2, 3).ok);
    write_all(file_of(f, s, 2), "{\"meta\": {\"kind\": \"auto\"}, \"stat");
    game::SaveScan scan;
    const auto pass = scan.list({f.saves, f.dir});
    const auto read = game::SaveScan::read(pass.unread, kRepo);
    std::size_t bad = 0;
    for (const auto& [key, entry] : read) bad += entry.second.loadable ? 0 : 1;
    EXPECT_EQ(bad, 1u) << "listed, with its problem";
    write_marker(f, game::SessionMarker{true, f.stream, "", 2, "", 1, 1});
    const game::SessionCheck c = game::check_previous_session(f.saves, kRepo);
    ASSERT_TRUE(c.offer);
    EXPECT_EQ(seq_of(c.offer->file), 1u);
    EXPECT_TRUE(c.offer->fell_back);
    // The rotation goes by age: the damaged file is not deleted before an older valid one.
    s.advance(31);
    ASSERT_TRUE(autosave(s, f, 3, 3).ok);
    EXPECT_EQ(game::stream_files(f.dir, f.stream).size(), 3u);
}

// ============================================================================================ validation campaigns
// Three seeds played 400 days with autosaves every 3 months (5 copies), as in the application. On the first day a war is
// declared, a rebellion breaks out or a succession happens (by the game itself: the test only looks), an autosave is
// written at that safe point too. Each of those files is loaded and played on 60 days, then compared with the game never
// saved. What happened, and what did not, is printed: nothing is forced here.

namespace {

std::string moment_of_today(const sim::GameState& s) {
    static const std::set<std::string> rebellion{"insurrection", "rebel_army", "civil_war", "independence_war"};
    for (auto it = s.chronicle.events.rbegin(); it != s.chronicle.events.rend() && it->day == s.today; ++it) {
        if (it->kind == "war_declared") return "war";
        if (it->kind == "succession") return "succession";
        if (rebellion.count(it->kind)) return "rebellion";
    }
    return {};
}

}  // namespace

TEST(Autosave44, Campaigns_WarRebellionSuccessionSavedAndReloaded) {
    NEED_WORLD();
    constexpr int days = 400, after = 60;
    std::map<std::string, int> organic;
    for (const std::uint64_t seed : {1444ULL, 1453ULL, 2026ULL}) {
        const Folder f = folder("campaign_" + std::to_string(seed));
        auto reference = full_game(w, seed);
        std::map<int, std::uint64_t> sums;
        for (int d = 1; d <= days + after; ++d) reference->advance(1), sums[d] = reference->checksum();
        auto g = full_game(w, seed);
        game::AutosaveScheduler sch;
        std::uint32_t seq = 0;
        std::set<std::string> seen;
        std::vector<std::pair<fs::path, std::string>> moments;
        for (int d = 1; d <= days; ++d) {
            g->advance(1);
            ASSERT_EQ(g->checksum(), sums.at(d)) << "seed " << seed << " day " << d;
            const std::string m = moment_of_today(g->state());
            const bool moment = !m.empty() && seen.insert(m).second;
            if (sch.at_safe_point(g->state().months_run, 3, false) != Decision::Save && !moment) continue;
            const sim::Simulation snapshot(*g);
            const auto r = game::write_autosave(snapshot, auto_meta(), file_of(f, *g, ++seq), f.stream, 5, kRepo);
            ASSERT_TRUE(r.ok) << r.error;
            if (moment) moments.emplace_back(file_of(f, *g, seq), m);
        }
        EXPECT_LE(game::stream_files(f.dir, f.stream).size(), 5u) << "rotation";
        std::string found;
        for (const auto& [file, m] : moments) {
            ++organic[m];
            found += " " + m + "@" + game::utf8_path(file.filename()) + (fs::exists(file) ? "" : " (rotated away since)");
        }
        // Every file the rotation kept: loaded and played on.
        for (const fs::path& file : game::stream_files(f.dir, f.stream)) {
            std::string error;
            auto loaded = load_whole(w, file, error);
            ASSERT_TRUE(loaded) << error;
            const int start = static_cast<int>(loaded->state().days_run);
            ASSERT_EQ(loaded->checksum(), sums.at(start));
            loaded->advance(after);
            EXPECT_EQ(loaded->checksum(), sums.at(start + after)) << "seed " << seed << ", " << game::utf8_path(file.filename());
        }
        std::printf("[ campaign ] seed %llu: %u autosaves, moments seen:%s\n", static_cast<unsigned long long>(seed), seq, found.empty() ? " none" : found.c_str());
    }
    std::printf("[ campaign ] organic moments: war %d, rebellion %d, succession %d\n", organic["war"], organic["rebellion"], organic["succession"]);
}

// A war the test declares (a prepared condition, said as such): saved the day after, reloaded, the same war goes on.
TEST(Autosave44, Campaigns_PreparedWarSavedTheDayAfter) {
    NEED_WORLD();
    const Folder f = folder("prepared_war");
    auto a = full_game(w, 1444);
    a->advance(200);
    ASSERT_TRUE(sim::declare_war_on(a->state(), *w.rules.diplomacy, *w.rules.military, "CAS", "POR").ok);
    a->advance(1);
    const sim::Simulation snapshot(*a);
    ASSERT_TRUE(game::write_autosave(snapshot, auto_meta(), file_of(f, *a, 1), f.stream, 5, kRepo).ok);
    std::string error;
    auto b = load_whole(w, file_of(f, *a, 1), error);
    ASSERT_TRUE(b) << error;
    a->advance(90);
    b->advance(90);
    EXPECT_EQ(a->checksum(), b->checksum());
}

// No rebellion broke out by itself in the 400 days of the three seeds (printed above): one is prepared here, and said to
// be. Discontent and a movement in a Venetian province, its insurrection started by the test, then 30 days of the game's
// own rules; saved the day after, reloaded, and the same revolt goes on.
TEST(Autosave44, Campaigns_PreparedInsurrectionSavedAndReloaded) {
    NEED_WORLD();
    if (!w.rules.rebellion) GTEST_SKIP() << "rebellion rules missing";
    const Folder f = folder("prepared_revolt");
    auto a = full_game(w, 1444);
    a->advance(30);
    sim::GameState& s = a->state();
    std::vector<std::string> ps;
    for (const auto& [id, p] : s.campaign.provinces)
        if (p.owner == "VEN" && id != s.campaign.nation("VEN")->capital && w.graph->index(id) >= 0 && ps.empty()) ps.push_back(id);
    ASSERT_FALSE(ps.empty());
    const sim::RebellionContext c{&*w.rules.rebellion, &*w.rules.military, w.graph.get(), w.rules.economy ? &*w.rules.economy : nullptr, &*w.rules.politics,
                                  w.rules.dynasty.get(), w.rules.statehood.get()};
    for (const std::string& p : ps) s.discontent[p].value = 700;
    const std::uint64_t id = sim::found_movement(s, c, "VEN", "popular", ps, {"taxes"});
    ASSERT_NE(id, 0u);
    s.movements.at(id).organization = 700;
    s.movements.at(id).stage = "movement";
    ASSERT_TRUE(sim::start_insurrection(s, c, id).ok);
    a->advance(1);
    const sim::Simulation snapshot(*a);
    ASSERT_TRUE(game::write_autosave(snapshot, auto_meta(), file_of(f, *a, 1), f.stream, 5, kRepo).ok);
    std::string error;
    auto b = load_whole(w, file_of(f, *a, 1), error);
    ASSERT_TRUE(b) << error;
    ASSERT_TRUE(b->state().movements.count(id));
    EXPECT_EQ(b->state().movements.at(id).stage, a->state().movements.at(id).stage);
    a->advance(60);
    b->advance(60);
    EXPECT_EQ(a->checksum(), b->checksum());
}

// ============================================================================================ benchmark
// AETERNUM_P44_BENCH=<file.json>: 5 runs of each measure (median, min, max) on the whole world of 1444 (the size of a
// real save) and on the core-only game; catalog scans of 5, 10 and 20 files.

namespace {

struct Stats {
    double median = 0, min = 0, max = 0;
};
Stats stats(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    return {v[v.size() / 2], v.front(), v.back()};
}
json js(const Stats& s) { return {{"median_ms", s.median}, {"min_ms", s.min}, {"max_ms", s.max}}; }
double since(std::chrono::steady_clock::time_point t) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); }
double working_set_mb() {
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS pmc{};
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof pmc)) return static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0);
#endif
    return 0;
}

}  // namespace

TEST(Autosave44, Benchmark) {
    const char* out_file = std::getenv("AETERNUM_P44_BENCH");
    if (!out_file) GTEST_SKIP() << "benchmark: set AETERNUM_P44_BENCH=<file.json>";
    NEED_WORLD();
    constexpr int runs = 5;
    json out;
    using clk = std::chrono::steady_clock;
    struct Game {
        std::string label;
        std::unique_ptr<sim::Simulation> sim;
    };
    std::vector<Game> games;
    games.push_back({"world_full", full_game(w, 1444)});
    games.back().sim->advance(200);
    games.push_back({"world_core", std::make_unique<sim::Simulation>(world_sim())});
    games.back().sim->advance(200);
    for (Game& g : games) {
        const Folder f = folder("bench_" + g.label);
        std::vector<double> snapshot, manual, write, verify, rotate, whole, recover_check, recover_load, scan_first, scan_later;
        double mem_before = 0, mem_with = 0, bytes = 0;
        for (int r = 0; r < runs; ++r) {
            // Manual: save_text + write_save_text (the 4.3 path).
            auto t = clk::now();
            std::string error;
            ASSERT_TRUE(sim::write_save(*g.sim, {}, f.saves / "manuale.json", error)) << error;
            manual.push_back(since(t));
            // Snapshot on the game's thread, and the memory it holds.
            mem_before = working_set_mb();
            t = clk::now();
            auto snap = std::make_shared<const sim::Simulation>(*g.sim);
            snapshot.push_back(since(t));
            mem_with = working_set_mb();
            // Autosave: written, loaded back, rotated (copies 2: from the third run on, one file goes each time).
            t = clk::now();
            const auto res = game::write_autosave(*snap, auto_meta(), file_of(f, *g.sim, static_cast<std::uint32_t>(r + 1)), f.stream, 2, kRepo);
            whole.push_back(since(t));
            ASSERT_TRUE(res.ok) << res.error;
            write.push_back(res.write_ms);
            verify.push_back(res.verify_ms);
            if (r >= 2) rotate.push_back(res.rotate_ms);
            bytes = static_cast<double>(fs::file_size(file_of(f, *g.sim, static_cast<std::uint32_t>(r + 1))));
            // Recovery: the check of the previous session, then the load the player asks for.
            write_marker(f, game::SessionMarker{true, f.stream, "", 0, "", 1, 1});
            t = clk::now();
            const game::SessionCheck c = game::check_previous_session(f.saves, kRepo);
            recover_check.push_back(since(t));
            ASSERT_TRUE(c.offer);
            t = clk::now();
            if (g.label == "world_full") {
                ASSERT_TRUE(load_whole(w, c.offer->file, error)) << error;
            } else {
                std::vector<std::string> warnings;
                ASSERT_TRUE(sim::load_save(c.offer->file, kRepo, error, warnings)) << error;
            }
            recover_load.push_back(since(t));
        }
        // Catalog: 5, 10, 20 autosaves of this game; the first scan (reads all) and a later one (reads none).
        json scans;
        for (const int n : {5, 10, 20}) {
            const Folder cf = folder("bench_scan_" + g.label + "_" + std::to_string(n));
            std::string error;
            for (int i = 0; i < n; ++i)
                ASSERT_TRUE(sim::write_save(*g.sim, auto_meta(), cf.dir / game::autosave_file_name(cf.stream, static_cast<std::uint32_t>(i + 1), "1444-07-20"), error));
            std::vector<double> first, later, list_only;
            for (int r = 0; r < runs; ++r) {
                game::SaveScan scan;
                auto t = clk::now();
                const auto pass = scan.list({cf.saves, cf.dir});
                list_only.push_back(since(t));
                t = clk::now();
                scan.store(game::SaveScan::read(pass.unread, kRepo));
                first.push_back(since(t));
                t = clk::now();
                const auto again = scan.list({cf.saves, cf.dir});
                later.push_back(since(t));
                EXPECT_TRUE(again.unread.empty());
            }
            scans[std::to_string(n)] = {{"list_on_game_thread", js(stats(list_only))}, {"read_on_other_thread", js(stats(first))}, {"later_scan", js(stats(later))}};
            fs::remove_all(cf.saves);
        }
        out[g.label] = {{"save_bytes", bytes},
                        {"snapshot", js(stats(snapshot))},
                        {"snapshot_working_set_mb", {{"before", mem_before}, {"with_snapshot", mem_with}}},
                        {"manual_save", js(stats(manual))},
                        {"autosave_write", js(stats(write))},
                        {"autosave_verify_load", js(stats(verify))},
                        {"autosave_rotation", js(stats(rotate))},
                        {"autosave_total_with_rotation", js(stats(whole))},
                        {"recovery_check", js(stats(recover_check))},
                        {"recovery_load", js(stats(recover_load))},
                        {"catalog", scans}};
        fs::remove_all(f.saves);
    }
    out["runs"] = runs;
    std::ofstream(out_file) << out.dump(2);
    std::printf("%s\n", out.dump(2).c_str());
}
