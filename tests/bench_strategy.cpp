// ED-3.8 benchmarks of the strategy (docs/reports/ED_3_8_INTEGRATION_REPORT.md, section H). Not part of the normal suite:
// it runs only with AETERNUM_ED38_BENCH set to the file the JSON results are written to. AETERNUM_ED38_DAYS (default 1826)
// is the campaign played before measuring, AETERNUM_ED38_SEED (default 1444) its seed. Every measure is repeated 5 times.
#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>

#include <nlohmann/json.hpp>

#include "sim/diplomacy.hpp"
#include "sim/engine.hpp"
#include "sim/save.hpp"
#include "sim/strategy.hpp"
#include "test_support.hpp"
#include "world/campaign.hpp"
#include "world/world_map_io.hpp"

using namespace aeternum;
namespace fs = std::filesystem;
using nlohmann::json;
using clk = std::chrono::steady_clock;

namespace {

const fs::path kRepo = test::source_dir();
constexpr int kRuns = 5;

double ms_since(clk::time_point t0) { return std::chrono::duration<double, std::milli>(clk::now() - t0).count(); }

int env_int(const char* name, int fallback) {
    const char* v = std::getenv(name);
    return v && *v ? std::atoi(v) : fallback;
}

json stats(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    double mean = 0;
    for (double x : v) mean += x;
    mean /= static_cast<double>(v.size());
    double var = 0;
    for (double x : v) var += (x - mean) * (x - mean);
    const double sd = std::sqrt(var / static_cast<double>(v.size()));
    const double median = v.size() % 2 ? v[v.size() / 2] : (v[v.size() / 2 - 1] + v[v.size() / 2]) / 2;
    return {{"runs", v.size()}, {"median", median}, {"min", v.front()}, {"max", v.back()}, {"cv_percent", mean > 0 ? 100.0 * sd / mean : 0.0}};
}
template <class F>
json measure(F&& f) {
    std::vector<double> t;
    for (int i = 0; i < kRuns; ++i) {
        const auto t0 = clk::now();
        f();
        t.push_back(ms_since(t0));
    }
    return stats(t);
}

}  // namespace

TEST(BenchStrategy38, MemoryDecisionsSaveAndLoad) {
    const char* out_file = std::getenv("AETERNUM_ED38_BENCH");
    if (!out_file) GTEST_SKIP() << "benchmark: set AETERNUM_ED38_BENCH=<file.json>";
    if (!fs::exists(kRepo / "data/geo/build/world.aegeo")) GTEST_SKIP() << "world map not imported";
    sim::EngineRules rules = sim::load_engine_rules(kRepo);
    std::string error;
    auto map = world::read_world_map(kRepo / "data/geo/build/world.aegeo", error);
    ASSERT_TRUE(map) << error;
    auto graph = sim::build_engine_graph(*map, kRepo, rules);
    geo::IssueLog log;
    auto camp = world::load_campaign(kRepo / "data/campaigns/world_1444/campaign.json", log);
    ASSERT_TRUE(camp);
    sim::Setup setup;
    setup.scenario = "world_1444";
    setup.seed = static_cast<std::uint64_t>(env_int("AETERNUM_ED38_SEED", 1444));
    sim::Simulation g(std::move(*camp), setup);
    sim::install_core_rules(g);
    sim::schedule_documented_events(g);
    (void)sim::install_engine_systems(g, rules, &*map, graph);
    const int days = env_int("AETERNUM_ED38_DAYS", 1826);
    const auto t_play = clk::now();
    g.advance(days);
    const double play_ms = ms_since(t_play);
    sim::GameState& s = g.state();
    json out;
    out["seed"] = setup.seed;
    out["days"] = days;
    out["play_ms_single"] = play_ms;
    out["chronicle_events"] = s.chronicle.events.size();
    out["plans"] = s.strategies.size();

    // Memory: rebuilt from the whole chronicle (what a load costs), and its size.
    out["memory_rebuild_ms"] = measure([&] {
        s.strategic_memory = sim::StrategicMemory{};
        (void)sim::strategic_memory(s);
    });
    const sim::StrategicMemory& m = sim::strategic_memory(s);
    std::size_t facts = 0, pairs = m.pairs.size();
    for (const auto& [k, v] : m.pairs) facts += v.size();
    for (const auto& [k, v] : m.self) facts += v.size();
    out["memory_pairs"] = pairs;
    out["memory_facts"] = facts;
    // An estimate from the containers' contents (no allocator hooks): facts, keys and the lists of remembered states.
    std::size_t bytes = facts * sizeof(sim::MemoryFact);
    for (const auto& [k, v] : m.pairs) bytes += k.size() + sizeof(v) + 32;
    for (const auto& [k, v] : m.known) bytes += k.size() + v.size() * 8 + sizeof(v) + 32;
    out["memory_bytes_estimate"] = bytes;

    // Consultation: every remembered pair summarized (what the AI asks), and the opinion of every pair of neighbours.
    std::vector<std::pair<std::string, std::string>> known;
    for (const auto& [tag, c] : s.countries)
        for (const std::string& o : sim::remembered_states(s, tag)) known.emplace_back(tag, o);
    out["remembered_pairs"] = known.size();
    long long sink = 0;
    out["memory_queries_all_pairs_ms"] = measure([&] {
        for (const auto& [a, b] : known) sink += sim::remember_of(s, a, b).grievance;
    });
    out["memory_query_us_each"] = known.empty() ? 0.0 : out["memory_queries_all_pairs_ms"]["median"].get<double>() * 1000.0 / static_cast<double>(known.size());

    // Decisions: the goals of every state weighed (a review of all of them at once, the worst month possible), and the
    // growth of the cost with the number of states (a quarter, a half, all of them).
    std::vector<std::string> tags;
    for (const auto& [tag, c] : s.countries)
        if (sim::provinces_held(s, tag) > 0) tags.push_back(tag);
    out["states_with_land"] = tags.size();
    json growth = json::array();
    for (const int share : {25, 50, 100}) {
        const std::size_t n = tags.size() * static_cast<std::size_t>(share) / 100;
        const json t = measure([&] {
            for (std::size_t i = 0; i < n; ++i) sink += static_cast<long long>(sim::weigh_goals(s, *graph, tags[i]).size());
        });
        growth.push_back({{"states", n}, {"ms", t}});
    }
    out["weigh_goals_growth"] = growth;
    const auto saved_plans = s.strategies;
    out["review_all_states_ms"] = measure([&] {
        s.strategies.clear();  // every state chooses again
        sim::review_plans(s, *graph);
    });
    s.strategies = saved_plans;

    // Save and load of the campaign as it stands (format 36, plans included; the memory is not saved).
    const fs::path dir = test::temp_dir("bench_strategy");
    fs::create_directories(dir);
    const fs::path file = dir / "bench.json";
    out["save_ms"] = measure([&] {
        std::string e;
        ASSERT_TRUE(sim::write_save(g, {}, file, e)) << e;
    });
    out["save_bytes"] = fs::file_size(file);
    out["load_ms"] = measure([&] {
        std::string e;
        std::vector<std::string> warnings;
        auto b = sim::load_save(file, kRepo, e, warnings);
        ASSERT_TRUE(b.has_value()) << e;
    });
    {
        std::string e;
        auto text = sim::save_text(g, {}, e);
        ASSERT_TRUE(text.has_value());
        const json j = json::parse(*text);
        out["strategies_bytes_in_save"] = j["state"]["strategies"].dump().size();
    }
    fs::remove_all(dir);
    out["sink"] = sink;  // keeps the measured calls from being optimised away
    std::ofstream(out_file) << out.dump(2);
    std::printf("%s\n", out.dump(2).c_str());
}
