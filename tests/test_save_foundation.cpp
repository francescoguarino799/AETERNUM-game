// Phase 4.1 (docs/reports/PHASE_4_1_SAVE_FOUNDATION_REPORT.md): the foundation of the saves. What the earlier tests of
// the save system (test_save.cpp, test_save_system.cpp, test_continuity.cpp, the round trips of every domain) did not
// cover: the second half of a load (sim::complete_load) done on the loaded game before it replaces anything, a repeated
// id in a registry, a file too big to be a save, a temporary file left by an interrupted process, a succession just
// after a load. Plus the benchmark of the phase (AETERNUM_P41_BENCH=<file.json>).

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

#include "save_test_support.hpp"
#include "sim/engine.hpp"
#include "sim/save.hpp"
#include "sim/state_formation.hpp"
#include "test_support.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;
namespace fs = std::filesystem;
using nlohmann::json;
using clk = std::chrono::steady_clock;

namespace {

const fs::path kRepo = test::source_dir();

struct Engine {
    sim::EngineRules rules;
    std::optional<world::WorldMap> map;
    std::shared_ptr<sim::MovementGraph> graph;
};
Engine* engine_or_null() {
    static const std::unique_ptr<Engine> e = []() -> std::unique_ptr<Engine> {
        if (!fs::exists(kRepo / "data/geo/build/world.aegeo") || !fs::exists(kRepo / "data/geo/build/environment.aeenv")) return nullptr;
        auto x = std::make_unique<Engine>();
        x->rules = sim::load_engine_rules(kRepo);
        std::string error;
        x->map = world::read_world_map(kRepo / "data/geo/build/world.aegeo", error);
        if (!x->map) return nullptr;
        x->graph = sim::build_engine_graph(*x->map, kRepo, x->rules);
        return x->graph ? std::move(x) : nullptr;
    }();
    return e.get();
}
#define NEED_ENGINE()                                                 \
    Engine* E = engine_or_null();                                     \
    if (!E) GTEST_SKIP() << "world map or environment not imported"; \
    Engine& e = *E

sim::Simulation new_game(Engine& e, std::uint64_t seed) {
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
    (void)sim::install_engine_systems(s, e.rules, &*e.map, e.graph);
    return s;
}

fs::path fresh_dir(const std::string& name) {
    const auto dir = test::temp_dir("save4_1_" + name);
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

// load_save + complete_load, as the game and the simulator load.
std::optional<sim::Simulation> load_whole(Engine& e, const fs::path& file, std::string& error) {
    std::vector<std::string> warnings;
    auto loaded = sim::load_save(file, kRepo, error, warnings);
    if (!loaded) return std::nullopt;
    EXPECT_TRUE(warnings.empty()) << warnings.front();
    if (!sim::complete_load(*loaded, e.rules, &*e.map, e.graph, error)) return std::nullopt;
    return loaded;
}

}  // namespace

// The second half of a load is done on the loaded game; it keeps the saved state (same checksum, same JSON written
// again), and the game then moved to where the game in progress was (as the game does: sim_.emplace) goes on as the one
// never saved. The systems hold no pointer to the simulation that installed them.
TEST(SaveFoundation, CompleteLoadKeepsTheStateAndTheGameMovedAfterwardsGoesOnTheSame) {
    NEED_ENGINE();
    auto a = new_game(e, 2026);
    a.advance(200);
    const auto dir = fresh_dir("complete");
    std::string error;
    ASSERT_TRUE(sim::write_save(a, {}, dir / "a.json", error)) << error;
    auto loaded = load_whole(e, dir / "a.json", error);
    ASSERT_TRUE(loaded) << error;
    EXPECT_EQ(loaded->checksum(), a.checksum());
    ASSERT_TRUE(sim::write_save(*loaded, {}, dir / "b.json", error)) << error;
    EXPECT_EQ(json::parse(read_all(dir / "b.json"))["state"], json::parse(read_all(dir / "a.json"))["state"]);
    std::optional<sim::Simulation> in_place;
    in_place.emplace(std::move(*loaded));
    loaded.reset();
    a.advance(90);
    in_place->advance(90);
    EXPECT_EQ(in_place->checksum(), a.checksum());
}

// A loaded game that fails the second half (here: the invariants of the rebuilt state, an army given to a state that
// does not exist) is refused with the reason, and the game in progress is another object, never touched.
TEST(SaveFoundation, AFailedCompletionIsRefusedAndTheGameInProgressStaysAsItWas) {
    NEED_ENGINE();
    auto playing = new_game(e, 7);
    playing.advance(30);
    const auto dir = fresh_dir("completion_fails");
    std::string error;
    ASSERT_TRUE(sim::write_save(playing, {}, dir / "p.json", error)) << error;
    const std::string bytes = read_all(dir / "p.json");
    const std::uint64_t before = playing.checksum();
    std::vector<std::string> warnings;
    auto loaded = sim::load_save(dir / "p.json", kRepo, error, warnings);
    ASSERT_TRUE(loaded) << error;
    ASSERT_FALSE(loaded->state().armies.empty());
    loaded->state().armies.begin()->second.owner = "ZZZ";  // as a rebuild that left a reference pointing nowhere
    error.clear();
    EXPECT_FALSE(sim::complete_load(*loaded, e.rules, &*e.map, e.graph, error));
    EXPECT_NE(error.find("ZZZ"), std::string::npos) << error;
    EXPECT_EQ(playing.checksum(), before);
    EXPECT_EQ(read_all(dir / "p.json"), bytes);
    playing.advance(1);  // and it can go on
}

// A registry read into a map by id with the same id twice would silently lose a record: refused, and said where. The
// file is sealed again as a writer would, so the refusal is not the integrity's.
TEST(SaveFoundation, ARepeatedIdInARegistryIsRefusedNotLost) {
    NEED_ENGINE();
    auto s = new_game(e, 1444);
    s.advance(60);
    const auto dir = fresh_dir("repeated");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "s.json", error)) << error;
    for (const char* registry : {"armies", "treaties", "characters"}) {
        json j = json::parse(read_all(dir / "s.json"));
        json& list = j["state"][registry];
        ASSERT_TRUE(list.is_array() && list.size() >= 2) << registry;
        list[1]["id"] = list[0]["id"];
        test::reseal_save(j);
        const fs::path broken = dir / (std::string("repeated_") + registry + ".json");
        test::write_file(broken, j.dump());
        const std::string bytes = read_all(broken);
        EXPECT_TRUE(sim::read_save_info(broken, kRepo).loadable) << registry << ": the head is fine";
        std::vector<std::string> warnings;
        error.clear();
        EXPECT_FALSE(sim::load_save(broken, kRepo, error, warnings).has_value()) << registry;
        EXPECT_NE(error.find("ripetuto in " + std::string(registry)), std::string::npos) << error;
        EXPECT_EQ(read_all(broken), bytes) << registry;
    }
}

// A file bigger than any save is refused from its size, before it is read into memory; an empty one says so.
TEST(SaveFoundation, AFileTooBigOrEmptyIsRefusedBeforeItIsRead) {
    const auto dir = fresh_dir("size");
    const fs::path big = dir / "enorme.json";
    { std::ofstream(big, std::ios::binary) << "{"; }
    std::error_code ec;
    fs::resize_file(big, sim::kMaxSaveBytes + 1, ec);  // a hole, not written: instant on NTFS and ext4
    if (ec) GTEST_SKIP() << "cannot make a file of 1 GiB here: " << ec.message();
    const auto t0 = clk::now();
    const sim::SaveInfo info = sim::read_save_info(big, kRepo);
    const double ms = std::chrono::duration<double, std::milli>(clk::now() - t0).count();
    EXPECT_FALSE(info.loadable);
    EXPECT_EQ(info.kind, sim::SaveProblem::Damaged);
    EXPECT_NE(info.problem.find("oltre il massimo"), std::string::npos) << info.problem;
    EXPECT_LT(ms, 1000.0) << "refused from its size, not read";
    EXPECT_TRUE(fs::exists(big)) << "never removed";
    fs::remove(big, ec);
    test::write_file(dir / "vuoto.json", "");
    const sim::SaveInfo empty = sim::read_save_info(dir / "vuoto.json", kRepo);
    EXPECT_EQ(empty.kind, sim::SaveProblem::Damaged);
    EXPECT_NE(empty.problem.find("file vuoto"), std::string::npos) << empty.problem;
}

// A process killed while writing leaves `<save>.tmp` half written and the save as it was: the temporary file is never
// listed or taken for a save, and the next save writes over it and goes on normally.
TEST(SaveFoundation, AHalfWrittenTemporaryFileIsNeverASaveAndTheNextSaveGoesOn) {
    NEED_ENGINE();
    auto s = new_game(e, 99);
    s.advance(20);
    const auto dir = fresh_dir("interrupted");
    std::string error;
    ASSERT_TRUE(sim::write_save(s, {}, dir / "partita.json", error)) << error;
    const std::string before = read_all(dir / "partita.json");
    s.advance(40);
    auto text = sim::save_text(s, {}, error);
    ASSERT_TRUE(text) << error;
    test::write_file(dir / "partita.json.tmp", text->substr(0, text->size() / 3));  // the process stopped here
    const std::vector<sim::SaveInfo> listed = sim::list_saves(dir, kRepo);
    ASSERT_EQ(listed.size(), 1u) << "only the save, not its temporary file";
    EXPECT_EQ(listed.front().path.filename(), "partita.json");
    EXPECT_TRUE(listed.front().loadable) << listed.front().problem;
    EXPECT_EQ(read_all(dir / "partita.json"), before);
    auto loaded = load_whole(e, dir / "partita.json", error);
    ASSERT_TRUE(loaded) << error;
    EXPECT_EQ(loaded->state().today, s.state().today - 40) << "the previous save, whole";
    ASSERT_TRUE(sim::write_save(s, {}, dir / "partita.json", error)) << error;
    EXPECT_FALSE(fs::exists(dir / "partita.json.tmp"));
    EXPECT_TRUE(sim::read_save_info(dir / "partita.json", kRepo).loadable);
    EXPECT_NE(read_all(dir / "partita.json"), before);
}

// Test F of the brief: saved the day before a succession and loaded, the succession happens on the same day for the
// same state, with the same heir on the throne, and the world goes on as the game never saved.
TEST(SaveFoundation, ASuccessionTheDayAfterTheLoadHappensTheSame) {
    NEED_ENGINE();
    constexpr std::uint64_t seed = 1453;
    int day = 0;
    std::string state;
    {
        auto probe = new_game(e, seed);
        const int start = probe.state().today;
        probe.advance(730);
        for (const sim::ChronicleEvent& ev : probe.state().chronicle.events)
            if (ev.kind == "succession" && ev.day > start + 40 && !ev.subject.empty()) {
                day = ev.day;
                state = ev.subject;
                break;
            }
        ASSERT_NE(day, 0) << "no succession in two years of seed " << seed;
    }
    auto never_saved = new_game(e, seed);
    auto saved = new_game(e, seed);
    const int start = saved.state().today;
    saved.advance(day - start - 1);
    ASSERT_EQ(saved.state().today, day - 1);
    const auto dir = fresh_dir("succession");
    std::string error;
    ASSERT_TRUE(sim::write_save(saved, {}, dir / "eve.json", error)) << error;
    auto loaded = load_whole(e, dir / "eve.json", error);
    ASSERT_TRUE(loaded) << error;
    loaded->advance(31);
    never_saved.advance(day - start + 30);
    ASSERT_EQ(loaded->state().today, never_saved.state().today);
    const auto succession_of = [&](const sim::GameState& g) {
        for (const sim::ChronicleEvent& ev : g.chronicle.events)
            if (ev.kind == "succession" && ev.day == day && ev.subject == state) return true;
        return false;
    };
    EXPECT_TRUE(succession_of(loaded->state())) << state << " on day " << day;
    EXPECT_TRUE(succession_of(never_saved.state()));
    EXPECT_EQ(loaded->state().campaign.nation(state)->ruler, never_saved.state().campaign.nation(state)->ruler);
    EXPECT_EQ(loaded->state().chronicle.events.size(), never_saved.state().chronicle.events.size());
    EXPECT_EQ(loaded->checksum(), never_saved.checksum());
}

// --- benchmark of the phase ----------------------------------------------------------------------------------------

// AETERNUM_P41_BENCH=<file.json> (AETERNUM_P41_RUNS, default 5): for each campaign, the cost of every step of a save and
// of a load, median, min and max over the runs, and the size of the file.
TEST(SaveFoundationBench, StepsOfASaveAndALoad) {
    const char* out_file = std::getenv("AETERNUM_P41_BENCH");
    if (!out_file || !*out_file) GTEST_SKIP() << "benchmark: set AETERNUM_P41_BENCH=<file.json>";
    NEED_ENGINE();
    const int runs = std::getenv("AETERNUM_P41_RUNS") ? std::max(1, std::atoi(std::getenv("AETERNUM_P41_RUNS"))) : 5;
    const auto dir = fresh_dir("bench");
    const auto since = [](clk::time_point t) { return std::chrono::duration<double, std::milli>(clk::now() - t).count(); };
    const auto stats = [](std::vector<double> v) {
        std::sort(v.begin(), v.end());
        return json{{"median", v[v.size() / 2]}, {"min", v.front()}, {"max", v.back()}};
    };
    json report = json::object();
    report["runs"] = runs;
    struct Case {
        const char* name;
        int days;
        int states;  // states founded by secession (forced, a controlled test) before the save
    };
    for (const Case& c : {Case{"iniziale", 0, 0}, Case{"5_anni", 1826, 0}, Case{"50_anni", 18263, 0}, Case{"5_anni_30_stati_nuovi", 1826, 30}}) {
        auto g = new_game(e, 1444);
        g.advance(c.days);
        int founded = 0;
        if (c.states > 0) {
            const sim::StateContext ctx{&*e.rules.states, e.rules.statehood.get(), &*e.rules.politics, e.rules.dynasty.get(), &*e.rules.economy,
                                        &*e.rules.military, e.graph.get(), &*e.rules.rebellion, &*e.rules.diplomacy};
            for (const world::Nation& n : std::vector<world::Nation>(g.state().campaign.nations)) {
                if (founded >= c.states) break;
                // Two neighbouring provinces of the nation, neither its capital nor occupied: the rules ask for at least two.
                const auto usable = [&](const std::string& id) {
                    const world::ProvinceState* ps = g.state().campaign.state(id);
                    return ps && ps->owner == n.tag && id != n.capital && ps->controller.empty();
                };
                std::vector<std::string> pair;
                for (const auto& [id, p] : g.state().campaign.provinces) {
                    const int v = e.graph->index(id);
                    if (!pair.empty() || v < 0 || !usable(id)) continue;
                    for (const int nb : e.graph->neighbours(v))
                        if (pair.empty() && usable(e.graph->id(nb))) pair = {id, e.graph->id(nb)};
                }
                if (pair.empty()) continue;
                sim::FoundingRequest q;
                q.from = n.tag;
                q.provinces = pair;
                q.origin = "secession";
                q.source = "agreement";
                q.cause = "banco di prova 4.1";
                q.recognized_by_predecessor = true;
                if (sim::found_state(g.state(), ctx, q).ok) ++founded;
            }
        }
        ASSERT_EQ(founded, c.states) << c.name << ": the case must measure the states it says";
        std::vector<double> serialize, write, load, complete;
        std::uintmax_t bytes = 0;
        for (int r = 0; r < runs; ++r) {
            std::string error;
            auto t = clk::now();
            const auto text = sim::save_text(g, {}, error);
            serialize.push_back(since(t));
            ASSERT_TRUE(text) << error;
            t = clk::now();
            ASSERT_TRUE(sim::write_save_text(*text, dir / "b.json", error)) << error;
            write.push_back(since(t));
            bytes = fs::file_size(dir / "b.json");
            std::vector<std::string> warnings;
            t = clk::now();
            auto loaded = sim::load_save(dir / "b.json", kRepo, error, warnings);
            load.push_back(since(t));
            ASSERT_TRUE(loaded) << error;
            t = clk::now();
            ASSERT_TRUE(sim::complete_load(*loaded, e.rules, &*e.map, e.graph, error)) << error;
            complete.push_back(since(t));
            EXPECT_EQ(loaded->checksum(), g.checksum());
        }
        report[c.name] = {{"days", c.days},
                          {"states", g.state().campaign.nations.size()},
                          {"states_founded", founded},
                          {"chronicle_events", g.state().chronicle.events.size()},
                          {"characters", g.state().characters.size()},
                          {"file_mb", static_cast<double>(bytes) / 1048576.0},
                          {"serialize_ms", stats(serialize)},
                          {"write_verify_ms", stats(write)},
                          {"read_parse_validate_deserialize_ms", stats(load)},
                          {"install_rebuild_invariants_ms", stats(complete)}};
        std::cout << c.name << ": " << report[c.name].dump() << "\n";
    }
    std::ofstream(out_file, std::ios::binary) << report.dump(1);
}
